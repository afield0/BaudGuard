// Runs entirely in SRAM on core 0 after a debug reset. No flash change until
// the host verifies the staged image and writes the program command last.
#include "hardware/flash.h"
#include "hardware/watchdog.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#define STATUS ((volatile uint32_t *)0x2001ff00)
#define STAGED ((const uint8_t *)0x20020000)
#define LIMIT (256u * 1024)

int main(void)
{
    save_and_disable_interrupts();
    // SYSRESETREQ can leave the application watchdog running. SWD staging
    // takes longer than its six-second deadline. The app re-arms it on boot.
    watchdog_disable();
    flash_start_xip();
    STATUS[2] = 0;
    STATUS[3] = 0;
    STATUS[0] = 0x52454144; // READ
    while (STATUS[3] != 0x42475052) tight_loop_contents();
    uint32_t n = STATUS[2];
    if (n && n <= LIMIT && !(n % FLASH_SECTOR_SIZE)) {
        STATUS[0] = 1;
        flash_range_erase(0, n);
        STATUS[0] = 2;
        flash_range_program(0, STAGED, n);
        STATUS[0] = 3;
    } else {
        STATUS[0] = 4;
    }
    for (;;) tight_loop_contents();
}
