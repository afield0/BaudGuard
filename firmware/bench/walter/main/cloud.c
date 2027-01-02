// Outbound LTE management. The console task alone talks to Pico and the modem
// worker. The transport task owns TLS and exchanges bounded messages with it.
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_sntp.h"
#include "esp_crt_bundle.h"
#include "esp_transport_ws.h"
#include "lwip/sockets.h"
#include "esp_transport_ssl.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "cJSON.h"
#include "cloud.h"
#include "gateway.h"
#include "lte.h"
#include "router.h"

#define WAIT(ms) vTaskDelay(pdMS_TO_TICKS(ms))
#define ALNUM "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
typedef struct {
    char host[128], id[33], token[97], apn[49], net[64];
    char plmn[7], setup_id[17]; // Appended for existing installations.
    uint8_t forward, discovery;
} Config;
static Config cfg;
static nvs_handle_t store;
static uint32_t boot_id;
static atomic_uint last_ack, acknowledgments, connections, status, pings;
static atomic_int failure;
static _Atomic(const char *) phase = "unpaired";
static QueueHandle_t requests, responses;
static bool enabled, reconnect;
static unsigned retry_at, revision;
static char modem[512], pico[768], desired_net[64];
static uint32_t now(void) { return esp_timer_get_time()/1000000; }
static bool save(const Config *next)
{
    return store && !nvs_set_blob(store,"profile",next,sizeof *next) && !nvs_commit(store);
}

static Config draft;
static enum { IDLE, APN, OPERATOR, HOST, DEVICE, KEY, CONFIRM } step;
static unsigned deadline;

bool setup_active(void) { return step!=IDLE; }
const char *cloud_operator(void) { return enabled ? cfg.plmn : ""; }

static void cancel_setup(void)
{
    memset(&draft,0,sizeof draft);
    step=IDLE;
}

static bool valid_labels(const char *s)
{
    size_t label=0;
    if (!*s || s[strspn(s,ALNUM ".-")]) return false;
    for (;*s;s++) {
        if (*s=='.') {
            if (!label || s[-1]=='-') return false;
            label=0;
        } else if ((!label && *s=='-') || ++label>63) return false;
    }
    return label && s[-1]!='-';
}

static bool same_device(void)
{
    return enabled && !strcmp(cfg.host,draft.host) && !strcmp(cfg.id,draft.id);
}

// Only reached by the physical USB line reader. No local echo or key readback.
const char *setup_line(const char *line,char *reply,size_t size)
{
    if (step!=IDLE && !strcmp(line,"/cancel")) {
        cancel_setup();
        return "OK cancelled";
    }
    deadline=now()+300;
    switch (step) {
    case IDLE:
        if (enabled) draft=cfg;
        else {
            strcpy(draft.net,"net dhcp");
            strcpy(draft.apn,"simbase");
        }
        step=APN;
        snprintf(reply,size,"BaudGuard setup. Enter keeps bracketed values. /cancel exits. Disable terminal echo and logging.\r\nAPN [%s]",draft.apn);
        break;
    case APN:
        if (*line) {
            if (strlen(line)>=sizeof draft.apn || !valid_labels(line)) return "ERR Enter a valid APN (1-48 characters)";
            strcpy(draft.apn,line);
        }
        step=OPERATOR;
        snprintf(reply,size,"LTE operator, auto or numeric MCC+MNC [%s]",*draft.plmn?draft.plmn:"auto");
        break;
    case OPERATOR:
        if (!strcmp(line,"auto")) draft.plmn[0]=0;
        else if (*line) {
            size_t n=strlen(line);
            if ((n!=5 && n!=6) || strspn(line,"0123456789")!=n)
                return "ERR Enter auto or a 5-6 digit operator code";
            strcpy(draft.plmn,line);
        }
        step=HOST;
        snprintf(reply,size,"Management hostname without scheme or port [%s]",draft.host);
        break;
    case HOST:
        if (*line || !*draft.host) {
            if (strlen(line)>=sizeof draft.host || !strchr(line,'.') || !valid_labels(line))
                return "ERR Enter a DNS hostname only";
            strcpy(draft.host,line);
        }
        step=DEVICE;
        snprintf(reply,size,"Device ID [%s]",draft.id);
        break;
    case DEVICE:
        if (*line || !*draft.id) {
            if (!strspn(line,ALNUM) || strlen(line)>=sizeof draft.id || line[strspn(line,ALNUM "_-")])
                return "ERR Enter the device ID shown in the dashboard";
            strcpy(draft.id,line);
        }
        step=KEY;
        return same_device() ? "Management key (hidden) [keep existing]" : "Management key (hidden, required)";
    case KEY:
        if (*line || !same_device()) {
            if (strlen(line)!=43 || line[strspn(line,ALNUM "_-")]) return "ERR Paste the 43-character management key";
            strcpy(draft.token,line);
        }
        step=CONFIRM;
        snprintf(reply,size,"APN=%s network=%s host=%s device=%s\r\nType save to apply and restart, or /cancel",
                 draft.apn,*draft.plmn?draft.plmn:"auto",draft.host,draft.id);
        break;
    case CONFIRM:
        if (strcmp(line,"save")) return "Type save or /cancel";
        if (!same_device()) { strcpy(draft.net,"net dhcp"); draft.forward=draft.discovery=0; }
        snprintf(draft.setup_id,sizeof draft.setup_id,"%08x%08x",(unsigned)esp_random(),(unsigned)esp_random());
        if (!save(&draft)) return "ERR storage. Retry save or /cancel";
        cancel_setup();
        return "OK restarting";
    }
    return reply;
}

const char *cloud_command(const char *line, char *reply, size_t size)
{
    if (!strcmp(line,"cloud")) {
        snprintf(reply,size,"OK state=%s http=%u sessions=%u ack_age=%u heap=%u ppp=%d ping=%u last_error=%d",
                 atomic_load(&phase),(unsigned)status,(unsigned)connections,
                 last_ack ? (unsigned)(now()-last_ack) : 0,(unsigned)esp_get_free_heap_size(),
                 router_connected(),(unsigned)pings,(int)failure);
        return reply;
    }
    if (!strcmp(line,"cloud clear")) {
        if (!store || nvs_erase_all(store) || nvs_commit(store)) return "ERR storage";
        return "OK restarting";
    }
    if (!strcmp(line,"cloud show")) {
        if (!enabled) return "OK unconfigured. Type setup";
        snprintf(reply,size,"OK apn=%s network=%s host=%s device=%s",cfg.apn,
                 *cfg.plmn?cfg.plmn:"auto",cfg.host,cfg.id);
        return reply;
    }
    return "ERR cloud command";
}

typedef struct { char text[2048]; bool poll; } Message;
static atomic_bool streaming;
static bool send_text(esp_transport_handle_t ws, Message *m)
{
    int len = strlen(m->text);
    return !len || esp_transport_ws_send_raw(ws,WS_TRANSPORT_OPCODES_TEXT|WS_TRANSPORT_OPCODES_FIN,
                                             m->text,len,8000)==len;
}
static bool exchange_message(esp_transport_handle_t ws, Message *m)
{
    return xQueueSend(requests,m,0) && xQueueReceive(responses,m,portMAX_DELAY) && send_text(ws,m);
}
static int session(esp_transport_handle_t ws)
{
    // ESP-IDF sends the WS header and body as separate TLS writes. Avoid
    // waiting for the header's TCP acknowledgment before sending the body.
    int enabled=1;
    if (setsockopt(esp_transport_get_socket(ws),IPPROTO_TCP,TCP_NODELAY,&enabled,sizeof enabled))
        ESP_LOGW("cloud","TCP_NODELAY unavailable");
    int64_t interactive_until=0;
    Message m={0};
    streaming=false;
    unsigned next=0, start=now();
    phase="authenticating";
    connections++;
    while (router_connected() && now()-start<35) {
        if (now()>=next) {
            m.text[0]=0;
            if (!exchange_message(ws,&m)) return 1;
            next=now()+5;
        }
        if (streaming) {
            m.poll=true;
            if (!exchange_message(ws,&m)) return 10;
            m.poll=false;
            if (m.text[0]) interactive_until=esp_timer_get_time()+150000;
        }
        // Poll promptly during a burst, then return to the idle interval.
        int interval=esp_timer_get_time()<interactive_until ? 4 : 35;
        int ready=esp_transport_poll_read(ws,streaming?interval:1000);
        if (ready<0) return 2;
        if (!ready) continue;
        // LTE may leave radio idle between packets. Give the entire frame
        // more time than the polling interval, including the ping payload.
        int n=esp_transport_read(ws,m.text,sizeof(m.text)-1,8000);
        if (n<0) return n;
        int len=esp_transport_ws_get_read_payload_len(ws);
        int opcode=esp_transport_ws_get_read_opcode(ws);
        if (opcode==WS_TRANSPORT_OPCODES_CLOSE) return 3;
        if (opcode==WS_TRANSPORT_OPCODES_PING) {
            if (esp_transport_ws_send_raw(ws,WS_TRANSPORT_OPCODES_PONG|WS_TRANSPORT_OPCODES_FIN,
                                          m.text,n,8000)!=n) return 4;
            pings++;
            continue;
        }
        if (!n || opcode==WS_TRANSPORT_OPCODES_PONG) continue;
        if (len>=sizeof(m.text) || !esp_transport_ws_get_fin_flag(ws) ||
            opcode!=WS_TRANSPORT_OPCODES_TEXT) return 5;
        while (n<len) {
            int more=esp_transport_read(ws,m.text+n,len-n,5000);
            if (more<=0) return 6;
            n+=more;
        }
        m.text[n]=0;
        unsigned prev=acknowledgments;
        if (!exchange_message(ws,&m)) return 7;
        if (prev!=acknowledgments) {
            start=now();
            phase="online";
        } else if (!m.text[0]) next=0;
        else if (streaming) interactive_until=esp_timer_get_time()+150000;
    }
    return router_connected()?8:9;
}
static void transport(void *unused)
{
    bool clock_started=false;
    unsigned failures=0;
    for (;;) {
        phase="waiting_lte";
        while (!router_connected() || !router_direct()) WAIT(500);
        if (!clock_started) {
            esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
            esp_sntp_setservername(0,"time.cloudflare.com");
            esp_sntp_init();
            clock_started=true;
        }
        phase="clock";
        for (int i=0;i<60 && router_connected() && time(NULL)<1700000000;i++) WAIT(500);
        if (!router_connected()) continue;
        if (time(NULL)<1700000000) {
            static bool alternate;
            alternate=!alternate;
            esp_sntp_setservername(0,alternate?"time.google.com":"time.cloudflare.com");
            esp_sntp_restart();
            continue;
        }
        phase="connecting";
        char path[80],auth[108];
        snprintf(path,sizeof path,"/v1/heartbeat/%s",cfg.id);
        snprintf(auth,sizeof auth,"Bearer %s",cfg.token);
        esp_transport_handle_t tls=esp_transport_ssl_init();
        esp_transport_handle_t ws=tls?esp_transport_ws_init(tls):NULL;
        unsigned prev=acknowledgments;
        if (ws) {
            esp_transport_ssl_crt_bundle_attach(tls,esp_crt_bundle_attach);
            esp_transport_ws_config_t options={.ws_path=path,.auth=auth,.propagate_control_frames=true};
            if (!esp_transport_ws_set_config(ws,&options)) {
                int rc=esp_transport_connect(ws,cfg.host,443,20000);
                status=esp_transport_ws_get_upgrade_request_status(ws);
                if (!rc) failure=session(ws);
            }
            esp_transport_close(ws);
            esp_transport_destroy(ws);
        }
        if (tls) esp_transport_destroy(tls);
        if (prev!=acknowledgments) failures=0;
        streaming=false;
        phase="retry";
        if (++failures>=5 && !router_forwarding()) {
            router_disconnect();
            failures=0;
        }
        WAIT(status==403?60000:3000*(failures<9?failures+1:10));
    }
}

const char *cloud_init(uint32_t boot)
{
    boot_id=boot;
    esp_log_level_set("transport_ws",ESP_LOG_NONE); // Never print Authorization on an upgrade error.
    size_t len=sizeof cfg;
    if (nvs_flash_init() || nvs_open("management",NVS_READWRITE,&store)) {
        phase="storage_error";
        return NULL;
    }
    if (nvs_get_blob(store,"profile",&cfg,&len) || (len!=sizeof cfg && len!=offsetof(Config,discovery) && len!=offsetof(Config,forward) && len!=offsetof(Config,plmn))) return NULL;
    strcpy(desired_net,cfg.net);
    requests=xQueueCreate(1,sizeof(Message));
    responses=xQueueCreate(1,sizeof(Message));
    if (!requests || !responses || xTaskCreate(transport,"cloud",12288,NULL,3,NULL)!=pdPASS) {
        phase="memory_error";
        return NULL;
    }
    enabled=true;
    return cfg.apn;
}

static const char *field(const char *src,const char *name)
{
    static char value[64];
    size_t n=strlen(name);
    while (*src) {
        if (!strncmp(src,name,n) && src[n]=='=') {
            src+=n+1;
            strlcpy(value,src,sizeof value);
            value[strcspn(value," ")]='\0';
            return value;
        }
        src+=strcspn(src," ");
        src+=strspn(src," ");
    }
    return "";
}
static unsigned number(const char *src,const char *name)
{
    return strtoul(field(src,name),NULL,10);
}
static bool pending_discovery=true, snapshot_required=true;
static unsigned neighbor_version, sent_session;
static void sample(char *out,int size,const char *(*exchange)(const char *))
{
    char gateway[256], boot[12],ip[16];
    snprintf(boot,sizeof boot,"%08x",(unsigned)boot_id);
    router_status(gateway,sizeof gateway);
    router_ip(ip);
    cJSON *o=cJSON_CreateObject();
    cJSON_AddStringToObject(o,"boot",boot);
    cJSON_AddNumberToObject(o,"uptime",now());
    if (number(pico,"pico")) cJSON_AddNumberToObject(o,"pico",number(pico,"ms")/1000);
    else cJSON_AddNullToObject(o,"pico");
    cJSON_AddStringToObject(o,"registration",field(modem,"registration"));
    cJSON_AddStringToObject(o,"operator",field(modem,"operator"));
    cJSON_AddStringToObject(o,"lte_ip",ip);
    cJSON_AddStringToObject(o,"lte_state","direct");
    cJSON_AddStringToObject(o,"selection",*cfg.plmn?cfg.plmn:"auto");
    cJSON_AddBoolToObject(o,"forward_enabled",cfg.forward);
    cJSON_AddBoolToObject(o,"data",router_connected());
    // The signal command reads a task snapshot, never the PPP UART.
    char radio[144];
    lte_command("signal",radio,sizeof radio);
    int power;
    float quality;
    int parsed=sscanf(radio,"OK rsrp_dbm=%d rsrq_db=%f",&power,&quality);
    if (parsed>=1) {
        cJSON_AddNumberToObject(o,"signal",power);
        cJSON_AddNumberToObject(o,"signal_uptime",number(radio,"measured"));
    } else cJSON_AddNullToObject(o,"signal");
    if (parsed==2) cJSON_AddNumberToObject(o,"quality",quality);
    else cJSON_AddNullToObject(o,"quality");
    cJSON_AddStringToObject(o,"band","-");
    cJSON_AddStringToObject(o,"channel","-");
    cJSON_AddBoolToObject(o,"link",number(pico,"link"));
    cJSON_AddNumberToObject(o,"speed",number(pico,"speed"));
    cJSON_AddBoolToObject(o,"dhcp",number(pico,"dhcp"));
    cJSON_AddNumberToObject(o,"usb",number(pico,"serial"));
    cJSON_AddNumberToObject(o,"errors",number(pico,"bad")+number(pico,"overflow"));
    cJSON_AddStringToObject(o,"eth_ip",field(pico,"ip"));
    cJSON_AddStringToObject(o,"eth_mask",field(pico,"mask"));
    cJSON_AddStringToObject(o,"eth_mode",field(pico,"mode"));
    if (*field(pico,"vlan") && strcmp(field(pico,"mode"),"pending"))
        cJSON_AddNumberToObject(o,"eth_vlan",number(pico,"vlan"));
    if (number(pico,"mtu_cfg") && strcmp(field(pico,"mode"),"pending"))
        cJSON_AddNumberToObject(o,"eth_mtu",number(pico,"mtu"));
    cJSON_AddStringToObject(o,"eth_router",field(pico,"gw"));
    if (*field(pico,"mr")) {
        bool listening=number(pico,"discovery");
        int mr=strtol(field(pico,"mr"),NULL,16);
        cJSON_AddBoolToObject(o,"discovery",listening);
        cJSON_AddBoolToObject(o,"mac_filter",(mr&0x80)!=0);
        if (listening!=cfg.discovery || mr!=(cfg.discovery?4:132)) pending_discovery=true;
        unsigned version=number(pico,"neighbors");
        if (!listening || !number(pico,"link")) snapshot_required=true;
        else if (snapshot_required || sent_session!=connections || version!=neighbor_version) {
            const char *reply=exchange("neighbors");
            cJSON *entries=!strncmp(reply,"OK [",4)?cJSON_Parse(reply+3):NULL;
            if (cJSON_IsArray(entries)) {
                cJSON_AddItemToObject(o,"neighbors",entries);
                sent_session=connections;
                neighbor_version=version;
                snapshot_required=false;
            } else cJSON_Delete(entries);
        }
    } else snapshot_required=true;
    cJSON_AddStringToObject(o,"gateway",field(gateway,"gateway"));
    cJSON_AddStringToObject(o,"gateway_reason",field(gateway,"reason"));
    cJSON_AddBoolToObject(o,"managed",number(gateway,"managed"));
    cJSON_AddNumberToObject(o,"elapsed",number(gateway,"elapsed_s"));
    cJSON_AddNumberToObject(o,"rx",number(gateway,"down"));
    cJSON_AddNumberToObject(o,"tx",number(gateway,"up"));
    cJSON_AddNumberToObject(o,"lte_rx",number(gateway,"serial_rx"));
    cJSON_AddNumberToObject(o,"lte_tx",number(gateway,"serial_tx"));
    cJSON_AddNumberToObject(o,"lte_session",number(gateway,"session"));
    cJSON_AddNumberToObject(o,"drops",number(gateway,"drops"));
    if (!cJSON_PrintPreallocated(o,out,size,false)) out[0]=0;
    cJSON_Delete(o);
}

static const char *text(cJSON *o,const char *key)
{
    const char *v=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o,key));
    return v?v:"";
}
static bool pending_net=true;
static const char *apply(cJSON *settings,unsigned rev)
{
    cJSON *forward=cJSON_GetObjectItemCaseSensitive(settings,"forward");
    if (!cJSON_IsBool(forward)) return "Update the management server.";
    bool enable=cJSON_IsTrue(forward);
    cJSON *choice=cJSON_GetObjectItemCaseSensitive(settings,"discovery");
    if (!cJSON_IsBool(choice)) return "Update the management server.";
    bool discover=cJSON_IsTrue(choice);
    cJSON *tag=cJSON_GetObjectItemCaseSensitive(settings,"vlan");
    if (!cJSON_IsNumber(tag) || tag->valuedouble!=tag->valueint ||
        tag->valueint<0 || tag->valueint>4094) return "Invalid or missing VLAN setting.";
    cJSON *mtu=cJSON_GetObjectItemCaseSensitive(settings,"mtu");
    if (!cJSON_IsNumber(mtu) || mtu->valuedouble!=mtu->valueint ||
        mtu->valueint<GW_MIN_MTU || mtu->valueint>GW_MTU) return "Invalid or missing IP MTU.";
    char cmd[sizeof cfg.net];
    if (tag->valueint) snprintf(cmd,sizeof cmd,"net vid %d mtu %d ",tag->valueint,mtu->valueint);
    else snprintf(cmd,sizeof cmd,"net mtu %d ",mtu->valueint);
    size_t offset=strlen(cmd);
    if (!strcmp(text(settings,"mode"),"dhcp")) strcpy(cmd+offset,"dhcp");
    else {
        const char *ip=text(settings,"address"), *gw=text(settings,"router");
        cJSON *prefix=cJSON_GetObjectItem(settings,"prefix");
        if (strcmp(text(settings,"mode"),"static") || !cJSON_IsNumber(prefix) ||
            prefix->valueint<1 || prefix->valueint>30 || !*ip || strlen(ip)>15 || strlen(gw)>15 ||
            ip[strspn(ip,"0123456789.")] || gw[strspn(gw,"0123456789.")]) return "Invalid network.";
        int n=snprintf(cmd+offset,sizeof cmd-offset,"static %s %d %s",ip,prefix->valueint,*gw?gw:"0.0.0.0");
        if (n<0 || (size_t)n>=sizeof cmd-offset) return "Network profile too long.";
    }
    bool change=strcmp(cmd,desired_net)!=0;
    if (change || cfg.forward!=enable || cfg.discovery!=discover) {
        Config next=cfg;
        strcpy(next.net,cmd);
        next.forward=enable;
        next.discovery=discover;
        if (!save(&next)) return "Could not persist settings.";
        if (change || !enable) router_stop();
        if (cfg.discovery!=discover) pending_discovery=true;
        cfg.discovery=discover;
        cfg.forward=enable;
        strcpy(cfg.net,cmd);
        strcpy(desired_net,cmd);
        if (change) pending_net=true;
    }
    if (pending_net) return "Waiting for Ethernet configuration.";
    if (pending_discovery) return "Waiting for MAC filter confirmation.";
    revision=rev;
    return NULL;
}

// Only the console task owns this state. The transport task uses the flag
// to request local reads without sending idle polls over LTE.
typedef struct {
    char id[25], handle[9];
    unsigned until, epoch;
} SerialPort;
#define PORT_COUNT 4
static SerialPort ports[PORT_COUNT];

static bool active_port(const SerialPort *port)
{
    return port->epoch==connections && port->until>now();
}

static void console_reply(Message *m, const char *id, const char *event, const char *data)
{
    snprintf(m->text,sizeof m->text,
             "{\"serial\":\"%s\",\"event\":\"%s\",\"data\":\"%s\"}",id,event,data);
}

static void console_read(Message *m, const char *(*exchange)(const char *))
{
    m->text[0]=0;
    static unsigned next_port;
    for (unsigned i=0;i<PORT_COUNT;i++) {
        SerialPort *port=&ports[next_port++ % PORT_COUNT];
        if (!active_port(port)) continue;
        char cmd[24];
        snprintf(cmd,sizeof cmd,"read %s",port->handle);
        const char *r=exchange(cmd);
        if (!strncmp(r,"OK ",3) && strlen(r+3)<=512 && !r[3+strspn(r+3,"0123456789abcdef")]) {
            if (r[3]) console_reply(m,port->id,"rx",r+3);
        } else {
            port->until=0;
            console_reply(m,port->id,"error","Serial read failed or adapter detached");
        }
        return;
    }
    streaming=false;
}

// Construct only allowlisted Pico operations. Remote input never enters
// Walter's USB command parser. All serial payloads remain hex on the wire.
static void console_command(Message *m,cJSON *o,const char *id,const char *(*exchange)(const char *))
{
    const char *op=text(o,"op");
    static char cmd[544];
    if (strlen(id)!=24 || id[strspn(id,"0123456789abcdef")]) return;
    SerialPort *port=NULL;
    if (!strcmp(op,"open")) {
        const char *h=text(o,"handle");
        cJSON *rate=cJSON_GetObjectItemCaseSensitive(o,"baud");
        if (strlen(h)!=8 || h[strspn(h,"0123456789abcdef")] || !cJSON_IsNumber(rate) ||
            rate->valueint!=rate->valuedouble || rate->valueint<1200 || rate->valueint>230400) return;
        for (unsigned i=0;i<PORT_COUNT;i++) {
            if (!active_port(&ports[i])) port=&ports[i];
            else if (!strcmp(ports[i].handle,h)) { port=&ports[i]; break; }
        }
        if (!port) {
            console_reply(m,id,"error","Refresh USB adapters");
            return;
        }
        port->until=0;
        snprintf(cmd,sizeof cmd,"baud %s %d",h,rate->valueint);
        if (strcmp(exchange(cmd),"OK")) {
            console_reply(m,id,"error","Cannot set baud rate. Refresh ports");
            return;
        }
        strcpy(port->id,id);
        strcpy(port->handle,h);
        port->epoch=connections;
        port->until=now()+30;
        streaming=true;
        console_reply(m,id,"open","");
        return;
    }
    for (unsigned i=0;i<PORT_COUNT;i++)
        if (active_port(&ports[i]) && !strcmp(ports[i].id,id)) port=&ports[i];
    if (!port) return;
    if (!strcmp(op,"close")) {
        port->until=0;
    } else if (!strcmp(op,"keep")) {
        port->until=now()+30;
        console_reply(m,id,"alive","");
    } else if (!strcmp(op,"write")) {
        const char *data=text(o,"data");
        size_t len=strlen(data);
        if (!len || len>512 || len%2 || data[strspn(data,"0123456789abcdef")]) return;
        snprintf(cmd,sizeof cmd,"write %s %s",port->handle,data);
        char expected[16];
        snprintf(expected,sizeof expected,"OK %u",(unsigned)(len/2));
        if (!strcmp(exchange(cmd),expected)) console_reply(m,id,"sent","");
        else {
            port->until=0;
            console_reply(m,id,"error","Write unconfirmed. Check target before retrying");
        }
    }
}

static void process(Message *msg,const char *(*exchange)(const char *))
{
    cJSON *o=cJSON_Parse(msg->text);
    msg->text[0]=0;
    if (!o) return;
    const char *id=text(o,"id"), *cmd=text(o,"command"), *error=NULL;
    unsigned rev=0;
    static unsigned reported;
    if (cJSON_IsNumber(cJSON_GetObjectItem(o,"ack"))) {
        last_ack=now();
        acknowledgments++;
        cJSON *version=cJSON_GetObjectItem(o,"revision");
        if (!cJSON_IsNumber(version) || version->valueint<=0) goto done;
        rev=version->valueint;
        if (reported==connections && rev==revision && !pending_net && !pending_discovery) goto done;
        if (rev!=revision || pending_net || pending_discovery) error=apply(cJSON_GetObjectItem(o,"settings"),rev);
        reported=connections;
    } else if (*id && strlen(id)<=48 && !id[strspn(id,ALNUM "_-")]) {
        if (!strcmp(cmd,"serial")) {
            console_command(msg,o,id,exchange);
            goto done;
        }
        if (!strcmp(cmd,"ports")) {
            const char *r=exchange("usb");
            if (!strncmp(r,"OK ",3) && strlen(r+3)<512 && !r[3+strspn(r+3,ALNUM ": ")]) {
                snprintf(msg->text,sizeof msg->text,
                         "{\"result\":{\"id\":\"%s\",\"ok\":true,\"message\":\"%s\"}}",id,r+3);
                goto done;
            }
            error="Cannot list USB adapters.";
        } else if (!strcmp(cmd,"reconnect") && !router_forwarding()) reconnect=true;
        else error="Unsupported or busy.";
    } else goto done; // Refresh schedules another report in the transport task.
    snprintf(msg->text,sizeof msg->text,
             "{\"result\":{\"revision\":%u,\"id\":\"%.48s\",\"ok\":%s,\"message\":\"%s\"}}",
             rev,rev?"":id,error?"false":"true",error?error:rev?"Settings applied.":"Command accepted.");
done:
    cJSON_Delete(o);
}

void cloud_poll(const char *(*exchange)(const char *))
{
    static Message msg;
    static unsigned next_check, last_uptime, disconnect_at, stall, last_probe;
    if (setup_active() && now()>=deadline) cancel_setup();
    if (!enabled) {
        // Standalone bench operation still defaults to DHCP after Pico reset.
        if (now()>=next_check) {
            next_check=now()+8;
            if (!strcmp(field(exchange("status"),"mode"),"pending")) exchange("net dhcp");
        }
        return;
    }
    if (xQueueReceive(requests,&msg,0)) {
        if (msg.poll) console_read(&msg,exchange);
        else if (!msg.text[0]) {
            strlcpy(pico,exchange("status"),sizeof pico);
            last_probe=now();
            unsigned uptime=number(pico,"ms");
            if (!uptime || uptime<last_uptime || !strcmp(field(pico,"mode"),"pending")) pending_net=pending_discovery=snapshot_required=true;
            last_uptime=uptime;
            sample(msg.text,sizeof msg.text,exchange);
        } else {
            process(&msg,exchange);
            if (reconnect && !disconnect_at) disconnect_at=now()+2;
        }
        xQueueSend(responses,&msg,0);
    }
    if (now()<next_check) return;
    next_check=now()+1;
    // Detect a Pico-only reset even when the dashboard is unreachable.
    if (now()-last_probe>=8 && !router_forwarding()) {
        last_probe=now();
        strlcpy(pico,exchange("status"),sizeof pico);
        unsigned uptime=number(pico,"ms");
        if (!uptime || uptime<last_uptime || !strcmp(field(pico,"mode"),"pending")) pending_net=pending_discovery=snapshot_required=true;
        last_uptime=uptime;
    }
    if (pending_discovery && !strcmp(exchange(cfg.discovery?"discovery on":"discovery off"),"OK")) {
        pending_discovery=false;
        snapshot_required=true;
    }
    if (pending_net && router_forwarding()) router_stop();
    if (pending_net && !router_forwarding() && !strcmp(exchange(desired_net),"OK"))
        pending_net=false;
    // Forwarding is a persistent device setting. Retry on link recovery or a
    // new DHCP lease even if the management server is unreachable.
    if (cfg.forward && !pending_net && !router_forwarding() && router_connected())
        router_forward(true);
    if (router_busy()) {
        if (reconnect && now()>=disconnect_at) router_disconnect();
        return;
    }
    if (now()<retry_at) return;
    lte_command("lte",modem,sizeof modem);
    bool ready=!strcmp(field(modem,"state"),"monitoring");
    bool failed=!strcmp(field(modem,"state"),"failed");
    if (!ready && !failed && strcmp(field(modem,"state"),"offline")) return;
    char result[128];
    if (!stall) stall=now()+180;
    if (failed || reconnect || now()>=stall || !ready) {
        char line[80];
        snprintf(line,sizeof line,"lte connect %s",cfg.apn);
        lte_command(line,result,sizeof result);
        if (!strncmp(result,"OK",2)) {
            reconnect=false;
            disconnect_at=0;
            retry_at=now()+10;
            stall=0;
        }
    } else if (strchr(field(modem,"ipv4"),'.')) {
        lte_command("lte direct",result,sizeof result);
        if (!strncmp(result,"OK",2)) { retry_at=now()+5; stall=0; }
    }
}
