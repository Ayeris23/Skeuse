/* GPL-2.0-or-later. Rewrites the frame crop only, preserving encoder SPS/VUI. */
#ifndef AVE_TRIAL_SPS_H
#define AVE_TRIAL_SPS_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define SPS_MAX 2048
typedef struct {uint8_t b[SPS_MAX];size_t bit,n;int bad;} BitStream;
static unsigned bitread(BitStream *s,unsigned n) {
    unsigned v=0;
    if(n>32||s->bit+n>s->n){s->bad=1;return 0;}
    while(n--){v=(v<<1)|((s->b[s->bit/8]>>(7-s->bit%8))&1);s->bit++;}
    return v;
}
static unsigned ue(BitStream *s) {
    unsigned z=0;
    while(!s->bad&&!bitread(s,1)){if(++z>30){s->bad=1;return 0;}}
    if(s->bad)return 0;
    return ((1u<<z)-1u)+bitread(s,z);
}
static int se(BitStream *s){unsigned u=ue(s);return (u&1)?(int)((u+1)/2):-(int)(u/2);}
static void bitwrite(BitStream *s,unsigned v,unsigned n) {
    if(n>32||s->bit+n>sizeof(s->b)*8){s->bad=1;return;}
    while(n--){s->b[s->bit/8]|=((v>>n)&1)<<(7-s->bit%8);s->bit++;}
}
static void putue(BitStream *s,unsigned u) {
    unsigned v=u+1,n=0;for(unsigned x=v;x>1;x>>=1)n++;
    bitwrite(s,0,n);bitwrite(s,v,n+1);
}
static int high_profile(unsigned p) {
    switch(p){case 100:case 110:case 122:case 244:case 44:case 83:case 86:case 118:case 128:case 138:case 139:case 134:case 135:case 144:return 1;default:return 0;}
}
static void scaling(BitStream *s,unsigned n) {
    int last=8,next=8;for(unsigned i=0;i<n&&!s->bad;i++){if(next){int d=se(s);next=(last+d+256)%256;if(next<0)next+=256;}last=next?next:last;}
}
/* Return length or zero. Only progressive 8-bit 4:2:0, source SPS must describe
 * exactly the padded input. Geometry errors are rejected, never guessed. */
static size_t crop_sps(const uint8_t *nal,size_t len,uint8_t *out,size_t cap,
                       unsigned cw,unsigned ch,unsigned w,unsigned h) {
    if(!nal||len<5||len>SPS_MAX||cap<5||(nal[0]&31)!=7||w>cw||h>ch||((cw-w)|(ch-h))&1)return 0;
    BitStream r={0},b={0};unsigned zeros=0;
    size_t m=0;
    for(size_t i=1;i<len;i++){
        uint8_t x=nal[i];
        if(zeros==2&&x==3){if(i+1>=len||nal[i+1]>3)return 0;zeros=0;continue;}
        r.b[m++]=x;zeros=x==0?zeros+1:0;
    }
    r.n=m*8;
    /* Strip alignment zeros after rbsp_stop_one_bit. */
    while(r.n&&!(r.b[(r.n-1)/8]&(1u<<(7-(r.n-1)%8))))r.n--;
    unsigned profile=bitread(&r,8);bitread(&r,16);ue(&r);
    if(high_profile(profile)){
        unsigned chroma=ue(&r);if(chroma!=1)return 0;
        if(ue(&r)!=0||ue(&r)!=0)return 0;
        bitread(&r,1);
        if(bitread(&r,1))for(unsigned i=0;i<8;i++)if(bitread(&r,1))scaling(&r,i<6?16:64);
    }
    ue(&r);unsigned poc=ue(&r);
    if(poc==0)ue(&r);else if(poc==1){bitread(&r,1);se(&r);se(&r);unsigned n=ue(&r);if(n>256)return 0;for(unsigned i=0;i<n;i++)se(&r);}else if(poc!=2)return 0;
    ue(&r);bitread(&r,1);
    unsigned mw=ue(&r),mh=ue(&r);
    if(mw>255||mh>255||!bitread(&r,1))return 0;
    bitread(&r,1);
    size_t at=r.bit;
    unsigned l=0,rr=0,t=0,bb=0;
    if(bitread(&r,1)){l=ue(&r);rr=ue(&r);t=ue(&r);bb=ue(&r);}
    if(r.bad||r.bit>=r.n||l||t||rr>7||bb>7||
       (mw+1)*16!=cw||(mh+1)*16!=ch||rr||bb)return 0;
    if(w==cw&&h==ch){if(len>cap)return 0;memcpy(out,nal,len);return len;}
    size_t suffix=r.bit;r.bit=0;
    while(r.bit<at)bitwrite(&b,bitread(&r,1),1);
    bitwrite(&b,1,1);putue(&b,0);putue(&b,(cw-w)/2);putue(&b,0);putue(&b,(ch-h)/2);
    r.bit=suffix;while(r.bit<r.n)bitwrite(&b,bitread(&r,1),1);
    if(b.bad||r.bad)return 0;
    size_t k=0;out[k++]=nal[0];zeros=0;
    for(size_t i=0;i<(b.bit+7)/8;i++){
        uint8_t x=b.b[i];if(zeros==2&&x<=3){if(k>=cap)return 0;out[k++]=3;zeros=0;}
        if(k>=cap)return 0;out[k++]=x;zeros=x==0?zeros+1:0;
    }
    return k;
}
#endif
