#include <assert.h>
#include <stdio.h>
#include "../walter/main/cmux.h"

static unsigned count;
static void frame(unsigned channel, uint8_t type, uint8_t *data, unsigned len)
{
    assert(channel==1 && type==MUX_UIH && len==127);
    for (unsigned i=0;i<len;i++) assert(data[i]==(uint8_t)(0xf9+i));
    ++count;
}
int main(void)
{
    MuxParser p={0};
    uint8_t out[133],data[127];
    assert(mux_encode(out,0,MUX_SABM,NULL,0)==6);
    assert(!memcmp(out,"\xf9\x03\x3f\x01\x1c\xf9",6));
    for (unsigned i=0;i<127;i++) data[i]=0xf9+i;
    assert(!mux_encode(out,1,MUX_UIH,data,128));
    assert(mux_encode(out,1,MUX_UIH,data,127)==133);
    for (int n=0;n<3;n++) {
        for (unsigned i=n?1:0;i<133;i++) mux_input(&p,out[i]^(n==1 && i==131),frame);
    }
    assert(count==2 && p.errors==1);
    puts("CMUX framing, embedded flags, header FCS and recovery passed");
}
