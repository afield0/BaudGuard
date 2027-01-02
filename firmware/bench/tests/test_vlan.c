#include <assert.h>
#include <stdio.h>
#include "../pico/vlan.h"

int main(void)
{
    uint8_t original[1514], wire[1518];
    for (unsigned i=0;i<sizeof original;i++) original[i]=(uint8_t)i;
    original[12]=8;
    original[13]=0;
    assert(vlan_receive(original,1514,0)==0);
    assert(vlan_receive(original,1514,1)<0);
    for (unsigned vid=1;vid<=4094;vid++) {
        memcpy(wire,original,12);
        vlan_tag(wire+12,vid);
        memcpy(wire+16,original+12,1502);
        wire[14]|=0xf0; // Ignore PCP and DEI, compare only VID.
        for (unsigned n=0;n<18;n++) assert(vlan_receive(wire,n,vid)<0);
        assert(vlan_receive(wire,1518,0)<0);
        assert(vlan_receive(wire,1518,vid==1?2:1)<0);
        assert(vlan_receive(wire,1518,vid)==4);
        assert(!memcmp(wire+4,original,1514));
    }
    vlan_tag(wire+12,1);
    vlan_tag(wire+16,2);
    assert(vlan_receive(wire,1518,1)<0);
    wire[12]=0x88; wire[13]=0xa8;
    assert(vlan_receive(wire,1518,0)<0);
    assert(vlan_receive(wire,1518,1)<0);
    puts("PASS single VLAN framing, isolation, truncation and frame round trips");
}
