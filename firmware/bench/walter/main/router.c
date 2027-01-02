#include "lwip/ip4.h"
// Bench only. One PPP session owns UART1 until the modem worker resets it.
// The USB console task owns Pico exchanges. Only the lwIP thread touches LAN.
#include <stdatomic.h>
#include "driver/uart.h"
#include "esp_timer.h"
#include "esp_netif.h"
#include "lwip/tcpip.h"
#include "lwip/dns.h"
#include "lwip/lwip_napt.h"
#include "netif/ppp/pppos.h"
#include "netif/ppp/pppapi.h"
#include "wire.h"
#include "gateway.h"
#include "router.h"
#include "cmux.h"
#include "lte.h"

#define MODEM UART_NUM_1
static struct netif lan, wan;
static QueueHandle_t replies;
static atomic_bool busy, stop, online;
static atomic_int result;
static _Atomic(const char *) reason = "idle";
static atomic_uint started_s;
static GatewayLan subnet;
static atomic_bool managed, direct, forwarding;
static atomic_uint ipv4;
bool router_connected(void) { return online && !stop; }
bool router_direct(void) { return direct && busy; }
bool router_forwarding(void) { return forwarding; }
void router_ip(char *ip)
{
    ip4_addr_t addr = {.addr=ipv4};
    ip4addr_ntoa_r(&addr,ip,16);
}
void router_disconnect(void) { if (busy) stop=true; }

static atomic_uint up, down, dropped, rx, tx, session;
static uint32_t now(void) { return esp_timer_get_time()/1000; }

// Only the modem worker reads or changes framing. The TCP/IP task can
// write PPP concurrently. Each frame is a single serialized UART write.
static bool mux_enabled;
static atomic_uint mux_stage, mux_errors;
static MuxParser parser;
static unsigned opened;
static bool connected;
static char lines[2][128];
static unsigned used[2];
static ppp_pcb *input_pcb;
static bool send_frame(unsigned channel, unsigned type, const void *data, unsigned len)
{
    uint8_t frame[MUX_N1+6];
    unsigned n=mux_encode(frame,channel,type,data,len);
    return n && uart_write_bytes(MODEM,frame,n)==(int)n;
}

static void frame_received(unsigned channel, uint8_t type, uint8_t *data, unsigned len)
{
    if (type==MUX_UA && channel<=2) {
        opened |= 1u<<channel;
        return;
    }
    if ((type&0xef)!=MUX_UIH) return;
    if (!channel) {
        // Acknowledge modem-status commands on the control channel.
        if (len>=4 && len<=MUX_N1 && data[0]==0xe3) {
            data[0]=0xe1;
            send_frame(0,MUX_UIH,data,len);
        }
        return;
    }
    if (channel>2) return;
    if (channel==1 && connected) {
        if (input_pcb && len) {
            rx+=len;
            if (pppos_input_tcpip(input_pcb,data,len)!=ERR_OK) dropped++;
        }
        return;
    }
    char *line=lines[channel-1];
    unsigned *n=&used[channel-1];
    for (unsigned i=0;i<len;i++) {
        if (data[i]=='\r' || data[i]=='\n') {
            line[*n]=0;
            if (channel==1 && !strncmp(line,"CONNECT",7)) connected=true;
            if (channel==2 && !strncmp(line,"+CESQ:",6)) lte_measurement(line);
            *n=0;
        } else if (*n<127) line[(*n)++]=data[i];
    }
}

static void receive_mux(unsigned ms)
{
    uint8_t buf[512];
    int n=uart_read_bytes(MODEM,buf,sizeof buf,pdMS_TO_TICKS(ms));
    for (int i=0;i<n;i++) mux_input(&parser,buf[i],frame_received);
    mux_errors=parser.errors;
}

static bool dial_mux(void)
{
    memset(&parser,0,sizeof parser);
    used[0]=used[1]=opened=0;
    connected=false;
    vTaskDelay(pdMS_TO_TICKS(100));
    for (unsigned i=0;i<=2;i++) {
        mux_stage=1+i;
        for (unsigned retry=0;retry<3 && !(opened&(1u<<i));retry++) {
            if (!send_frame(i,MUX_SABM,NULL,0)) return false;
            uint32_t start=now();
            while (!stop && !(opened&(1u<<i)) && now()-start<700) receive_mux(10);
        }
        if (!(opened&(1u<<i)) || stop) return false;
    }
    mux_stage=4;
    const char cmd[]="ATD*99***1#\r\n";
    if (!send_frame(1,MUX_UIH,cmd,sizeof cmd-1)) return false;
    uint32_t start=now();
    while (!connected && !stop && now()-start<15000) receive_mux(10);
    if (connected) mux_stage=5;
    return connected;
}

bool router_busy(void) { return busy; }
bool router_request(bool background)
{
    if (busy) return false;
    direct = background;
    forwarding = !background;
    managed = false;
    stop = online = false;
    up = down = dropped = rx = tx = 0;
    session++;
    reason = "dial";
    started_s = esp_timer_get_time()/1000000;
    result = -1;
    busy = true;
    return true;
}

void router_cancel(void) { stop = true; forwarding = false; busy = false; }
static void detach(void *unused);
static void halt(const char *why)
{
    reason = why;
    forwarding = managed = false;
    if (!direct) stop = true;
}
void router_stop(void) { if (forwarding) halt("operator"); }
void router_status(char *out, size_t size)
{
    unsigned elapsed = busy && forwarding ? esp_timer_get_time()/1000000 - started_s : 0;
    snprintf(out,size,"OK gateway=%s reason=%s managed=%d elapsed_s=%u result=%d up=%u down=%u drops=%u serial_rx=%u serial_tx=%u session=%u mux=%u fcs=%u",
             !busy || !forwarding ? "off" : stop ? "stopping" : online ? "online" : "dialing",
             atomic_load(&reason),busy && forwarding && managed,elapsed, (int)result,(unsigned)up,(unsigned)down,(unsigned)dropped,(unsigned)rx,(unsigned)tx,(unsigned)session,(unsigned)mux_stage,(unsigned)mux_errors);
}

static u32_t serial_out(ppp_pcb *pcb, const void *data, u32_t len, void *ctx)
{
    if (mux_enabled) {
        unsigned sent=0;
        while (sent<len) {
            unsigned part=len-sent>MUX_N1?MUX_N1:len-sent;
            if (!send_frame(1,MUX_UIH,(const uint8_t *)data+sent,part)) break;
            sent+=part;
        }
        tx+=sent;
        return sent;
    }
    int n = uart_write_bytes(MODEM,data,len);
    if (n < 0) return 0;
    tx += n;
    return n;
}

static err_t to_pico(struct netif *iface, struct pbuf *p, const ip4_addr_t *dest)
{
    static Packet back;
    if (!forwarding || !online || stop || p->tot_len > iface->mtu) return ERR_IF;
    back.len = pbuf_copy_partial(p,back.bytes,p->tot_len,0);
    if (!permitted(back.bytes,back.len,true,subnet) || !xQueueSend(replies,&back,0)) {
        dropped++;
        return ERR_IF;
    }
    down += back.len;
    return ERR_OK;
}

static unsigned lan_mtu=GW_MTU;
static err_t init_lan(struct netif *iface)
{
    iface->name[0]='b';
    iface->name[1]='g';
    iface->mtu=lan_mtu;
    iface->output=to_pico;
    return ERR_OK;
}

static void link_status(ppp_pcb *pcb, int error, void *ctx)
{
    if (stop) return; // Ignore the local PPPERR_USER close callback.
    result = error;
    reason = "ppp";
    if (error || stop || ip4_addr_isany_val(*netif_ip4_addr(&wan))) {
        online = false;
        stop = true;
        return;
    }
    ipv4 = netif_ip4_addr(&wan)->addr;
    netif_set_default(&wan);
    ip_addr_t resolver;
    if (ip_addr_isany(dns_getserver(0))) {
        IP_ADDR4(&resolver,1,1,1,1);
        dns_setserver(0,&resolver);
    }
    online = true;
    reason = direct ? "idle" : "active";
}

static void attach(void *unused)
{
    if (netif_is_up(&lan) || !online || stop) return;
    ip4_addr_t ip, mask;
    ip.addr=lwip_htonl(subnet.ip);
    mask.addr=lwip_htonl(subnet.mask);
    // Never make the PPP endpoint reachable through the LAN.
    if (!((lwip_ntohl(ipv4)^subnet.ip)&subnet.mask)) return;
    if (!netif_add(&lan,&ip,&mask,IP4_ADDR_ANY4,NULL,init_lan,tcpip_input)) return;
    netif_set_link_up(&lan);
    netif_set_up(&lan);
    if (!ip_napt_enable_netif(&lan,1)) detach(NULL);
}

bool router_forward(bool remote)
{
    if (!direct || !online || stop || forwarding) return false;
    xQueueReset(replies);
    started_s = esp_timer_get_time()/1000000;
    up = down = dropped = 0;
    managed = remote;
    reason = "active";
    forwarding = true;
    return true;
}

static void detach(void *unused)
{
    if (netif_is_up(&lan)) {
        ip_napt_enable_netif(&lan,0);
        netif_set_down(&lan);
        netif_remove(&lan);
    }
}

// Runs synchronously in the TCP/IP thread. Never queue a packet beyond a grant.
static void from_pico(void *ctx)
{
    Packet *pkt = ctx;
    if (!forwarding || !online || stop) return;
    struct pbuf *p = pbuf_alloc(PBUF_RAW,pkt->len,PBUF_RAM);
    if (!p) { dropped++; return; }
    pbuf_take(p,pkt->bytes,pkt->len);
    up += pkt->len;
    ip4_input(p,&lan);
}

void router_poll(const char *(*exchange)(const char *))
{
    static bool enabled;
    static Packet pkt;
    static char cmd[BG_FRAME_MAX];
    if (!forwarding || !online || stop) {
        if (enabled) { exchange("gw off"); tcpip_callback_wait(detach,NULL); }
        enabled = false;
        return;
    }
    if (!enabled) {
        const char *profile=exchange("gw begin");
        unsigned ip,mask,mtu=GW_MTU;
        if (sscanf(profile,"OK %8x %8x %4u",&ip,&mask,&mtu)<2 ||
            (mtu<GW_MIN_MTU || mtu>GW_MTU)) {
            halt(!strcmp(profile,"ERR address")?"address":"link");
            return;
        }
        lan_mtu=mtu;
        subnet=(GatewayLan){ip,mask};
        if (!usable_lan(subnet) || tcpip_callback_wait(attach,NULL)!=ERR_OK || !netif_is_up(&lan)) {
            exchange("gw off");
            halt("subnet");
            return;
        }
        enabled=true;
        return;
    }
    const char *req = "gw poll";
    if (enabled && xQueueReceive(replies,&pkt,0)) {
        strcpy(cmd,"gw tx ");
        hex_encode(cmd+6,pkt.bytes,pkt.len);
        req = cmd;
    }
    const char *r = exchange(req);
    if (strcmp(r,"OK") && strncmp(r,"OK ",3)) { halt("pico"); tcpip_callback_wait(detach,NULL); return; }
    enabled = true;
    if (!r[2]) return;
    size_t len = strlen(r+3);
    if (len%2 || len/2 > GW_MTU || !hex_decode(pkt.bytes,r+3,len/2) ||
        !permitted(pkt.bytes,len/2,false,subnet)) { dropped++; return; }
    pkt.len = len/2;
    if (tcpip_callback_wait(from_pico,&pkt) != ERR_OK) dropped++;
}

static bool dial(void)
{
    const char cmd[] = "ATD*99***1#\r\n";
    uart_write_bytes(MODEM,cmd,sizeof(cmd)-1);
    char line[128];
    size_t used = 0;
    uint32_t start = now();
    while (!stop && now()-start < 20000) {
        char c;
        if (uart_read_bytes(MODEM,&c,1,pdMS_TO_TICKS(100)) != 1) continue;
        if (c != '\r' && c != '\n') {
            if (used+1 < sizeof(line)) line[used++]=c;
            continue;
        }
        line[used]=0;
        used=0;
        if (!strncmp(line,"CONNECT",7)) return true;
        if (strstr(line,"ERROR") || strstr(line,"NO CARRIER")) return false;
    }
    return false;
}

void router_session(bool multiplex)
{
    mux_enabled=multiplex;
    if (!replies) replies = xQueueCreate(12,sizeof(Packet));
    if (!replies || esp_netif_init() != ESP_OK || !(multiplex ? dial_mux() : dial())) {
        result = -2;
        forwarding = false; busy = false;
        return;
    }
    xQueueReset(replies);
    ppp_pcb *pcb = pppapi_pppos_create(&wan,serial_out,link_status,NULL);
    if (!pcb) { result = -3; forwarding = false; busy = false; return; }
    input_pcb=pcb;
    ppp_set_usepeerdns(pcb,1);
    if (pppapi_connect(pcb,0) != ERR_OK) stop = true;
    uint32_t start = now();
    uint32_t last_query=start-30000u;
    // Only negotiation has a timeout. Once online, run until stop or link loss.
    while (!stop && (online || now()-start < 30000)) {
        if (multiplex) {
            if (online && now()-last_query>=30000) {
                const char cmd[]="AT+CESQ\r\n";
                send_frame(2,MUX_UIH,cmd,sizeof cmd-1);
                last_query=now();
                mux_stage=6;
            }
            receive_mux(2);
            continue;
        }
        uint8_t buf[512];
        int n = uart_read_bytes(MODEM,buf,sizeof(buf),pdMS_TO_TICKS(2));
        if (n > 0) {
            rx += n;
            if (pppos_input_tcpip(pcb,buf,n) != ERR_OK) dropped++;
        }
    }
    if (!stop) reason = "negotiation";
    stop = true;
    online = forwarding = managed = false;
    tcpip_callback_wait(detach,NULL);
    input_pcb=NULL;
    pppapi_close(pcb,1);
    while (pppapi_free(pcb) != ERR_OK) {
        // Keep forwarding off and the console alive while PPP releases UART1.
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    forwarding = false; busy = false;
}
