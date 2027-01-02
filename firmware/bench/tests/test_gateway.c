#include <assert.h>
#include "gateway.h"
#include "wire.h"

int main(void)
{
    GatewayLan lan={0xc0a8fa01,0xfffffffc};
    uint8_t ip[GW_MTU] = {0x45,0,0,28,0,0,0x40,0,64,1,0,0,
                          192,168,250,2,1,1,1,1,8};
    assert(permitted(ip,28,false,lan));
    assert(!permitted(ip,28,true,lan));
    GatewayLan other={0x0a010203,0xffffff00};
    assert(!permitted(ip,28,false,other));
    memcpy(ip+12,(uint8_t[]){10,1,2,33},4);
    assert(permitted(ip,28,false,other));
    ip[15]=3; assert(!permitted(ip,28,false,other));
    ip[15]=0; assert(!permitted(ip,28,false,other));
    ip[15]=255; assert(!permitted(ip,28,false,other));
    assert(!usable_lan((GatewayLan){0,0}));
    assert(!usable_lan((GatewayLan){0x0a010203,0xff00ff00}));
    memcpy(ip+12,(uint8_t[]){192,168,250,2},4);
    for (unsigned i=0; i<28; i++) assert(!permitted(ip,i,false,lan));
    for (unsigned i=12; i<16; i++) {
        ip[i] ^= 1;
        assert(!permitted(ip,28,false,lan));
        ip[i] ^= 1;
    }
    memcpy(ip+16,(uint8_t[]){8,8,8,8},4);
    assert(permitted(ip,28,false,lan));
    memcpy(ip+16,(uint8_t[]){192,168,250,1},4);
    assert(!permitted(ip,28,false,lan));
    memcpy(ip+16,(uint8_t[]){203,0,113,99},4);
    assert(permitted(ip,28,false,lan));
    ip[6]=0x20;
    assert(!permitted(ip,28,false,lan));
    ip[6]=0;
    ip[7]=1;
    assert(!permitted(ip,28,false,lan));
    ip[7]=0;
    ip[9]=17;
    ip[23]=53;
    ip[25]=8;
    assert(permitted(ip,28,false,lan));
    ip[22]=0xff;
    ip[23]=0xff;
    assert(permitted(ip,28,false,lan));
    ip[25]=9;
    assert(!permitted(ip,28,false,lan));
    ip[9]=6;
    ip[3]=40;
    ip[22]=1;
    ip[23]=187;
    ip[32]=0x50;
    assert(permitted(ip,40,false,lan));
    ip[32]=0x60;
    assert(!permitted(ip,40,false,lan));
    ip[32]=0x50;
    ip[22]=0;
    ip[23]=80;
    assert(permitted(ip,40,false,lan));
    memcpy(ip+12,(uint8_t[]){203,0,113,99,192,168,250,2,0,80},10);
    assert(permitted(ip,40,true,lan));
    assert(!permitted(ip,40,false,lan));
    ip[2]=GW_MTU>>8;
    ip[3]=GW_MTU&255;
    assert(permitted(ip,GW_MTU,true,lan));
    char body[BODY_MAX]="gw tx ", frame[BG_FRAME_MAX];
    hex_encode(body+6,ip,sizeof ip);
    size_t n=pack(frame,'?',123,body);
    assert(n && n<sizeof frame);
    frame[n-1]=0;
    uint32_t seq = 0;
    assert(!strcmp(unpack(frame,'?',&seq),body) && seq==123);
    puts("gateway policy and full-size framing passed");
}
