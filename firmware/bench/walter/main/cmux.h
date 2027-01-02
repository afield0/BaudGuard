#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// 3GPP TS 27.010 basic mode. Flag bytes in the payload are ordinary data.
#define MUX_FLAG 0xf9
#define MUX_UIH 0xef
#define MUX_SABM 0x3f
#define MUX_UA 0x73
#define MUX_N1 127

typedef struct {
    unsigned used, remaining, errors;
    bool started;
    uint8_t bytes[4 + 2048 + 1];
} MuxParser;

static inline uint8_t mux_fcs(const uint8_t *data, unsigned len)
{
    uint8_t crc = 0xff;
    while (len--) {
        crc ^= *data++;
        for (int i=0; i<8; ++i) crc = (crc>>1) ^ ((crc&1) ? 0xe0 : 0);
    }
    return 0xff - crc;
}

static inline unsigned mux_encode(uint8_t *out, unsigned channel, uint8_t type,
                                  const void *data, unsigned len)
{
    if (len > MUX_N1 || channel > 63) return 0;
    out[0]=MUX_FLAG;
    out[1]=(channel<<2)|3;
    out[2]=type;
    out[3]=(len<<1)|1;
    if (len) memcpy(out+4,data,len);
    out[4+len]=mux_fcs(out+1,3);
    out[5+len]=MUX_FLAG;
    return 6+len;
}

typedef void (*MuxReceive)(unsigned channel, uint8_t type, uint8_t *data, unsigned len);

static inline void mux_input(MuxParser *p, uint8_t b, MuxReceive receive)
{
    if (!p->started || (!p->used && b==MUX_FLAG)) {
        p->started = b==MUX_FLAG;
        return;
    }
    uint8_t *s=p->bytes;
    if (p->remaining==1) {
        unsigned header=(s[2]&1)?3:4;
        if (b==MUX_FLAG && (s[0]&1) && s[p->used-1]==mux_fcs(s,header))
            receive(s[0]>>2,s[1],s+header,p->used-header-1);
        else p->errors++;
        p->started=b==MUX_FLAG;
        p->used=p->remaining=0;
        return;
    }
    s[p->used++]=b;
    if (p->remaining) {
        p->remaining--;
        return;
    }
    if (p->used<3 || (p->used==3 && !(s[2]&1))) return;
    unsigned len=(s[2]>>1) + (p->used==4 ? (unsigned)s[3]<<7 : 0);
    if (len>2048) {
        p->errors++;
        p->used=0;
        p->started=false;
    } else p->remaining=len+2;
}
