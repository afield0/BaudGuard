// Passive, bounded LLDP and CDP decoding. No heap, network stack or transmit path.
#include "discovery.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    char chassis[49],name[49],port[49],description[65],platform[65],address[16],mac[18];
    unsigned vlan,ttl,changes;
    uint32_t seen;
} Neighbor;
static Neighbor neighbors[2]; // latest advertisement per protocol on this physical port
static uint32_t version;
static unsigned be(const uint8_t *p) { return (unsigned)p[0]*256+p[1]; }

bool discovery_destination(const uint8_t *m)
{
    return (!memcmp(m,"\x01\x80\xc2\x00\x00",5) && (m[5]==14 || m[5]==3 || !m[5])) ||
           !memcmp(m,"\x01\x00\x0c\xcc\xcc\xcc",6);
}

// Keep output safe both for JSON strings and for the framed UART protocol.
static void label(char *dst,size_t cap,const uint8_t *p,size_t n)
{
    size_t i=0;
    for (;i<n && i+1<cap;i++) {
        unsigned c=p[i];
        dst[i]=(c<32 || c>126 || c=='"' || c=='\\' || c=='*')?'?':(char)c;
    }
    dst[i]=0;
}
#define LABEL(field,p,n) label(field,sizeof(field),p,n)
static void mac(char *dst,const uint8_t *p)
{
    snprintf(dst,18,"%02x:%02x:%02x:%02x:%02x:%02x",p[0],p[1],p[2],p[3],p[4],p[5]);
}
static void ipv4(Neighbor *r,const uint8_t *p)
{
    snprintf(r->address,sizeof r->address,"%u.%u.%u.%u",p[0],p[1],p[2],p[3]);
}
static bool lldp(Neighbor *r,const uint8_t *p,size_t n)
{
    unsigned required=1;
    while (n>=2) {
        unsigned h=be(p),t=h>>9,k=h&511;
        n-=2; p+=2;
        if (k>n) return false;
        if (!t) return !k && required==4;
        if (required<4 || t<=3) {
            if (t!=required || t>3 || k<2) return false;
            required++;
        }
        if (t==1 || t==2) {
            if (!p[0] || p[0]>7) return false;
            char *dst=t==1?r->chassis:r->port;
            if (p[0]==(t==1?4:3)) {
                if (k!=7) return false;
                mac(dst,p+1);
            } else label(dst,49,p+1,k-1);
        } else if (t==3) {
            if (k!=2) return false;
            r->ttl=be(p);
        } else if (t==4) LABEL(r->description,p,k);
        else if (t==5) LABEL(r->name,p,k);
        else if (t==6) LABEL(r->platform,p,k);
        else if (t==8 && k>=12 && p[0]==5 && p[1]==1 && k==12u+p[11]) ipv4(r,p+2);
        else if (t==127 && k==6 && !memcmp(p,"\x00\x80\xc2\x01",4)) r->vlan=be(p+4);
        n-=k; p+=k;
    }
    return false;
}

static bool addresses(Neighbor *r,const uint8_t *p,size_t n)
{
    if (n<4 || be(p)) return false;
    unsigned count=be(p+2);
    n-=4; p+=4;
    while (count--) {
        if (n<4 || p[1]>n-4) return false;
        unsigned h=4+p[1],k=be(p+h-2);
        if (k>n-h) return false;
        if (p[0]==1 && p[1]==1 && p[2]==0xcc && k==4) ipv4(r,p+h);
        p+=h+k; n-=h+k;
    }
    return !n;
}
static bool checksum(unsigned sum)
{
    while (sum>>16) sum=(sum&65535)+(sum>>16);
    return sum==65535;
}
static bool cdp(Neighbor *r,const uint8_t *p,size_t n)
{
    if (n<12 || memcmp(p,"\xaa\xaa\x03\x00\x00\x0c\x20\x00",8)) return false;
    p+=8; n-=8;
    if (p[0]!=1 && p[0]!=2) return false;
    unsigned sum=0;
    for (size_t i=1;i<n;i+=2) sum+=be(p+i-1);
    // Accept the Cisco signed final octet as well as standard zero padding.
    unsigned last=(n&1)?p[n-1]:0;
    if (!checksum(sum+(last<<8)) && !checksum(sum+(last<128?last:0xff00+last))) return false;
    r->ttl=p[1]; p+=4; n-=4;
    while (n) {
        if (n<4) return false;
        unsigned t=be(p),k=be(p+2);
        if (k<4 || k>n) return false;
        p+=4; n-=k; k-=4;
        if (t==1) LABEL(r->chassis,p,k);
        else if (t==3) LABEL(r->port,p,k);
        else if (t==6) LABEL(r->platform,p,k);
        else if (t==10 && k==2) r->vlan=be(p);
        else if (t==20) LABEL(r->name,p,k);
        else if ((t==22 || (t==2 && !*r->address)) && !addresses(r,p,k)) return false;
        p+=k;
    }
    return *r->chassis && *r->port;
}

void discovery_clear(void)
{
    memset(neighbors,0,sizeof neighbors);
    version++;
}
uint32_t discovery_version(uint32_t now)
{
    for (unsigned i=0;i<2;i++) {
        Neighbor *r=&neighbors[i];
        if (r->ttl && now-r->seen>=r->ttl*1000u) {
            memset(r,0,sizeof *r);
            version++;
        }
    }
    return version;
}
void discovery_frame(const uint8_t *f,size_t n,uint32_t now)
{
    if (n<14 || !discovery_destination(f) || (f[6]&1)) return;
    unsigned type=be(f+12);
    const uint8_t *p=f+14;
    n-=14;
    for (int i=0;i<2 && (type==0x8100 || type==0x88a8);i++) {
        if (n<4) return;
        type=be(p+2); p+=4; n-=4;
    }
    Neighbor next={0};
    bool cisco=f[1]==0;
    if (cisco) {
        if (type>1500 || type>n || !cdp(&next,p,type)) return;
    } else if (type!=0x88cc || !lldp(&next,p,n)) return;
    mac(next.mac,f+6);
    if (next.vlan>4094) next.vlan=0;
    discovery_version(now);
    Neighbor *old=&neighbors[cisco];
    bool changed=strcmp(next.chassis,old->chassis) || strcmp(next.port,old->port);
    if (!next.ttl) {
        if (changed || strcmp(old->mac,next.mac)) return;
        memset(old,0,sizeof *old);
    } else {
        next.changes=old->changes+(changed && old->ttl);
        next.seen=now;
        *old=next;
    }
    version++;
}
void discovery_report(char *out,size_t size,uint32_t now)
{
    discovery_version(now);
    size_t used=0;
    for (unsigned i=0;i<2;i++) {
        Neighbor *r=&neighbors[i];
        if (!r->ttl) continue;
        int n=snprintf(out+used,size-used,
            "%s{\"protocol\":\"%s\",\"mac\":\"%s\",\"chassis\":\"%s\",\"name\":\"%s\","
            "\"port\":\"%s\",\"description\":\"%s\",\"platform\":\"%s\",\"address\":\"%s\","
            "\"vlan\":%u,\"ttl\":%u,\"age\":%u,\"changes\":%u}",
            used?",":"[",i?"CDP":"LLDP",r->mac,r->chassis,r->name,r->port,
            r->description,r->platform,r->address,r->vlan,r->ttl,
            (unsigned)((now-r->seen)/1000),r->changes);
        if (n<0 || (size_t)n+2>size-used) { strcpy(out,"[]"); return; }
        used+=n;
    }
    strcpy(out+used,used?"]":"[]");
}
