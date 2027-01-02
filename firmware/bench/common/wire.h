#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define LINK_BAUD 2500000
#define BG_FRAME_MAX 3072
#define BODY_MAX (BG_FRAME_MAX - 16)

static inline void hex_encode(char *dest, const uint8_t *src, size_t n)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        *dest++ = digits[src[i] >> 4];
        *dest++ = digits[src[i] & 15];
    }
    *dest = 0;
}

static inline bool hex_decode(uint8_t *dest, const char *src, size_t n)
{
    for (size_t i = 0; i < n * 2; ++i) {
        unsigned c = (unsigned char)src[i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else return false;
        if (i & 1) dest[i / 2] |= digit;
        else dest[i / 2] = digit << 4;
    }
    return true;
}

static inline uint16_t checksum(const char *s)
{
    uint16_t crc = 0xffff;
    while (*s) {
        crc ^= (uint16_t)(uint8_t)*s++ << 8;
        for (int i = 0; i < 8; i++) crc = (crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0);
    }
    return crc;
}

// Direction, 32-bit sequence in hex, space, payload, '*', CRC16, LF.
static inline size_t pack(char out[BG_FRAME_MAX], char dir, uint32_t seq, const char *body)
{
    if (strlen(body) >= BODY_MAX || strpbrk(body, "*\r\n")) return 0;
    int n = snprintf(out, BG_FRAME_MAX, "%c%08lx %s", dir, (unsigned long)seq, body);
    if (n < 0 || n + 7 > BG_FRAME_MAX) return 0;
    uint16_t crc = checksum(out);
    snprintf(out + n, 7, "*%04x\n", crc);
    return n + 6;
}

static inline char *unpack(char *line, char dir, uint32_t *seq)
{
    size_t n = strlen(line);
    uint8_t b[4], check[2];
    if (n < 16 || n >= BG_FRAME_MAX || line[0] != dir || line[9] != ' ' ||
        line[n - 5] != '*' || !hex_decode(b, line + 1, 4) ||
        !hex_decode(check, line + n - 4, 2)) return NULL;
    line[n - 5] = 0;
    if (checksum(line) != (check[0] << 8 | check[1])) return NULL;
    *seq = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | b[2] << 8 | b[3];
    return line + 10;
}
