#include "services.h"
#include "pico/stdlib.h"
#include "pico/rand.h"
#include "hardware/adc.h"
#include "hardware/structs/usb.h"
#include "tusb.h"
#include "host/hcd.h"

#define HUB_ADDR (CFG_TUH_DEVICE_MAX + 1)
static bool host;
static unsigned mounts, removals;
static unsigned handles[CFG_TUH_CDC];
static unsigned next_id;
typedef struct {
    unsigned queued, read, completed, received, blocked, controls, timeouts;
    bool cp210x, pending;
} PortStats;
static PortStats stats[CFG_TUH_CDC];

void tuh_cdc_tx_complete_cb(uint8_t i)
{
    stats[i].completed++;
    stats[i].pending=false;
}

void tuh_cdc_rx_cb(uint8_t i) { stats[i].received++; }

void usb_diagnostics(char *out)
{
    for (unsigned i=0;i<CFG_TUH_CDC;i++) {
        if (!handles[i]) continue;
        PortStats *s=&stats[i];
        size_t n=strlen(out);
        snprintf(out+n,BODY_MAX-n," port:%08x:%u:%u:%u:%u:%u:%u:%u:%u:%u:%u",
                 handles[i],s->queued,s->read,s->completed,s->received,s->blocked,
                 s->controls,s->timeouts,s->pending,(unsigned)tuh_cdc_write_available(i),
                 (unsigned)tuh_cdc_read_available(i));
    }
}

// Handles identify one attachment. Only the USB serial fingerprint persists.
static struct {
    uint8_t descriptor[256];
    uintptr_t generation;
    uint64_t fingerprint;
} identities[CFG_TUH_DEVICE_MAX + 1];

static void serial_done(tuh_xfer_t *xfer)
{
    unsigned addr = xfer->daddr;
    const uint8_t *s = identities[addr].descriptor;
    if (identities[addr].generation != xfer->user_data || xfer->result != XFER_RESULT_SUCCESS ||
        xfer->actual_len < 4 || s[0] != xfer->actual_len || (s[0] & 1) || s[1] != TUSB_DESC_STRING) return;
    // FNV-1a over UTF-16LE. This is a label lookup key, never a credential.
    uint64_t hash = UINT64_C(14695981039346656037);
    bool nonempty = false;
    for (unsigned i = 2; i < s[0]; i++) {
        hash = (hash ^ s[i]) * UINT64_C(1099511628211);
        nonempty |= s[i] > 32;
    }
    if (nonempty) identities[addr].fingerprint = hash;
}

void tuh_mount_cb(uint8_t addr)
{
    if (!addr || addr > CFG_TUH_DEVICE_MAX) return;
    identities[addr].fingerprint = 0;
    tuh_descriptor_get_serial_string(addr, 0x0409, identities[addr].descriptor,
                                     sizeof(identities[addr].descriptor), serial_done,
                                     ++identities[addr].generation);
}

void tuh_umount_cb(uint8_t addr)
{
    if (addr > CFG_TUH_DEVICE_MAX) return;
    identities[addr].generation++;
    identities[addr].fingerprint = 0;
}

void tuh_cdc_mount_cb(uint8_t idx)
{
    if (++next_id == 0) ++next_id;
    handles[idx] = next_id;
    stats[idx]=(PortStats){0};
    tuh_itf_info_t info;
    uint16_t vid,pid;
    if (tuh_cdc_itf_get_info(idx,&info) && tuh_vid_pid_get(info.daddr,&vid,&pid))
        stats[idx].cp210x=vid==0x10c4 && (pid==0xea60 || pid==0xea70);
    mounts++;
}

void tuh_cdc_umount_cb(uint8_t idx)
{
    handles[idx] = 0;
    removals++;
}

void usb_start(void)
{
    // V1.0 schematic: GP24 samples VSYS after D2. It cannot detect USB VBUS.
    adc_init();
    adc_gpio_init(29);
    adc_select_input(3);
    gpio_init(24);
    gpio_set_dir(24, GPIO_IN);
    next_id = get_rand_32();
    const tusb_rhport_init_t init = { .role = TUSB_ROLE_HOST, .speed = TUSB_SPEED_FULL };
    host = tusb_init(0, &init);
}

void usb_poll(void)
{
    if (host) tuh_task_ext(0, false);
}

void usb_status(char *out, size_t size)
{
    unsigned devices = 0, ports = 0;
    for (unsigned i = 1; i <= CFG_TUH_DEVICE_MAX; i++) devices += host && tuh_mounted(i);
    for (unsigned i = 0; i < CFG_TUH_CDC; i++) ports += handles[i] != 0;
    uint32_t samples = 0;
    for (unsigned i = 0; i < 16; ++i) samples += adc_read();
    unsigned mv = (samples * 9900u) / (16 * 4096); // nominal ADC reference and 3:1 divider
    uint32_t required = USB_MAIN_CTRL_HOST_NDEVICE_BITS | USB_MAIN_CTRL_CONTROLLER_EN_BITS;
    bool active = host && (usb_hw->main_ctrl & required) == required;
    snprintf(out, size, "host=%d gp24=%d vsys_mv=%u attach=%d hub=%d devices=%u serial=%u mounts=%u removals=%u tinyusb=%d.%d.%d",
             active, gpio_get(24), mv, host && hcd_port_connect_status(0), host && tuh_mounted(HUB_ADDR),
             devices, ports, mounts, removals, TUSB_VERSION_MAJOR, TUSB_VERSION_MINOR, TUSB_VERSION_REVISION);
}

static void list(char *out)
{
    strcpy(out, "OK");
    for (uint8_t addr = 1; addr <= HUB_ADDR; addr++) {
        uint16_t vid, pid;
        if (!tuh_mounted(addr) || !tuh_vid_pid_get(addr, &vid, &pid)) continue;
        hcd_devtree_info_t tree;
        hcd_devtree_get_info(addr, &tree);
        size_t n = strlen(out);
        snprintf(out + n, BODY_MAX - n, " %s:%u:%04x:%04x",
                 addr == HUB_ADDR ? "hub" : "dev", tree.hub_port, vid, pid);
        if (addr == HUB_ADDR) continue;
        for (unsigned i = 0; i < CFG_TUH_CDC; i++) {
            tuh_itf_info_t info;
            cdc_line_coding_t coding = {0};
            if (!handles[i] || !tuh_cdc_itf_get_info(i, &info) || info.daddr != addr) continue;
            tuh_cdc_get_local_line_coding(i, &coding);
            n = strlen(out);
            snprintf(out + n, BODY_MAX - n, " serial:%08x:%lu:%lu",
                     handles[i], (unsigned long)coding.bit_rate, (unsigned long)tuh_cdc_read_available(i));
            uint64_t hash = identities[addr].fingerprint;
            if (hash) {
                n = strlen(out);
                snprintf(out + n, BODY_MAX - n, " id:%08x:%08x%08x:%u", handles[i],
                         (unsigned)(hash >> 32), (unsigned)hash, info.desc.bInterfaceNumber);
            }
        }
    }
    if (!strcmp(out, "OK")) strcpy(out, "OK empty");
}

// TinyUSB's synchronous CDC controls can spin forever on a lost transfer.
// Keep the callback state off the stack and ignore late completions.
static uintptr_t control_id;
static xfer_result_t control_result;

static void control_done(tuh_xfer_t *xfer)
{
    if (xfer->user_data == control_id) control_result = xfer->result;
}

static bool set_control(unsigned i, unsigned value, bool baud)
{
    unsigned handle = handles[i];
    control_result = XFER_RESULT_INVALID;
    ++control_id;
    bool submitted = baud ? tuh_cdc_set_baudrate(i, value, control_done, control_id)
                          : tuh_cdc_set_control_line_state(i, value, control_done, control_id);
    if (!submitted) { stats[i].controls++; return false; }
    uint32_t start = time_us_32();
    while (control_result == XFER_RESULT_INVALID && handles[i] == handle &&
           time_us_32() - start < 150000) {
        usb_poll();
        eth_poll();
    }
    if (handles[i]!=handle) return false;
    if (control_result!=XFER_RESULT_SUCCESS) stats[i].controls++;
    return control_result==XFER_RESULT_SUCCESS;
}

// Full-size bulk writes cause TinyUSB to append a zero-length packet.
// Keep each CP210x OUT transfer short, including consecutive writes. Do
// not queue behind a stalled endpoint or replay a partially sent command.
static unsigned serial_write(unsigned i, const uint8_t *data, unsigned len)
{
    unsigned queued=0, handle=handles[i];
    uint32_t start=time_us_32();
    PortStats *s=&stats[i];
    do {
        unsigned chunk=len-queued;
        if (s->cp210x) {
            while (s->pending) {
                if (time_us_32()-start>=120000) {
                    s->timeouts++;
                    return queued;
                }
                usb_poll();
                if (handles[i]!=handle) return queued;
                eth_poll();
            }
            if (chunk>63) chunk=63;
            s->pending=true;
        }
        unsigned count=tuh_cdc_write(i,data+queued,chunk);
        if (!count) { s->pending=false; break; }
        s->queued+=count;
        queued+=count;
        tuh_cdc_write_flush(i);
        if (count!=chunk) break;
    } while (queued<len);
    return queued;
}

void usb_command(const char *cmd, char *out)
{
    if (!host) {
        strcpy(out, "ERR host");
        return;
    }
    if (!strcmp(cmd, "usb")) {
        list(out);
        return;
    }
    char op[8];
    unsigned id;
    int pos = 0;
    if (sscanf(cmd, "%7s %8x%n", op, &id, &pos) != 2 || !id || !pos ||
        (cmd[pos] && cmd[pos] != ' ')) {
        strcpy(out, "ERR command");
        return;
    }
    unsigned i;
    for (i = 0; i < CFG_TUH_CDC && handles[i] != id; ++i) {}
    if (i == CFG_TUH_CDC || !tuh_cdc_mounted(i)) {
        strcpy(out, "ERR detached");
        return;
    }
    uint8_t data[256];
    if (!strcmp(op, "read") && !cmd[pos]) {
        size_t n = tuh_cdc_read(i, data, sizeof(data));
        stats[i].read+=n;
        strcpy(out, "OK ");
        hex_encode(out + 3, data, n);
        return;
    }
    if (cmd[pos] != ' ') {
        strcpy(out, "ERR argument");
        return;
    }
    const char *arg = cmd + pos + 1;
    if (!strcmp(op, "write")) {
        size_t n = strlen(arg);
        if (!n || n % 2 || n > sizeof(data) * 2 || !hex_decode(data, arg, n / 2)) {
            strcpy(out, "ERR hex");
            return;
        }
        if (tuh_cdc_write_available(i) < n / 2) {
            stats[i].blocked++;
            strcpy(out, "ERR busy");
            return;
        }
        uint32_t queued = serial_write(i, data, n / 2);
        snprintf(out, BODY_MAX, "OK %lu", (unsigned long)queued);
        return;
    }
    unsigned value;
    int used = 0;
    if (sscanf(arg, "%6u%n", &value, &used) == 1 && !arg[used]) {
        if (!strcmp(op, "baud") && value >= 1200 && value <= 230400) {
            strcpy(out, set_control(i, value, true) ? "OK" : "ERR baud");
            return;
        }
        if (!strcmp(op, "lines") && value <= 3) {
            strcpy(out, set_control(i, value, false) ? "OK" : "ERR lines");
            return;
        }
    }
    strcpy(out, "ERR command");
}
