/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#define access test_access
#include "../src/h6isp_mediacapture.c"
#undef access
extern int strcmp(const char*,const char*);
static bool arm, bias, hdr, compare=true;
static unsigned calls;
static int failure;
int test_access(const char *p,int mode) {
    (void)mode;
    if(!strcmp(p,META_POOL_ARM))return arm?0:-1;
    if(!strcmp(p,AE_READ_BIAS))return bias?0:-1;
    if(!strcmp(p,NB_ARM))return hdr?0:-1;
    if(!strcmp(p,AE_COMPARE_ARM))return compare?0:-1;
    return -1;
}
static kern_return_t mock(io_connect_t c,uint32_t sel,const uint64_t *in,uint32_t n,uint64_t *out,uint32_t *outn) {
    assert(c==99 && sel==9 && n==4 && in[1]==256 && in[2]==0 && in[3]==0xffffffffULL);
    assert(!out && !outn);
    MetaPoolQuery *q=(MetaPoolQuery *)(uintptr_t)in[0];
    assert(q->reserved==0 && q->opcode==0x116 && q->channel==0 && q->count==15);
    assert(q->records[14].bytes==0);
    ++calls;
    if(failure){q->count=0xffffffff;return failure==1?-1:0;}
    q->count=2;
    q->records[0]=(MetaPoolRecord){1,1,64,64,0,0,16};
    q->records[1]=(MetaPoolRecord){8,8,64,1,4352,0,16};
    return 0;
}
int main(void){
    H6Device d={0};H6Stream st={0};H6Session s={0};
    g_log_fd=open("/dev/null",O_WRONLY);assert(g_log_fd>=0);
    pthread_mutex_init(&d.isp_lock,NULL);d.conn=99;
    st.dev=&d;st.session=&s;st.running=1;st.trial_full_photo=true;
    st.trial_yuv_photo=true;st.out_w=4032;st.out_h=3024;st.out_pixfmt=PIXFMT_420F;
    st.first_published=true;st.startup_good=4;st.ae_enabled=1;st.pool_id=1;
    p_IOConnectCallScalarMethod=mock;
    metadata_pool_tick(&st);assert(calls==0);
    arm=true;bias=true;metadata_pool_tick(&st);assert(calls==0);bias=false;
    hdr=true;metadata_pool_tick(&st);assert(calls==0);hdr=false;
    st.draining=true;metadata_pool_tick(&st);assert(calls==0);st.draining=false;
    st.channel=1;metadata_pool_tick(&st);assert(calls==0);st.channel=0;
    st.still_pending=1;metadata_pool_tick(&st);assert(calls==0);st.still_pending=0;
    pthread_mutex_lock(&d.isp_lock);metadata_pool_tick(&st);assert(calls==0);pthread_mutex_unlock(&d.isp_lock);
    metadata_pool_tick(&st);assert(calls==1 && s.metadata_pool_attempted);
    metadata_pool_tick(&st);assert(calls==1);
    for(failure=1;failure<=2;failure++){
        s.metadata_pool_attempted=false;metadata_pool_tick(&st);assert(calls==1+(unsigned)failure);
        metadata_pool_tick(&st);assert(calls==1+(unsigned)failure);
    }
    close(g_log_fd);pthread_mutex_destroy(&d.isp_lock);
    return 0;
}
