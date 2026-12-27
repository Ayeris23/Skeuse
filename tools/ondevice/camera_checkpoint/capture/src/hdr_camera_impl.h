/* Included in h6isp_mediacapture.c after trial_now_ns and surface helpers.
 * All routines are called with the stream lock held. No sleeps on callbacks.
 * The experiment controls only the established rear native 420f Photo stream. */
static void hc_status(unsigned token,const char *state) {
    char buf[100];
    int n=snprintf(buf,sizeof(buf),"%08x %s\n",token,state);
    if(n<=0 || n>=(int)sizeof(buf))return;
    int fd=open(HDR_STATUS,O_WRONLY|O_CREAT|0x0400/* O_TRUNC */,0644);
    if(fd>=0) { (void)write(fd,buf,(size_t)n);close(fd); }
}
static int hc_read_request(unsigned *token,unsigned *mode) {
    char buf[16];
    int fd=open(HDR_REQ,O_RDONLY);
    if(fd<0)return 0;
    long n=read(fd,buf,sizeof(buf));
    close(fd);
    if(n!=11||buf[1]!=' '||buf[10]!='\n'||(buf[0]!='M'&&buf[0]!='N'&&buf[0]!='W'))return 0;
    unsigned val=0;
    for(unsigned i=2;i<10;i++) {
        unsigned c=(unsigned char)buf[i], digit;
        if(c>='0'&&c<='9')digit=c-'0';
        else if(c>='a'&&c<='f')digit=c-'a'+10;
        else return 0;
        val=(val<<4)|digit;
    }
    if(!val)return 0;
    *mode=(unsigned char)buf[0];*token=val;
    return 1;
}
static void hc_release(HdrCamera *hc) {
    free(hc->low);free(hc->middle);free(hc->fused);
    hc->low=hc->middle=hc->fused=NULL;
    hc->mode=hc->holding=hc->published=0;
}
static unsigned hc_ms(uint64_t t,uint64_t s) {
    return t>=s?(unsigned)((t-s)/1000000ULL):0;
}
static int hc_send(H6Stream *st,unsigned target,const char *name) {
    if(!target)return -1;
    uint32_t cmd[5]={0,0x0204,0,target,0};
    pthread_mutex_lock(&st->dev->isp_lock);
    int err=isp_send_cmd(st->dev->conn,cmd,sizeof(cmd),name);
    pthread_mutex_unlock(&st->dev->isp_lock);
    if(!err)st->rear_target=target;
    return err;
}
static int hc_restore(H6Stream *st) {
    HdrCamera *hc=&st->hdr_camera;
    if(!hc->saved)return 0;
    unsigned target=hc->saved;
    int err=hc_send(st,target,"HDRCameraRestore");
    hc->saved=0;
    h6log("[hdrcamera-v1] restore token=%08x target=%u err=%d\n",hc->token,target,err);
    /* A failed restore requires a fresh stream, not blind additional commands. */
    if(err)st->rear_target=0;
    return err;
}
static void hc_finish(H6Stream *st,const char *state,int restore) {
    HdrCamera *hc=&st->hdr_camera;
    if(!hc->mode)return;
    if(restore&&hc_restore(st))state="restore-failed";
    h6log("[hdrcamera-v1] end token=%08x state=%s elapsed_ms=%u\n",
       hc->token,state,hc_ms(trial_now_ns(),hc->started_ns));
    hc_status(hc->token,state);
    hc_release(hc);
}
static int hc_photo_eligible(H6Stream *st) {
    return st->channel==0&&st->out_w==HDR_W&&st->out_h==HDR_H&&
        st->out_pixfmt==PIXFMT_420F&&st->trial_full_photo&&st->trial_yuv_photo;
}
static unsigned hc_step_target(HdrCamera *hc) {
    static const unsigned measure[]={112,64,32,112,158,192,256,112};
    static const unsigned narrow[]={112,64,158},wide[]={112,32,256};
    return hc->mode=='M'?measure[hc->step]:(hc->mode=='W'?wide:narrow)[hc->step];
}
static int hc_begin_step(H6Stream *st,HDRLumaStats before) {
    HdrCamera *hc=&st->hdr_camera;
    unsigned prev=st->rear_target;
    hc->target=hc_step_target(hc);
    int err=hc_send(st,hc->target,"HDRCameraTarget");
    hc->command_ns=trial_now_ns();
    hdr_settle_begin(&hc->settle,before,prev==hc->target);
    h6log("[hdrcamera-v1] command token=%08x step=%u target=%u previous=%u frame=%u baseline_q8=%u err=%d\n",
        hc->token,hc->step,hc->target,prev,st->frame_count,hdr_mean_q8(before),err);
    return err;
}
/* Must hold a successful read lock on the raw ISP surface. */
static int hc_input(IOSurfaceRef surf,HdrInput *in) {
    if(!surf)return 0;
    in->y=p_IOSurfaceGetBaseAddressOfPlane(surf,0);
    in->uv=p_IOSurfaceGetBaseAddressOfPlane(surf,1);
    in->y_stride=p_IOSurfaceGetBytesPerRowOfPlane(surf,0);
    in->uv_stride=p_IOSurfaceGetBytesPerRowOfPlane(surf,1);
    return in->y&&in->uv&&in->y_stride>=HDR_W&&in->uv_stride>=HDR_W&&
        p_IOSurfaceGetHeightOfPlane(surf,0)>=HDR_H&&
        p_IOSurfaceGetHeightOfPlane(surf,1)>=HDR_H/2u&&
        p_IOSurfaceGetWidthOfPlane(surf,0)>=HDR_W&&
        p_IOSurfaceGetWidthOfPlane(surf,1)>=HDR_W/2u;
}
static void hc_snapshot(const HdrInput *in,uint8_t *dst) {
    for(unsigned r=0;r<HDR_H;r++)memcpy(dst+r*HDR_W,in->y+r*in->y_stride,HDR_W);
    for(unsigned r=0;r<HDR_H/2u;r++)memcpy(dst+HDR_Y_BYTES+r*HDR_W,in->uv+r*in->uv_stride,HDR_W);
}
static int hc_fuse(H6Stream *st,const HdrInput *high) {
    HdrCamera *hc=&st->hdr_camera;
    HdrInput inputs[3]={
        {hc->low,hc->low+HDR_Y_BYTES,HDR_W,HDR_W},
        {hc->middle,hc->middle+HDR_Y_BYTES,HDR_W,HDR_W},*high};
    HdrOutput out={hc->fused,hc->fused+HDR_Y_BYTES,HDR_W,HDR_W};
    HdrStats stats={0};
    uint64_t start=trial_now_ns();
    int rc=hdr_fuse_nv12(inputs,out,HDR_W,HDR_H,&stats);
    h6log("[hdrfusion-fast-v2] bit-identical lookup-table fusion\n");
    h6log("[hdrcamera-v1] fusion token=%08x rc=%d cpu_wall_ms=%u alignment=%u,%u shifts=%d,%d/%d,%d low=%u high=%u rejected=%u capture_elapsed_ms=%u\n",
        hc->token,rc,hc_ms(trial_now_ns(),start),stats.low_alignment,stats.high_alignment,
        stats.low_dx,stats.low_dy,stats.high_dx,stats.high_dy,stats.low_majority,stats.high_majority,
        stats.motion_rejected,hc_ms(start,hc->started_ns));
    if(rc>=0)hc->fused_fallback=rc==1;
    return rc;
}
/* Called for each successful raw callback, BEFORE the software pacing gate.
 * Preview production never stops during the three exposure transitions. */
static void hc_tick(H6Stream *st,H6BufferSlot *slot,uint64_t entry) {
    HdrCamera *hc=&st->hdr_camera;
    if(!hc_photo_eligible(st)) {
        if(st->channel==0 && access(HDR_ELIGIBLE,0)==0)unlink(HDR_ELIGIBLE);
        return;
    }
    if(access(HDR_ARM_FLAG,0)==0 && st->ae_enabled && !st->ae_locked && st->rear_target) {
        if(access(HDR_ELIGIBLE,0)!=0) {
            int fd=open(HDR_ELIGIBLE,O_WRONLY|O_CREAT,0644);
            if(fd>=0)close(fd);
        }
    } else if(access(HDR_ELIGIBLE,0)==0)unlink(HDR_ELIGIBLE);
    if(hc->mode && access(HDR_ARM_FLAG,0)!=0) { hc_finish(st,"cancelled",1);return; }
    if(hc->holding) {
        unsigned age=hc_ms(trial_now_ns(),hc->hold_ns);
        unsigned ready_age=hc->ready_ns?hc_ms(trial_now_ns(),hc->ready_ns):0;
        if((hc->ready_ns&&ready_age>=4500u)||age>=6500u) {
            hc_finish(st,hc->ready_ns?"complete":"not-delivered",0);
        }
        return;
    }
    if(hc->mode && (!st->ae_enabled||st->ae_locked)) {hc_finish(st,"ae-unavailable",1);return;}
    unsigned mode=0,token=0;
    int starting=!hc->mode;
    if(starting) {
        if(access(HDR_ARM_FLAG,0)!=0||!hc_read_request(&token,&mode))return;
        if(token==hc->last_token)return;
        hc->last_token=token;
        /* One-shot request. It must be owned by mobile for unlink on sticky /var/tmp. */
        if(unlink(HDR_REQ)) {hc_status(token,"request-not-consumed");return;}
        if(!st->ae_enabled||st->ae_locked||!st->rear_target||st->hdr_fixed_target||hdr_read_target()) {
            hc_status(token,"ae-or-manual-request");return;
        }
        hc->token=token;hc->mode=mode;hc->saved=st->rear_target;hc->step=0;
        hc->started_ns=trial_now_ns();hc->holding=hc->published=0;hc->ready_ns=0;
        hc_status(token,"running");
        h6log("[hdrcamera-v1] begin token=%08x mode=%c baseline_target=%u frame=%u\n",token,mode,hc->saved,st->frame_count);
        if(mode!='M') {
            hc->low=malloc(HDR_NV_BYTES);
            hc->middle=malloc(HDR_NV_BYTES);
            hc->fused=malloc(HDR_NV_BYTES);
            if(!hc->low||!hc->middle||!hc->fused){hc_finish(st,"alloc-failed",0);return;}
        }
    }
    if(!slot->surf||p_IOSurfaceLock(slot->surf,1,NULL)){hc_finish(st,"surface-lock-failed",1);return;}
    HdrInput input;
    if(!hc_input(slot->surf,&input)){
        p_IOSurfaceUnlock(slot->surf,1,NULL);hc_finish(st,"surface-layout-failed",1);return;
    }
    HDRLumaStats sample=hdr_sample_luma(input.y,input.y_stride);
    if(!sample.count) {
        p_IOSurfaceUnlock(slot->surf,1,NULL);hc_finish(st,"sample-failed",1);return;
    }
    if(starting) {
        p_IOSurfaceUnlock(slot->surf,1,NULL);
        if(hc_begin_step(st,sample))hc_finish(st,"target-failed",1);
        return;
    }
    if(entry<hc->command_ns){p_IOSurfaceUnlock(slot->surf,1,NULL);return;}
    int settled=hdr_settle_frame(&hc->settle,sample);
    unsigned ms=hc_ms(entry,hc->command_ns);
    int timeout=ms>=1250u||hc->settle.frames>=32u;
    h6log("[hdrsettle-v1] token=%08x step=%u target=%u frame=%u age_frames=%u age_ms=%u mean_q8=%u dark=%u bright=%u clipped=%u samples=%u changed=%u stable=%u\n",
      hc->token,hc->step,hc->target,st->frame_count,hc->settle.frames,ms,hdr_mean_q8(sample),
      sample.dark,sample.bright,sample.clipped,sample.count,hc->settle.changed,hc->settle.stable);
    if(!settled&&!timeout){p_IOSurfaceUnlock(slot->surf,1,NULL);return;}
    h6log("[hdrcamera-v1] exposure-result token=%08x step=%u target=%u outcome=%s age_frames=%u age_ms=%u mean_q8=%u\n",
        hc->token,hc->step,hc->target,settled?"settled":"timeout",hc->settle.frames,ms,hdr_mean_q8(sample));
    if(!settled&&hc->mode!='M') {
        p_IOSurfaceUnlock(slot->surf,1,NULL);hc_finish(st,"exposure-timeout",1);return;
    }
    if(hc->mode=='M') {
        p_IOSurfaceUnlock(slot->surf,1,NULL);
        if(++hc->step==8){hc_finish(st,"measured",1);return;}
        if(hc_begin_step(st,sample))hc_finish(st,"target-failed",1);
        return;
    }
    if(hc->step<2) {
        hc_snapshot(&input,hc->step==0?hc->middle:hc->low);
        p_IOSurfaceUnlock(slot->surf,1,NULL);
        hc->step++;
        if(hc_begin_step(st,sample))hc_finish(st,"target-failed",1);
        return;
    }
    /* Two packed snapshots plus the current ISP high frame, with a separate
     * packed output. No extra IOSurface allocations or retained ring slots.
     * First diagnostic deliberately measures synchronous fusion time. */
    int result=hc_fuse(st,&input);
    p_IOSurfaceUnlock(slot->surf,1,NULL);
    if(result<0){hc_finish(st,"fusion-failed",1);return;}
    free(hc->low);free(hc->middle);hc->low=hc->middle=NULL;
    if(hc_restore(st)){hc_finish(st,"restore-failed",0);return;}
    hc->holding=1;hc->hold_ns=trial_now_ns();hc->published=0;hc->ready_ns=0;
    hc_status(hc->token,"publishing");
}
/* Use the SAME existing independent consumer buffer and mount rotation as
 * normal preview. No on-screen graphics or new compressed image backend. */
static bool hc_copy_fused(H6Stream *st,IOSurfaceRef dst,bool rotate) {
    HdrCamera *hc=&st->hdr_camera;
    if(!hc->holding||!hc->fused||!dst)return false;
    if(p_IOSurfaceLock(dst,0,NULL))return false;
    bool ok=true;
    for(unsigned plane=0;plane<2;plane++) {
        unsigned rows=plane?HDR_H/2u:HDR_H;
        const uint8_t *base=hc->fused+(plane?HDR_Y_BYTES:0);
        uint8_t *target=p_IOSurfaceGetBaseAddressOfPlane(dst,plane);
        size_t db=p_IOSurfaceGetBytesPerRowOfPlane(dst,plane);
        if(!target||db<HDR_W||p_IOSurfaceGetHeightOfPlane(dst,plane)<rows){ok=false;break;}
        for(unsigned r=0;r<rows;r++) {
            const uint8_t *sp=base+r*HDR_W;
            uint8_t *dp=target+(rotate?rows-1-r:r)*db;
            if(!rotate){memcpy(dp,sp,HDR_W);continue;}
            unsigned x=0;
#if TRIAL_HAVE_NEON
            for(;x+16<=HDR_W;x+=16) {
                uint8x16_t v=trial_reverse16(vld1q_u8(sp+x));
                if(plane)v=vrev16q_u8(v);
                vst1q_u8(dp+HDR_W-x-16,v);
            }
#endif
            if(!plane)for(;x<HDR_W;x++)dp[HDR_W-1-x]=sp[x];
            else for(;x<HDR_W;x+=2){dp[HDR_W-2-x]=sp[x];dp[HDR_W-1-x]=sp[x+1];}
        }
    }
    p_IOSurfaceUnlock(dst,0,NULL);
    return ok;
}
static void hc_published(H6Stream *st) {
    HdrCamera *hc=&st->hdr_camera;
    if(hc->holding && ++hc->published==4) {
        hc->ready_ns=trial_now_ns();
        h6log("[hdrcamera-v1] ready token=%08x fallback=%u frame=%u elapsed_ms=%u\n",
            hc->token,hc->fused_fallback,st->frame_count,hc_ms(hc->ready_ns,hc->started_ns));
        hc_status(hc->token,hc->fused_fallback?"ready-fallback":"ready");
    }
}
