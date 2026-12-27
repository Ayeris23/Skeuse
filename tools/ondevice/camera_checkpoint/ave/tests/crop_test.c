#include <stdio.h>
#include <stdlib.h>
#include "../src/sps_crop.h"
int main(void){
    uint8_t in[SPS_MAX],out[SPS_MAX];
    size_t n=fread(in,1,sizeof(in),stdin);
    n=crop_sps(in,n,out,sizeof(out),1920,1088,1920,1080);
    if(!n)return 1;
    return fwrite(out,1,n,stdout)==n?0:1;
}
