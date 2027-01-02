#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool discovery_destination(const uint8_t *mac);
void discovery_frame(const uint8_t *frame,size_t length,uint32_t now);
void discovery_clear(void);
uint32_t discovery_version(uint32_t now);
void discovery_report(char *out,size_t size,uint32_t now);
