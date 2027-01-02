#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Return bytes to remove at the front, or -1 to discard. Keep the IP
// payload in place and move just the two MAC addresses over the tag.
static inline int vlan_receive(uint8_t *frame, size_t len, unsigned vid)
{
    if (len < 14) return -1;
    unsigned type = frame[12]*256u + frame[13];
    if (!vid) return type == 0x8100 || type == 0x88a8 ? -1 : 0;
    if (type != 0x8100 || len < 18 ||
        ((frame[14] & 15)*256u + frame[15]) != vid) return -1;
    unsigned inner = frame[16]*256u + frame[17];
    if (inner == 0x8100 || inner == 0x88a8) return -1;
    memmove(frame+4,frame,12);
    return 4;
}

static inline void vlan_tag(uint8_t *tag, unsigned vid)
{
    tag[0]=0x81;
    tag[1]=0;
    tag[2]=vid >> 8;
    tag[3]=vid;
}
