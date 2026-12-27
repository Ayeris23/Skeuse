/* GPL-2.0-or-later. Runs inside H6ISP; no custom shutter replay, no fusion.
 * All state access occurs with H6Stream.lock held. Uses the established
 * 0x0204 AE target helper and existing still queue/consumer pool. */
#ifndef SKEUSE_NATIVE_BRACKET_IMPL_H
#define SKEUSE_NATIVE_BRACKET_IMPL_H
static CFTypeRef nb_dict_get(CFDictionaryRef d,const char *key) {
    CFStringRef k=p_CFStringCreateWithCString(NULL,key,kCFStringEncodingUTF8);
    if(!k)return NULL;
    CFTypeRef val=p_CFDictionaryGetValue(d,k);
    p_CFRelease(k);
    return val;
}
/* 0: ordinary still; 1: the exact observed HDR request; -1: other bracket. */
static int nb_parse_request(CFTypeRef v) {
    if(!v||p_CFGetTypeID(v)!=p_CFDictionaryGetTypeID())return 0;
    CFTypeRef a=nb_dict_get(v,"AEBracketedCaptureParams");
    CFTypeRef pre=nb_dict_get(v,"ProvidePreBracketedFrame");
    if(!a)return 0;
    if(!pre||p_CFGetTypeID(pre)!=p_CFBooleanGetTypeID()||!p_CFBooleanGetValue(pre)||
       !p_CFArrayGetTypeID||!p_CFArrayGetCount||!p_CFArrayGetValueAtIndex||
       p_CFGetTypeID(a)!=p_CFArrayGetTypeID()||p_CFArrayGetCount(a)!=3)return -1;
    const double wanted[3]={2.0,0.0,-2.0};
    for(unsigned i=0;i<3;i++) {
        CFTypeRef e=p_CFArrayGetValueAtIndex(a,(CFIndex)i);double n=0;
        if(!e||p_CFGetTypeID(e)!=p_CFNumberGetTypeID()||
           !p_CFNumberGetValue(e,kCFNumberFloat64Type,&n)||n!=wanted[i])return -1;
    }
    return 1;
}
static void nb_end(H6Stream *st,const char *why,int restore) {
    NativeBracket *b=&st->native_bracket;
    if(!b->active)return;
    unsigned serial=b->serial,step=b->step,base=b->saved;
    uint64_t started=b->started_ns;
    b->active=0;
    int err=0;
    if(restore&&st->running&&base) {
        err=hc_send(st,base,"NativeHDRRestore");
        if(err)st->rear_target=0; /* leave unchanged until reopened, as prior custom trial */
    }
    nh_log("[native-bracket-v1] end seq=%u reason=%s enqueued=%u restore_target=%u restore_rc=%d elapsed_ms=%u",
        serial,why,step,base,err,hc_ms(trial_now_ns(),started));
    h6log("[native-bracket-v1] end seq=%u reason=%s enqueued=%u restore_target=%u restore_rc=%d elapsed_ms=%u measured=%u failures=%u\n",
        serial,why,step,base,err,hc_ms(trial_now_ns(),started),b->measured,b->publish_failures);
}
/* Return 1 if the setter was handled (success or explicit rejection). */
static int nb_request(H6Stream *st,CFTypeRef v,OSStatus *out) {
    if(st->native_bracket.active) {
        *out=kFigBaseObjectError_InvalidParameter;
        nh_log("[native-bracket-v1] duplicate/ordinary request during capture rejected");
        return 1;
    }
    if(access(NB_ARM,0))return 0;
    int request=nb_parse_request(v);
    if(!request)return 0;
    unsigned targets[4];
    int suitable=(request==1&&st->running&&st->channel==0&&st->trial_full_photo&&st->trial_yuv_photo&&
        st->out_w==HDR_W&&st->out_h==HDR_H&&st->out_pixfmt==PIXFMT_420F&&st->ae_enabled&&!st->ae_locked&&
        !st->hdr_camera.mode&&!st->hdr_fixed_target&&!st->hdr_failed&&!st->still_pending&&
        access(HDR_ARM_FLAG,0)!=0&&access(HDR_REQ,0)!=0&&!hdr_read_target()&&
        st->still_queue&&p_CMBufferQueueGetBufferCount(st->still_queue)==0&&
        nb_target_plan(st->rear_target,targets));
    if(!suitable) {
        *out=kFigBaseObjectError_InvalidParameter;
        nh_log("[native-bracket-v1] rejected request=%d running=%d channel=%u dims=%ux%u AE=%d locked=%d target=%u",
            request,st->running,st->channel,st->out_w,st->out_h,st->ae_enabled,st->ae_locked,st->rear_target);
        return 1;
    }
    NativeBracket *b=&st->native_bracket;
    unsigned serial=b->serial+1;memset(b,0,sizeof(*b));
    b->serial=serial;b->active=1;b->saved=st->rear_target;
    for(unsigned i=0;i<4;i++)b->targets[i]=targets[i];
    b->started_ns=b->command_ns=trial_now_ns();
    *out=0;
    nh_log("[native-bracket-v1] begin seq=%u reference-first requested_ev=2,0,-2 target_plan=%u,%u,%u,%u",
        b->serial,targets[0],targets[1],targets[2],targets[3]);
    h6log("[native-bracket-v1] begin seq=%u target_plan=%u,%u,%u,%u (uncalibrated AE targets)\n",
        b->serial,targets[0],targets[1],targets[2],targets[3]);
    return 1;
}
/* Called once for each callback. Return true only for THIS frame, not a
 * latched ready state. If no independent consumer buffer is available, the
 * next callback re-evaluates convergence before attempting publication. */
static bool nb_frame(H6Stream *st,H6BufferSlot *slot,uint64_t entry,int valid) {
    NativeBracket *b=&st->native_bracket;
    if(!b->active)return false;
    if(access(NB_ARM,0)||(b->measured && access(META_HDR_ARM,0))||access(HDR_ARM_FLAG,0)==0||access(HDR_REQ,0)==0||
       hdr_read_target()||!st->ae_enabled||st->ae_locked) {
        nb_end(st,"cancelled",1);return false;
    }
    uint64_t now=trial_now_ns();
    unsigned total=hc_ms(now,b->started_ns), age=hc_ms(now,b->command_ns);
    if(total>=NB_TOTAL_TIMEOUT_MS||age>=NB_STEP_TIMEOUT_MS) {
        nb_end(st,"timeout",1);return false;
    }
    if(!valid||entry<b->command_ns||!slot->surf||p_IOSurfaceLock(slot->surf,1,NULL))return false;
    HDRLumaStats a=hdr_sample_luma(p_IOSurfaceGetBaseAddressOfPlane(slot->surf,0),
                                  p_IOSurfaceGetBytesPerRowOfPlane(slot->surf,0));
    p_IOSurfaceUnlock(slot->surf,1,NULL);
    if(!a.count)return false;
    bool ready=b->step==0||nb_settle_sample(b,a,age);
    if(b->step>0)nh_log("[native-bracket-v1] settle seq=%u step=%u target=%u age_ms=%u frames=%u stable=%u mean_q8=%u baseline_q8=%u",
        b->serial,b->step,b->targets[b->step],age,b->frames,b->stable,hdr_mean_q8(a),hdr_mean_q8(b->baseline));
    if(!ready||p_CMBufferQueueGetBufferCount(st->still_queue)>=4)return false;
    b->selected=a;
    return true;
}
/* Only advance after the ORIGINAL still queue actually accepts the sample. */
static void nb_published(H6Stream *st,int rc) {
    NativeBracket *b=&st->native_bracket;
    if(!b->active)return;
    if(rc) {
        if(b->measured) {
            /* Transient allocation/verification/enqueue failure: do not
             * advance or replay a stale sample. Try a fresh matched frame
             * while the existing step and total deadlines still allow it. */
            ++b->publish_failures;
            h6log("[metadata-hdr-v1] retry seq=%u step=%u rc=%d attempts=%u\n",
                b->serial,b->step,rc,b->publish_failures);
        } else nb_end(st,"still-publish-failed",1);
        return;
    }
    nh_log("[native-bracket-v1] published seq=%u step=%u role=%s requested_ev=%d target=%u frame=%u mean_q8=%u dark=%u bright=%u clipped=%u",
        b->serial,b->step,b->step==0?"reference":"bracket",nb_ev(b->step),b->targets[b->step],
        st->frame_count,hdr_mean_q8(b->selected),b->selected.dark,b->selected.bright,b->selected.clipped);
    if(b->measured)h6log("[metadata-hdr-v1] selected seq=%u step=%u host_frame=%u mean_q8=%u dark=%u bright=%u clipped=%u samples=%u\n",
        b->serial,b->step,st->frame_count,hdr_mean_q8(b->selected),b->selected.dark,b->selected.bright,b->selected.clipped,b->selected.count);
    if(++b->step==4){nb_end(st,"complete",1);return;}
    if(hc_send(st,b->targets[b->step],"NativeHDRTarget")) {
        nb_end(st,"target-failed",1);return;
    }
    nb_settle_begin(b,b->selected,trial_now_ns());
    nh_log("[native-bracket-v1] command seq=%u next_step=%u requested_ev=%d target=%u",
        b->serial,b->step,nb_ev(b->step),b->targets[b->step]);
}
#endif
