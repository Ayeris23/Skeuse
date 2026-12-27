#define hdr_fuse_nv12 hdr_fuse_reference
#include "../src/hdr_fusion.h"
#include <stdlib.h>
#include <string.h>

static unsigned absi(int x) { return (unsigned)(x<0?-x:x); }
static unsigned clamp256(int x) { return x<0?0u:x>256?256u:(unsigned)x; }
static unsigned smooth(unsigned t) {
    /* smoothstep with Q8 inputs/output; all intermediates <= 2^24 */
    return (t*t*(768u-2u*t)+32768u)>>16;
}
static unsigned ramp(unsigned v,unsigned a,unsigned b) {
    if(v<=a) return 0;
    if(v>=b) return 256;
    return smooth(((v-a)*256u)/(b-a));
}

/* Gradient correlation, insensitive to moderate global exposure changes.
 * Compare just a bounded neighborhood. This guard rejects, not registers. */
static unsigned alignment(const HdrInput *a,const HdrInput *b,
        unsigned w,unsigned h,int *bestx,int *besty,int *informative) {
    unsigned zero=0,best=0,step=w>2000?12:8;
    *bestx=*besty=0;
    *informative=0;
    for(int dy=-3;dy<=3;dy++) for(int dx=-3;dx<=3;dx++) {
        double aa=0,bb=0,ab=0;
        for(unsigned r=8;r+8<h;r+=step) {
            const uint8_t *ar=a->y+r*a->y_stride;
            const uint8_t *br=b->y+((int)r+dy)*b->y_stride;
            for(unsigned x=8;x+8<w;x+=step) {
                int bx=(int)x+dx;
                int ax=(int)ar[x+1]-(int)ar[x-1];
                int ay=(int)ar[x+a->y_stride]-(int)(ar-a->y_stride)[x];
                int cx=(int)br[bx+1]-(int)br[bx-1];
                int cy=(int)br[bx+b->y_stride]-(int)(br-b->y_stride)[bx];
                aa+=(double)ax*ax+(double)ay*ay;
                bb+=(double)cx*cx+(double)cy*cy;
                ab+=(double)ax*cx+(double)ay*cy;
            }
        }
        unsigned score=aa>0&&bb>0&&ab>0?(unsigned)(1000.0*ab*ab/(aa*bb)):0;
        if(score>1000)score=1000;
        if(dx==0&&dy==0) {
            zero=score;
            *informative=aa>=10000&&bb>=10000;
        }
        if(score>best||(score==best&&absi(dx)+absi(dy)<absi(*bestx)+absi(*besty))) {
            best=score;*bestx=dx;*besty=dy;
        }
    }
    return zero;
}
static int aligned(const HdrInput *a,const HdrInput *b,unsigned w,unsigned h,
                   unsigned *zero,int *dx,int *dy) {
    int informative;
    *zero=alignment(a,b,w,h,dx,dy,&informative);
    return informative && *zero>=480 && !*dx && !*dy;
}

/* Fit robust, coarse response curves for the motion consistency gate.
 * The curves are NOT used to expand radiance or brighten the middle image. */
#define NBINS 32u
static int response(const HdrInput f[3],unsigned w,unsigned h,
                    uint8_t lowmap[256],uint8_t highmap[256]) {
    uint32_t (*hist)[NBINS][256]=calloc(2,sizeof(*hist));
    if(!hist)return -1;
    unsigned counts[NBINS]={0};
    for(unsigned r=4;r<h;r+=8) for(unsigned x=4;x<w;x+=8) {
        unsigned mid=f[1].y[r*f[1].y_stride+x],bin=mid>>3;
        counts[bin]++;
        hist[0][bin][f[0].y[r*f[0].y_stride+x]]++;
        hist[1][bin][f[2].y[r*f[2].y_stride+x]]++;
    }
    for(unsigned i=0;i<2;i++) {
        uint8_t med[NBINS]={0},*map=i?highmap:lowmap;
        for(unsigned b=0;b<NBINS;b++) {
            if(counts[b]<4) continue;
            uint32_t sum=0,half=(counts[b]+1)/2;
            for(unsigned v=0;v<256;v++) {
                sum+=hist[i][b][v];
                if(sum>=half) { med[b]=(uint8_t)v;break; }
            }
        }
        for(unsigned b=0;b<NBINS;b++) if(counts[b]<4) {
            unsigned nearest=NBINS,d=NBINS+1;
            for(unsigned j=0;j<NBINS;j++) if(counts[j]>=4 && absi((int)b-(int)j)<d) {
                d=absi((int)b-(int)j);nearest=j;
            }
            med[b]=nearest<NBINS?med[nearest]:(uint8_t)(b*8+4);
        }
        /* Enforce monotonic response as a conservative prediction. */
        for(unsigned b=1;b<NBINS;b++) if(med[b]<med[b-1])med[b]=med[b-1];
        for(unsigned v=0;v<256;v++) {
            if(v<=4) map[v]=med[0];
            else if(v>=252)map[v]=med[NBINS-1];
            else {
                unsigned k=(v-4)>>3,t=(v-4)&7;
                map[v]=(uint8_t)((med[k]*(8-t)+med[k+1]*t+4)>>3);
            }
        }
    }
    free(hist);
    return 0;
}
static void middle_copy(const HdrInput *m,HdrOutput o,unsigned w,unsigned h) {
    for(unsigned r=0;r<h;r++)memcpy(o.y+r*o.y_stride,m->y+r*m->y_stride,w);
    for(unsigned r=0;r<h/2;r++)memcpy(o.uv+r*o.uv_stride,m->uv+r*m->uv_stride,w);
}
static unsigned gate(unsigned ref,unsigned value,unsigned predicted,int high) {
    /* Asymmetric order and exposure-normalized disagreement. Looser at
     * clipped endpoints where valid additional detail can reappear. */
    if((high && value+12<ref)||(!high && value>ref+12))return 0;
    unsigned residual=absi((int)value-(int)predicted);
    unsigned a=(ref<=12||ref>=243)?24:14;
    unsigned b=(ref<=12||ref>=243)?54:34;
    if(residual<=a)return 256;
    if(residual>=b)return 0;
    return clamp256((int)((b-residual)*256u/(b-a)));
}
static uint8_t blend(unsigned l,unsigned m,unsigned h,unsigned wl,unsigned wh) {
    return (uint8_t)((l*wl+m*(256u-wl-wh)+h*wh+128u)>>8);
}
int hdr_fuse_nv12(const HdrInput f[3],HdrOutput o,unsigned w,unsigned h,HdrStats *s) {
    HdrStats st={0};
    if(!f || !o.y || !o.uv || !w || !h || w>8192||h>8192||
        w%2||h%2||o.y_stride<w||o.uv_stride<w)return -1;
    for(unsigned i=0;i<3;i++)if(!f[i].y||!f[i].uv||f[i].y_stride<w||f[i].uv_stride<w||
        o.y==f[i].y||o.uv==f[i].uv)return -1;
    int lo_ok=aligned(&f[1],&f[0],w,h,&st.low_alignment,&st.low_dx,&st.low_dy);
    int hi_ok=aligned(&f[1],&f[2],w,h,&st.high_alignment,&st.high_dx,&st.high_dy);
    if(!lo_ok||!hi_ok) {
        middle_copy(&f[1],o,w,h);st.middle_only=w*h;if(s)*s=st;return 1;
    }
    uint8_t maps[2][256];
    if(response(f,w,h,maps[0],maps[1]))return -1;
    unsigned low_weight[256],high_weight[256];
    for(unsigned m=0;m<256;m++) {
        low_weight[m]=(ramp(m,142,232)*240u+128u)>>8;
        high_weight[m]=((256u-ramp(m,36,112))*240u+128u)>>8;
    }
    for(unsigned r=0;r<h;r+=2) {
        const uint8_t *y[3],*uv[3];
        for(unsigned i=0;i<3;i++) {
            y[i]=f[i].y+r*f[i].y_stride;
            uv[i]=f[i].uv+(r/2)*f[i].uv_stride;
        }
        uint8_t *dy=o.y+r*o.y_stride,*duv=o.uv+(r/2)*o.uv_stride;
        for(unsigned x=0;x<w;x+=2) {
            unsigned sl=0,sh=0;
            for(unsigned j=0;j<2;j++)for(unsigned k=0;k<2;k++) {
                unsigned xx=x+k;
                unsigned l=y[0][j*f[0].y_stride+xx],m=y[1][j*f[1].y_stride+xx],h1=y[2][j*f[2].y_stride+xx];
                unsigned wl=low_weight[m],wh=high_weight[m];
                unsigned gl=wl?gate(m,l,maps[0][m],0):256;
                unsigned gh=wh?gate(m,h1,maps[1][m],1):256;
                if((wl && !gl)||(wh && !gh))st.motion_rejected++;
                wl=(wl*gl+128u)>>8;wh=(wh*gh+128u)>>8;
                sl+=wl;sh+=wh;
                st.low_majority+=wl>128;st.high_majority+=wh>128;st.middle_only+=wl+wh==0;
                dy[j*o.y_stride+xx]=blend(l,m,h1,wl,wh);
            }
            unsigned wl=sl>>2,wh=sh>>2;
            duv[x]=blend(uv[0][x],uv[1][x],uv[2][x],wl,wh);
            duv[x+1]=blend(uv[0][x+1],uv[1][x+1],uv[2][x+1],wl,wh);
        }
    }
    if(s)*s=st;
    return 0;
}
