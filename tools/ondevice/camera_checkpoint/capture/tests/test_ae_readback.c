/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#define access test_access
#include "../src/h6isp_mediacapture.c"
#undef access
extern int strcmp(const char *,const char *);
static bool bias,params,compare=true,hdr,trace;
static unsigned calls,fail,zero;
int test_access(const char *p,int mode) {
    (void)mode;
    if(!strcmp(p,AE_READ_BIAS))return bias?0:-1;
    if(!strcmp(p,AE_READ_PARAMS))return params?0:-1;
    if(!strcmp(p,AE_COMPARE_ARM))return compare?0:-1;
    if(!strcmp(p,NB_ARM))return hdr?0:-1;
    if(!strcmp(p,NH_ARM))return trace?0:-1;
    return -1;
}
static kern_return_t mock(io_connect_t c,uint32_t sel,const uint64_t *in,uint32_t n,uint64_t *out,uint32_t *outn) {
    assert(c==99 && sel==9 && n==4 && in[2]==0 && in[3]==0xffffffffULL);
    assert(!out && !outn);
    uint32_t *p=(uint32_t *)(uintptr_t)in[0];
    assert(p[0]==0 && p[2]==0);
    ++calls;
    if(fail)return -1;
    if(p[1]==0x0203){assert(in[1]==16);p[3]=zero?0:158;}
    else if(p[1]==0x0212){assert(in[1]==36);for(unsigned i=0;i<6;i++)p[i+3]=zero?0:i+1;}
    else assert(0);
    return 0;
}
int main(void) {
    H6Device d={0};H6Stream st={0};H6Session s={0};
    g_log_fd=open("/dev/null",O_WRONLY);
    assert(g_log_fd>=0);
    pthread_mutex_init(&d.isp_lock,NULL);d.conn=99;
    st.dev=&d;st.session=&s;st.running=1;st.trial_full_photo=true;
    st.trial_yuv_photo=true;st.out_w=4032;st.out_h=3024;st.out_pixfmt=PIXFMT_420F;
    st.first_published=true;st.startup_good=4;st.ae_enabled=1;st.rear_target=158;st.frame_count=90;
    p_IOConnectCallScalarMethod=mock;
    ae_readback_tick(&st); assert(calls==0);
    bias=params=true;ae_readback_tick(&st);assert(calls==0);
    params=false;hdr=true;ae_readback_tick(&st);assert(calls==0);hdr=false;
    st.draining=true;ae_readback_tick(&st);assert(calls==0);st.draining=false;
    st.still_pending=1;ae_readback_tick(&st);assert(calls==0);st.still_pending=0;
    pthread_mutex_lock(&d.isp_lock);ae_readback_tick(&st);assert(calls==0);pthread_mutex_unlock(&d.isp_lock);
    ae_readback_tick(&st);assert(calls==1 && !s.ae_readback_fault);
    ae_readback_tick(&st);assert(calls==1);
    s.ae_readback_count=0;zero=1;ae_readback_tick(&st);assert(calls==2 && s.ae_readback_fault);
    ae_readback_tick(&st);assert(calls==2);
    zero=0;s.ae_readback_count=0;s.ae_readback_fault=false;bias=false;params=true;
    st.channel=1;ae_readback_tick(&st);assert(calls==2);st.channel=0;
    st.frame_count=30;ae_readback_tick(&st);assert(calls==2);
    for(unsigned i=0;i<7;i++){st.frame_count=90*(i+1);ae_readback_tick(&st);}
    assert(calls==8 && s.ae_readback_count==6);
    s.ae_readback_count=0;fail=1;ae_readback_tick(&st);assert(calls==9 && s.ae_readback_fault);
    ae_readback_tick(&st);assert(calls==9);
    close(g_log_fd);pthread_mutex_destroy(&d.isp_lock);
    return 0;
}
