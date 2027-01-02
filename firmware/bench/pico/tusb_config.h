#pragma once
#define CFG_TUH_ENABLED 1
#define CFG_TUH_MAX_SPEED OPT_MODE_FULL_SPEED
#define CFG_TUH_HUB 1
#define CFG_TUH_DEVICE_MAX 4
#define CFG_TUH_ENUMERATION_BUFSIZE 1024
#define CFG_TUH_CDC 4
#define CFG_TUH_CDC_FTDI 1
#define CFG_TUH_CDC_CP210X 1
#define CFG_TUH_CDC_CH34X 1
#define CFG_TUH_CDC_RX_BUFSIZE 4096
// SDK TinyUSB cdch_interface_t allocates both FIFOs using the TX size.
// Match the RX capacity passed to tu_edpt_stream_init to prevent overwrite.
#define CFG_TUH_CDC_TX_BUFSIZE CFG_TUH_CDC_RX_BUFSIZE
#define CFG_TUH_CDC_LINE_CONTROL_ON_ENUM 0
#define CFG_TUH_CDC_LINE_CODING_ON_ENUM {115200, CDC_LINE_CODING_STOP_BITS_1, CDC_LINE_CODING_PARITY_NONE, 8}
#define CFG_TUH_MSC 0
#define CFG_TUH_HID 0
#define CFG_TUH_VENDOR 0
