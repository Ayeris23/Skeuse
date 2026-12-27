#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <stdio.h>
#include "../src/video_sensor_catalog.h"
int main(void) {
    uint8_t raw[VCATA_BYTES]={0};
    raw[0]=0xc0;raw[1]=0x0f;raw[2]=0xd0;raw[3]=0x0b;raw[12]=0;raw[13]=0x1e;
    assert(vcata_u16(raw,sizeof(raw),0)==4032);
    assert(vcata_u16(raw,sizeof(raw),2)==3024);
    assert(vcata_u16(raw,sizeof(raw),12)==7680);
    assert(vcata_u16(raw,13,12)==0);
    assert(vcata_u16(raw,0,0)==0);
    assert(vcata_u16(raw,1,2)==0);
    assert(vcata_u16(NULL,100,0)==0);
    assert(vcata_u16(raw,sizeof(raw),(size_t)-1)==0);
    assert(VCATA_COUNT==8);
    puts("Catalog bounded 16-bit read tests PASS");
}
