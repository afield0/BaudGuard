#pragma once
#include <stdbool.h>
#include <stdint.h>

// Bench only. One owner, 32-bit transfers within a single 1 KiB MEM-AP page.
bool swd_connect(void);
void swd_release(void);
int swd_error(void);
bool swd_mem(uint32_t addr, uint32_t *words, unsigned count, bool write);
