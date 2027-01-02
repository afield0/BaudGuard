#include "vlan.h"
#include "discovery.h"
#include "gateway.h"
// W5500 socket 0 in MACRAW mode. lwIP handles ARP, DHCP, ICMP and UDP.
#include "services.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "lwip/init.h"
#include "lwip/sys.h"
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"
#include "netif/ethernet.h"

enum { MISO = 16, CS = 17, SCK = 18, MOSI = 19, RESET_N = 20 };
enum { COMMON = 0, SOCKET = 1, TX = 2, RX = 3 };
enum { SHAR = 9, PHYCFGR = 0x2e, VERSIONR = 0x39 };
enum { MR = 0, CR = 1, IR = 2, SR = 3, RX_SIZE = 0x1e, TX_SIZE = 0x1f,
       TX_FREE = 0x20, TX_WR = 0x24, RX_USED = 0x26, RX_RD = 0x28 };
enum { OPEN = 1, CLOSE = 0x10, SEND = 0x20, RECV = 0x40, SEND_OK = 0x10 };
static struct netif iface;
static uint8_t version, phy, mac[6];
static uint32_t received, sent, errors, check_at;
static bool ready, listening;
static struct udp_pcb *client;
static uint8_t answer[256];
static size_t answer_size;
static uint32_t expires;
static bool did_send, did_receive;
static bool gateway;
static GatewayLan lan;
static GatewayLan current_lan(void)
{
    return (GatewayLan){lwip_ntohl(netif_ip4_addr(&iface)->addr),
                        lwip_ntohl(netif_ip4_netmask(&iface)->addr)};
}
static uint32_t lease;
static Packet pending[4];
static unsigned head, count;
static void close_client(void);

static bool fixed, configured;
static unsigned vlan;
static ip4_addr_t configured_ip, configured_mask, configured_gw;

static void apply_address(void)
{
    if (!configured) return;
    if (fixed) {
        netif_set_addr(&iface,&configured_ip,&configured_mask,&configured_gw);
    } else {
        netif_set_addr(&iface,IP4_ADDR_ANY4,IP4_ADDR_ANY4,IP4_ADDR_ANY4);
        if (netif_is_link_up(&iface) && dhcp_start(&iface)!=ERR_OK) errors++;
    }
}

void address_command(const char *cmd, char *out)
{
    if (!ready || gateway) { strcpy(out,"ERR interface busy"); return; }
    unsigned vid=0;
    // "vid" keeps the longest static profile inside Walter's 64-byte NVS field.
    if (!strncmp(cmd,"vlan ",5) || !strncmp(cmd,"vid ",4)) {
        cmd+=cmd[1]=='i' ? 4 : 5;
        size_t digits=strspn(cmd,"0123456789");
        if (!digits || digits>4 || cmd[digits]!=' ') { strcpy(out,"ERR VLAN"); return; }
        for (size_t i=0;i<digits;i++) vid=vid*10+cmd[i]-'0';
        if (!vid || vid>4094) { strcpy(out,"ERR VLAN"); return; }
        cmd+=digits+1;
    }
    unsigned mtu=GW_MTU;
    if (!strncmp(cmd,"mtu ",4)) {
        cmd+=4;
        size_t digits=strspn(cmd,"0123456789");
        if (digits<3 || digits>4 || cmd[digits]!=' ') { strcpy(out,"ERR MTU"); return; }
        mtu=0;
        for (size_t i=0;i<digits;i++) mtu=mtu*10+cmd[i]-'0';
        if (mtu<GW_MIN_MTU || mtu>GW_MTU) { strcpy(out,"ERR MTU"); return; }
        cmd+=digits+1;
    }
    if (!strcmp(cmd,"dhcp")) {
        fixed = false;
    } else {
        char address[16], router[16];
        unsigned bits;
        int end=0;
        ip4_addr_t ip, gw;
        if (sscanf(cmd,"static %15[0-9.] %u %15[0-9.]%n",address,&bits,router,&end)!=3 ||
            !end || cmd[end] || !bits || bits>30 ||
            !ip4addr_aton(address,&ip) || !ip4addr_aton(router,&gw)) {
            strcpy(out,"ERR IPv4 format"); return;
        }
        uint32_t mask=UINT32_MAX << (32-bits);
        uint32_t a=lwip_ntohl(ip.addr), g=lwip_ntohl(gw.addr);
        if (!(a>>24) || (a>>24)==127 || (a>>24)>=224 || !(a & ~mask) ||
            (a & ~mask)==~mask || (g && (g==a || ((g^a)&mask) ||
            !(g & ~mask) || (g & ~mask)==~mask || !(g>>24) || (g>>24)==127 || (g>>24)>=224))) {
            strcpy(out,"ERR subnet"); return;
        }
        configured_ip=ip;
        configured_mask.addr=lwip_htonl(mask);
        configured_gw=gw;
        fixed=true;
    }
    close_client();
    answer_size=0;
    // Release any lease on the old VLAN and discard queued ARP packets.
    dhcp_stop(&iface);
    etharp_cleanup_netif(&iface);
    netif_set_addr(&iface,IP4_ADDR_ANY4,IP4_ADDR_ANY4,IP4_ADDR_ANY4);
    vlan=vid;
    iface.mtu=mtu; // IP packet only. VLAN is inserted after the MTU check.
    configured=true;
    apply_address();
    strcpy(out,"OK");
}

static void end_gateway(void)
{
    gateway = false;
    count = 0;
}

// Only Walter polls the queue. A short lease also closes it if Walter resets.
void gateway_command(const char *cmd, char *out)
{
    strcpy(out,"ERR gateway");
    if (!strcmp(cmd,"off")) {
        if (gateway) end_gateway();
        strcpy(out,"OK");
        return;
    }
    if (!ready || !(phy & 1)) return;
    GatewayLan actual=current_lan();
    if (gateway && (actual.ip!=lan.ip || actual.mask!=lan.mask)) end_gateway();
    if (!strcmp(cmd,"begin")) {
        if (!usable_lan(actual) || (!fixed && !dhcp_supplied_address(&iface))) {
            strcpy(out,"ERR address");
            return;
        }
        lan=actual;
        gateway=true;
        count=0;
        lease=sys_now()+2000;
        snprintf(out,32,"OK %08lx %08lx %u",(unsigned long)lan.ip,(unsigned long)lan.mask,iface.mtu);
        return;
    }
    if (!gateway) return;
    if (!strncmp(cmd,"tx ",3)) {
        static Packet back;
        size_t len = strlen(cmd+3);
        if (len%2 || len/2 > GW_MTU || !hex_decode(back.bytes,cmd+3,len/2) ||
            !permitted(back.bytes,len/2,true,lan)) return;
        struct pbuf *p = pbuf_alloc(PBUF_LINK,len/2,PBUF_RAM);
        if (!p) return;
        ip4_addr_t peer;
        memcpy(&peer.addr,back.bytes+16,4);
        pbuf_take(p,back.bytes,len/2);
        err_t result = etharp_output(&iface,p,&peer);
        pbuf_free(p);
        if (result != ERR_OK) return;
    } else if (strcmp(cmd,"poll")) return;
    lease = sys_now()+2000;
    strcpy(out,"OK");
    if (count) {
        strcpy(out,"OK ");
        hex_encode(out+3,pending[head].bytes,pending[head].len);
        head = (head+1)%4;
        count--;
    }
}

static void capture(struct pbuf *p)
{
    if (count == 4 || p->tot_len < 42 || p->tot_len > GW_MTU+14) return;
    uint8_t eth[14];
    pbuf_copy_partial(p,eth,14,0);
    if (memcmp(eth,mac,6) || eth[12]!=8 || eth[13]) return;
    Packet *pkt = &pending[(head+count)%4];
    pkt->len = pbuf_copy_partial(p,pkt->bytes,p->tot_len-14,14);
    // Short Ethernet frames may have trailing padding outside the IP packet.
    size_t n=(size_t)pkt->bytes[2]*256+pkt->bytes[3];
    if (n<=pkt->len && permitted(pkt->bytes,n,false,lan)) {
        pkt->len=n;
        count++;
    }
}

static void select_chip(uint8_t block, uint16_t reg, bool write)
{
    uint8_t h[] = {reg >> 8, (uint8_t)reg, (block << 3) | (write ? 4 : 0)};
    gpio_put(CS, 0);
    spi_write_blocking(spi0, h, sizeof(h));
}

static void fetch(uint8_t block, uint16_t reg, void *buf, size_t len)
{
    select_chip(block, reg, false);
    spi_read_blocking(spi0, 0, buf, len);
    gpio_put(CS, 1);
}

static void store(uint8_t block, uint16_t reg, const void *buf, size_t len)
{
    select_chip(block, reg, true);
    spi_write_blocking(spi0, buf, len);
    gpio_put(CS, 1);
}

static uint8_t read8(uint8_t block, uint16_t reg)
{
    uint8_t value;
    fetch(block, reg, &value, 1);
    return value;
}

static uint16_t read16(uint8_t block, uint16_t reg)
{
    uint8_t v[2];
    fetch(block, reg, v, 2);
    return v[0] << 8 | v[1];
}

static void write8(uint8_t block, uint16_t reg, uint8_t v)
{
    store(block, reg, &v, 1);
}

static void write16(uint16_t reg, uint16_t v)
{
    const uint8_t b[] = {v >> 8, (uint8_t)v};
    store(SOCKET, reg, b, 2);
}

// Hardware updates these counters asynchronously, including between bytes.
static uint16_t stable_count(uint16_t reg)
{
    uint16_t prev = read16(SOCKET, reg);
    for (int i = 0; i < 4; ++i) {
        uint16_t now = read16(SOCKET, reg);
        if (now == prev) return now;
        prev = now;
    }
    return 0;
}

static bool command(uint8_t op)
{
    write8(SOCKET, CR, op);
    absolute_time_t deadline = make_timeout_time_ms(2);
    do {
        if (!read8(SOCKET, CR)) return true;
    } while (!time_reached(deadline));
    return false;
}

static bool open_socket(void)
{
    if (!command(CLOSE)) return false;
    uint8_t mode=listening?0x04:0x84; // MACRAW with MFEN off/on
    write8(SOCKET, MR, mode);
    write8(SOCKET, IR, 0xff);
    return command(OPEN) && read8(SOCKET, SR) == 0x42 && read8(SOCKET,MR)==mode;
}

void discovery_command(const char *cmd,char *out)
{
    if (!strcmp(cmd,"neighbors")) {
        strcpy(out,"OK ");
        discovery_report(out+3,BODY_MAX-3,sys_now());
        return;
    }
    bool enable=!strcmp(cmd,"discovery on");
    if (!ready || (!enable && strcmp(cmd,"discovery off"))) {
        strcpy(out,"ERR discovery");
        return;
    }
    if (listening!=enable || read8(SOCKET,MR)!=(enable?0x04:0x84)) {
        listening=enable;
        discovery_clear();
        if (!open_socket()) {
            listening=false;
            ready=open_socket();
            strcpy(out,"ERR MAC filter");
            return;
        }
    }
    strcpy(out,"OK");
}

static err_t transmit(struct netif *netif, struct pbuf *p)
{
    if (!ready || !configured || !(phy & 1)) return ERR_IF;
    if (p->tot_len > netif->mtu+14 || p->tot_len < 14 || p->tot_len + (vlan ? 4 : 0) > stable_count(TX_FREE)) return ERR_BUF;
    uint16_t ptr = read16(SOCKET, TX_WR);
    // Write the tagged header separately, even for chained pbufs.
    unsigned skip=0;
    if (vlan) {
        uint8_t header[16];
        if (pbuf_copy_partial(p,header,12,0)!=12) return ERR_BUF;
        vlan_tag(header+12,vlan);
        store(TX,ptr,header,sizeof header);
        ptr+=sizeof header;
        skip=12;
    }
    for (struct pbuf *q = p; q; q = q->next) {
        if (skip>=q->len) { skip-=q->len; continue; }
        store(TX,ptr,(uint8_t *)q->payload+skip,q->len-skip);
        ptr+=q->len-skip;
        skip=0;
    }
    write16(TX_WR, ptr);
    write8(SOCKET, IR, SEND_OK);
    if (command(SEND)) {
        absolute_time_t until = make_timeout_time_ms(4);
        do {
            if (read8(SOCKET, IR) & SEND_OK) {
                sent++;
                return ERR_OK;
            }
        } while (!time_reached(until));
    }
    errors++;
    ready = open_socket();
    return ERR_IF;
}

static void poll_frame(void)
{
    uint16_t available = stable_count(RX_USED);
    if (available < 2) return;
    uint16_t ptr = read16(SOCKET, RX_RD);
    uint16_t n = read16(RX, ptr); // includes the two-byte MACRAW length
    if (n < 16 || n > 1524 || n > available) {
        errors++;
        ready = open_socket();
        return;
    }
    // With MFEN off, inspect just the destination before committing a pbuf.
    bool discover=false, discard=false;
    if (listening) {
        uint8_t dst[6];
        fetch(RX,ptr+2,dst,sizeof dst);
        discover=discovery_destination(dst);
        discard=!discover && memcmp(dst,mac,6) && memcmp(dst,"\xff\xff\xff\xff\xff\xff",6);
    }
    struct pbuf *p = discard?NULL:pbuf_alloc(PBUF_RAW, n - 2, PBUF_POOL);
    uint16_t cursor = ptr + 2;
    for (struct pbuf *q = p; q; q = q->next) {
        fetch(RX, cursor, q->payload, q->len);
        cursor += q->len;
    }
    write16(RX_RD, ptr + n);
    if (!command(RECV)) {
        errors++;
        ready = open_socket();
        if (p) pbuf_free(p);
        return;
    }
    if (discard) return;
    if (!p) {
        errors++;
        return;
    }
    received++;
    if (discover) {
        // PBUF_POOL_BUFSIZE is 1536, larger than the accepted MACRAW frame.
        if (p->len==p->tot_len) discovery_frame(p->payload,p->len,sys_now());
        pbuf_free(p);
        return;
    }
    int strip=configured ? vlan_receive(p->payload,p->len,vlan) : -1;
    if (strip<0 || (strip && pbuf_remove_header(p,strip))) {
        pbuf_free(p);
        return;
    }
    if (gateway) capture(p);
    if (iface.input(p, &iface) != ERR_OK) pbuf_free(p);
}

static err_t configure(struct netif *n)
{
    n->name[0] = 'e';
    n->name[1] = 'n';
    n->hostname = "baudguard-pico";
    n->mtu = GW_MTU;
    n->hwaddr_len = 6;
    memcpy(n->hwaddr, mac, sizeof(mac));
    n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    n->output = etharp_output;
    n->linkoutput = transmit;
    return ERR_OK;
}

void eth_start(void)
{
    pico_unique_board_id_t id;
    pico_get_unique_board_id(&id);
    mac[0] = 0x02;
    memcpy(mac + 1, id.id + sizeof(id.id) - 5, 5);
    gpio_init(CS);
    gpio_put(CS, 1);
    gpio_set_dir(CS, GPIO_OUT);
    gpio_init(RESET_N);
    gpio_set_dir(RESET_N, GPIO_OUT);
    spi_init(spi0, 20000000);
    gpio_set_function(MISO, GPIO_FUNC_SPI);
    gpio_set_function(MOSI, GPIO_FUNC_SPI);
    gpio_set_function(SCK, GPIO_FUNC_SPI);
    sleep_ms(2);
    gpio_put(RESET_N, 1);
    sleep_ms(60);
    lwip_init();
    version = read8(COMMON, VERSIONR);
    if (version != 4) return;
    store(COMMON, SHAR, mac, 6);
    for (int socket = 7; socket >= 0; --socket) {
        write8(SOCKET + 4 * socket, RX_SIZE, socket ? 0 : 16);
        write8(SOCKET + 4 * socket, TX_SIZE, socket ? 0 : 16);
    }
    if (!open_socket() || !netif_add(&iface, NULL, NULL, NULL, NULL, configure, ethernet_input))
        return;
    netif_set_default(&iface);
    netif_set_up(&iface);
    ready = true;
}

static void close_client(void)
{
    if (client) udp_remove(client);
    client = NULL;
}

void eth_poll(void)
{
    uint32_t now = sys_now();
    if (gateway && (int32_t)(now-lease)>=0) end_gateway();
    if (client && ((did_send && did_receive) || (int32_t)(now - expires) >= 0)) {
        close_client();
    }
    if (ready && (int32_t)(now - check_at) >= 0) {
        check_at = now + 100;
        phy = read8(COMMON, PHYCFGR);
        if ((phy & 1) && !netif_is_link_up(&iface)) {
            netif_set_link_up(&iface);
            apply_address();
        } else if (!(phy & 1) && netif_is_link_up(&iface)) {
            close_client();
            answer_size = 0;
            discovery_clear();
            netif_set_link_down(&iface);
            if (gateway) end_gateway();
            dhcp_stop(&iface);
            netif_set_addr(&iface, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4);
        }
    }
    if (ready && (phy & 1)) poll_frame();
    sys_check_timeouts();
}

void eth_status(char *out, size_t size)
{
    char ip[16], gw[16], addr[13], mask[16];
    ip4addr_ntoa_r(netif_ip4_netmask(&iface), mask, sizeof(mask));
    hex_encode(addr, mac, sizeof(mac));
    ip4addr_ntoa_r(netif_ip4_addr(&iface), ip, sizeof(ip));
    ip4addr_ntoa_r(netif_ip4_gw(&iface), gw, sizeof(gw));
    snprintf(out, size, "w5500=%u ready=%d mac=%s link=%d speed=%d duplex=%s dhcp=%d ip=%s gw=%s mask=%s mode=%s vlan=%u mtu=%u mtu_cfg=1 discovery=%d mr=%02x neighbors=%lu rx=%lu tx=%lu errors=%lu ",
             version, ready, addr, phy & 1, (phy & 1) ? (phy & 2 ? 100 : 10) : 0,
             !(phy & 1) ? "none" : phy & 4 ? "full" : "half",
             ready && dhcp_supplied_address(&iface), ip, gw, mask, !configured?"pending":fixed?"static":"dhcp",vlan,iface.mtu,
             listening,read8(SOCKET,MR),(unsigned long)discovery_version(sys_now()),
             (unsigned long)received, (unsigned long)sent, (unsigned long)errors);
}

// One short-lived UDP exchange on the private lab network, initiated only via Walter's USB serial.
// Peer data is returned as hex and never fed to the command parser.
static void on_reply(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                     const ip_addr_t *from, u16_t port)
{
    (void)arg;
    if (ip_addr_cmp(from, &pcb->remote_ip) && port == pcb->remote_port &&
        !did_receive && p->tot_len && p->tot_len <= sizeof(answer)) {
        answer_size = pbuf_copy_partial(p, answer, p->tot_len, 0);
        did_receive = true;
    }
    pbuf_free(p);
}

// The bench PC can be on another VLAN. Accept canonical RFC1918 unicast
// addresses only, with no resolver, forwarding or public Internet traffic.
static bool lab_address(const char *host, ip4_addr_t *dest)
{
    char canonical[16];
    if (!ip4addr_aton(host, dest) || !ip4addr_ntoa_r(dest, canonical, sizeof(canonical)) ||
        strcmp(host, canonical) || ip4_addr_isbroadcast(dest, &iface) ||
        ip4_addr_cmp(dest, netif_ip4_addr(&iface)) ||
        ip4_addr4(dest) == 255 || ip4_addr4(dest) == 0) return false;
    unsigned a = ip4_addr1(dest), b = ip4_addr2(dest);
    return a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168);
}

void eth_command(const char *cmd, char *out)
{
    if (!strcmp(cmd, "recv")) {
        strcpy(out, "OK ");
        hex_encode(out + 3, answer, answer_size);
        answer_size = 0;
        return;
    }
    if (!ready || !dhcp_supplied_address(&iface)) {
        strcpy(out, "ERR no lease");
        return;
    }
    if (!strncmp(cmd, "udp ", 4)) {
        char host[16];
        unsigned port;
        int pos = 0;
        ip4_addr_t dest;
        if (sscanf(cmd, "udp %15[0-9.] %5u%n", host, &port, &pos) != 2 ||
            !pos || cmd[pos] || port < 1024 || port > 65535 || !lab_address(host, &dest)) {
            strcpy(out, "ERR expected private unicast IP and port 1024-65535");
            return;
        }
        close_client();
        answer_size = 0;
        did_send = did_receive = false;
        client = udp_new();
        if (!client || udp_connect(client, &dest, port) != ERR_OK) {
            close_client();
            strcpy(out, "ERR udp");
            return;
        }
        udp_recv(client, on_reply, NULL);
        expires = sys_now() + 5000;
        snprintf(out, BODY_MAX, "OK %u", client->local_port);
        return;
    }
    if (!client || did_send || (int32_t)(sys_now() - expires) >= 0) {
        strcpy(out, "ERR no active UDP exchange");
        return;
    }
    uint8_t data[256];
    size_t len = strlen(cmd + 5);
    if (!len || len % 2 || len > sizeof(data) * 2 || !hex_decode(data, cmd + 5, len / 2)) {
        strcpy(out, "ERR hex");
        return;
    }
    struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, len / 2, PBUF_RAM);
    did_send = p && pbuf_take(p, data, len / 2) == ERR_OK && udp_send(client, p) == ERR_OK;
    if (p) pbuf_free(p);
    if (!did_send) close_client();
    strcpy(out, did_send ? "OK queued" : "ERR udp");
}
