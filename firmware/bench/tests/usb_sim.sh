#!/bin/sh
# Build the exact TinyUSB host, hub and serial drivers with a simulated bus.
set -eu
cd "$(dirname "$0")/.."
src=${PICO_TINYUSB_PATH:-third_party/tinyusb}/src
if [ ! -f "$src/tusb_option.h" ]; then
    echo "Run git submodule update --init firmware/bench/third_party/tinyusb from the repository root" >&2
    exit 1
fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/pico" "$tmp/hardware/structs"
touch "$tmp/pico/stdlib.h" "$tmp/pico/rand.h" "$tmp/hardware/adc.h" "$tmp/hardware/structs/usb.h"
cc -O1 -g -std=gnu11 -DCFG_TUSB_MCU=OPT_MCU_NONE -DTUP_DCD_ENDPOINT_MAX=16 \
   -I"$tmp" -Icommon -Ipico -I"$src" tests/usb_sim.c "$src/tusb.c" \
   "$src/common/tusb_fifo.c" "$src/host/usbh.c" "$src/host/hub.c" \
   "$src/class/cdc/cdc_host.c" -o "$tmp/sim"
timeout 10 "$tmp/sim"
