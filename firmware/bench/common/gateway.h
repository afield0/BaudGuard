#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define GW_MTU 1500
#define GW_MIN_MTU 576  // Minimum supported by the lwIP DHCP client.
typedef struct {
    uint16_t len;
    uint8_t bytes[GW_MTU];
} Packet;

// Host-order snapshot of the current Ethernet lease or static address.
typedef struct { uint32_t ip, mask; } GatewayLan;
static inline bool usable_lan(GatewayLan lan)
{
    uint32_t host=~lan.mask;
    return lan.mask && host>=3 && !(host & (host+1)) &&
        (lan.ip>>24) && (lan.ip>>24)!=127 && (lan.ip>>24)<224 &&
        (lan.ip & host) && (lan.ip & host)!=host;
}

static inline uint32_t packet_ip(const uint8_t *p)
{
    return ((uint32_t)p[0]<<24) | ((uint32_t)p[1]<<16) | ((uint32_t)p[2]<<8) | p[3];
}

// Only unicast hosts on the attached subnet may initiate transit. Never
// translate traffic to the device itself or between hosts on the LAN.
static inline bool permitted(const uint8_t *ip, size_t n, bool reply, GatewayLan lan)
{
    if (n < 28 || n > GW_MTU || ip[0] != 0x45 || n != (size_t)(ip[2]*256 + ip[3]) ||
        (ip[6] & 0xbf) || ip[7] || !ip[8] || !usable_lan(lan)) return false;
    uint32_t peer=packet_ip(ip+(reply?16:12));
    if (peer==lan.ip || ((peer^lan.ip)&lan.mask) || !usable_lan((GatewayLan){peer,lan.mask}))
        return false;
    const uint8_t *remote = ip + (reply ? 12 : 16);
    if (!remote[0] || remote[0] == 127 || remote[0] >= 224 ||
        !((packet_ip(remote)^lan.ip)&lan.mask)) return false;

    switch (ip[9]) {
    case 1:  return ip[20] == (reply ? 0 : 8) && !ip[21];
    case 17: return ip[24]*256u+ip[25] == n-20;
    case 6:  return n >= 40 && ip[32] >= 0x50 && 20u+(ip[32]>>4)*4u <= n;
    default: return false;
    }
}
