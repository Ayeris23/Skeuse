/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Metadata experiment over the already validated Poseidon pool catalogue.
 * Type 0 / pool 1 = preview metadata; type 8 / pool 9 = capture metadata.
 * No ISP configuration writes. Allocation is separately gated from a
 * bounded batches of distinct async submissions; one outstanding by default,
 * two only in the explicitly armed duplex experiment.
 * The existing cold-close ownership boundary is retained.
 * Verified exposure is propagated on matched previews; on the explicitly
 * armed sustained preview or one-shot ordinary still, calibrated ISO may
 * also be propagated.
 * v1.7 additionally supports a bounded, explicitly synthetic preview-only
 * attachment probe with no metadata DMA. Raw payload and gain values
 * remain diagnostic outside the explicitly armed sustained or still path. */
#ifndef SKEUSE_METADATA_RECEIVE_H
#define SKEUSE_METADATA_RECEIVE_H
#define META_ALLOC_ARM "/private/var/tmp/skeuse_metadata_alloc_v1"
#define META_RECEIVE_ARM "/private/var/tmp/skeuse_metadata_receive_v1"
#define META_STILL_ARM "/private/var/tmp/skeuse_metadata_still_v1"
#define META_SUSTAIN_ARM "/private/var/tmp/skeuse_metadata_sustain_v1"
#define META_GAIN_ARM "/private/var/tmp/skeuse_metadata_gain_v1"
#define META_ROLLING_ARM "/private/var/tmp/skeuse_metadata_rolling_v1"
#define META_ROLLING_LIMIT 64u
#define META_GAIN_LIMIT 32u
#define META_DUPLEX_ARM "/private/var/tmp/skeuse_metadata_duplex_v1"
#define META_TIGHT_ARM "/private/var/tmp/skeuse_metadata_tight_v1"
#define META_TIGHT_SPACING 2u
#define META_DENSE_ARM "/private/var/tmp/skeuse_metadata_dense_v1"
#define META_DENSE_SPACING 6u
#define META_PROBE_ARM "/private/var/tmp/skeuse_metadata_probe_v1"
#define META_PROBE_EXPOSURE_US 40000u /* intentionally artificial, never sensor data */
#define META_PROBE_LIMIT_NS 15000000000ULL
#define META_PROBE_LIMIT_FRAMES 240u
#define META_STILL_LIMIT_NS 250000000ULL
#define META_STILL_LIMIT_FRAMES 4u
#define META_BYTES 11328u
#define META_ALLOC 16384u
#define META_WIDTH 64u
#define META_HEIGHT 177u
#define META_POOL 1u
#define META_FILL 0xa5u
static volatile uint32_t meta_process_attempted;
static unsigned meta_request_cap(const H6Session *s) {
    return s && s->metadata_rolling ? (s->metadata_gain?META_GAIN_LIMIT:META_ROLLING_LIMIT) : s && s->metadata_duplex ? 2u : s && s->metadata_sustain ? META_SUSTAIN_LIMIT : META_BURST_LIMIT;
}
static bool meta_catalogue_matches(const MetaPoolQuery *q, unsigned image_pool) {
    if(!q->count || q->count>15 || image_pool!=2)return false;
    unsigned preview=0,capture=0,image=0;
    for(unsigned i=0;i<q->count;i++) {
        const MetaPoolRecord *r=&q->records[i];
        if(r->type==0 && r->pool==1 && r->bytes==META_BYTES && r->field4==64 && r->field6==1)++preview;
        if(r->type==8 && r->pool==9 && r->bytes==META_BYTES && r->field4==64 && r->field6==1)++capture;
        if(r->type==1 && r->pool==image_pool)++image;
    }
    return preview==1 && capture==1 && image==1;
}
static bool meta_symbols(void) {
    return p_IOSurfaceCreate && p_IOSurfaceGetAllocSize && p_IOSurfaceGetWidth &&
        p_IOSurfaceGetHeight && p_IOSurfaceGetBytesPerElement && p_IOSurfaceGetPlaneCount &&
        p_IOSurfaceGetPixelFormat && p_kIOSurfaceWidth && *p_kIOSurfaceWidth &&
        p_kIOSurfaceHeight && *p_kIOSurfaceHeight && p_kIOSurfaceBytesPerRow &&
        *p_kIOSurfaceBytesPerRow && p_kIOSurfaceBytesPerElement && *p_kIOSurfaceBytesPerElement &&
        p_kIOSurfaceAllocSize && *p_kIOSurfaceAllocSize;
}
/* The old driver already uses this native key and a CFNumber float64 in
 * seconds. Require both keys and the attachment getter before arming. */
static bool meta_exposure_symbols(void) {
    return p_kFigCaptureStreamMetadata_ExposureTime && *p_kFigCaptureStreamMetadata_ExposureTime &&
        p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary &&
        *p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary &&
        p_CFNumberCreate && p_CFNumberGetValue && p_CFGetTypeID && p_CFNumberGetTypeID &&
        p_CFDictionaryGetTypeID && p_CFDictionaryGetValue && p_CFDictionarySetValue &&
        p_CMSetAttachment && p_CMGetAttachment;
}
static bool meta_read_exposure_us(CFTypeRef dict,uint32_t *out) {
    if(!dict || !out || !meta_exposure_symbols() ||
       p_CFGetTypeID(dict)!=p_CFDictionaryGetTypeID())return false;
    CFTypeRef value=p_CFDictionaryGetValue(dict,*p_kFigCaptureStreamMetadata_ExposureTime);
    double seconds=0.0;
    if(!value || p_CFGetTypeID(value)!=p_CFNumberGetTypeID() ||
       !p_CFNumberGetValue(value,kCFNumberFloat64Type,&seconds) ||
       !(seconds>=0.000001 && seconds<=1.0))return false;
    *out=(uint32_t)(seconds*1000000.0+0.5);
    return true;
}
/* Update only this newly built per-image dictionary. Verify both the typed
 * value and the real CoreMedia attachment before allowing a queue offer.
 * CMGetAttachment returns a borrowed object; do not release it here. */
static bool meta_read_iso(CFTypeRef dict,int32_t type,double *out) {
    if(!dict || !out || !meta_exposure_symbols() ||
       !p_kFigCaptureStreamMetadata_ISOSpeedRating || !*p_kFigCaptureStreamMetadata_ISOSpeedRating ||
       p_CFGetTypeID(dict)!=p_CFDictionaryGetTypeID())return false;
    CFTypeRef value=p_CFDictionaryGetValue(dict,*p_kFigCaptureStreamMetadata_ISOSpeedRating);
    if(!value || p_CFGetTypeID(value)!=p_CFNumberGetTypeID())return false;
    if(type==kCFNumberSInt32Type) {
        int32_t integer=0;
        if(!p_CFNumberGetValue(value,type,&integer))return false;
        *out=(double)integer;
    } else if(!p_CFNumberGetValue(value,type,out))return false;
    return *out>=1.0 && *out<=128000.0;
}
static bool meta_attach_exposure_kind(H6Session *s,CMSampleBufferRef sample,CFMutableDictionaryRef dict,uint32_t frame,uint32_t us,bool probe,double iso) {
    if(!s || !sample || !dict || !us || us>1000000u || !meta_exposure_symbols())return false;
    uint32_t baseline=0,written=0,attached=0,mode=0xffffffffu;
    double base_iso=0.0,written_iso=0.0,attached_iso=0.0;
    if(iso!=0.0 && (probe || !(iso>=1.0 && iso<=128000.0) ||
       !meta_read_iso(dict,kCFNumberSInt32Type,&base_iso) || base_iso!=100.0))return false;
    if(!meta_read_exposure_us(dict,&baseline) || baseline!=33000u)return false;
    double sec=(double)us/1000000.0;
    CFNumberRef n=p_CFNumberCreate(NULL,kCFNumberFloat64Type,&sec);
    if(!n)return false;
    p_CFDictionarySetValue(dict,*p_kFigCaptureStreamMetadata_ExposureTime,n);
    p_CFRelease(n);
    if(!meta_read_exposure_us(dict,&written) || written!=us)return false;
    if(iso!=0.0) {
        CFNumberRef number=p_CFNumberCreate(NULL,kCFNumberFloat64Type,&iso);
        if(!number)return false;
        p_CFDictionarySetValue(dict,*p_kFigCaptureStreamMetadata_ISOSpeedRating,number);
        p_CFRelease(number);
        if(!meta_read_iso(dict,kCFNumberFloat64Type,&written_iso) || written_iso!=iso)return false;
    }
    CFStringRef attachment_key=*p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary;
    p_CMSetAttachment(sample,attachment_key,dict,kCMAttachmentMode_ShouldPropagate);
    CFTypeRef observed=p_CMGetAttachment(sample,attachment_key,&mode);
    bool ok=meta_read_exposure_us(observed,&attached) && attached==us && mode==kCMAttachmentMode_ShouldPropagate;
    if(iso!=0.0) {
        ok=ok && meta_read_iso(observed,kCFNumberFloat64Type,&attached_iso) && attached_iso==iso;
        if(!s->ring_active || !ok || frame%120u==0)h6log("[metadata-receive-v2.6] iso-attachment session=%u frame=%u baseline=%u measured_milli=%u attached_milli=%u verified=%u\n",
              s->id,frame,(unsigned)base_iso,(unsigned)(iso*1000.0+0.5),
              (unsigned)(attached_iso*1000.0+0.5),ok);
    }
    if(probe) {
        /* No per-frame logging during the bounded window except first and failure. */
        if(s->metadata_probe_attempts==1u || !ok)
            h6log("[metadata-receive-v2.6] probe-attachment session=%u frame=%u baseline_us=%u diagnostic_us=%u written_us=%u attached_us=%u mode=%u verified=%u synthetic=1 iso_unchanged=1\n",
                  s->id,frame,baseline,us,written,attached,mode,ok);
        return ok;
    }
    if(!s->ring_active || !ok || frame%120u==0)h6log("[metadata-receive-v2.6] exposure-attachment session=%u sample=%u frame=%u baseline_us=%u measured_us=%u written_us=%u attached_us=%u mode=%u verified=%u iso_unchanged=%u\n",
          s->id,meta_current_sample(s),frame,baseline,us,written,attached,mode,ok,iso==0.0);
    return ok;
}
/* Diagnostic propagation only. No ISP call, metadata surface, exposure command,
 * pairing or changes to the actual sensor. Arm is single-use, starts at a
 * settled preview frame, then modifies only the delivered preview attachment. */
static void meta_probe_end(H6Session *s,const char *reason) {
    s->metadata_probe_active=false;
    h6log("[metadata-receive-v2.6] probe-end session=%u reason=%s attempts=%u verified=%u published=%u synthetic=1 no_metadata_dma=1\n",
          s->id,reason,s->metadata_probe_attempts,s->metadata_probe_verified,s->metadata_probe_published);
}
static bool meta_probe_eligible(H6Stream *st) {
    return st->running && !st->draining && st->channel==0 &&
        st->trial_full_photo && st->trial_yuv_photo && st->out_w==4032 && st->out_h==3024 &&
        st->out_pixfmt==PIXFMT_420F && st->first_published && st->startup_good>=4 && st->ae_enabled &&
        !st->still_pending && !st->focus_frames && !st->settle_frames &&
        !st->native_bracket.active && !st->hdr_camera.mode && !st->hdr_camera.holding &&
        !st->hdr_fixed_target && access(NB_ARM,0)!=0 && access(NH_ARM,0)!=0 &&
        access(HDR_ARM_FLAG,0)!=0 && access(AE_READ_BIAS,0)!=0 && access(AE_READ_PARAMS,0)!=0 &&
        access(META_POOL_ARM,0)!=0 && access(META_ALLOC_ARM,0)!=0 &&
        access(META_RECEIVE_ARM,0)!=0 && access(META_STILL_ARM,0)!=0 && access(META_DENSE_ARM,0)!=0 && access(META_TIGHT_ARM,0)!=0 && access(META_SUSTAIN_ARM,0)!=0 && access(META_DUPLEX_ARM,0)!=0 && access(META_ROLLING_ARM,0)!=0 && access(META_GAIN_ARM,0)!=0;
}
static bool meta_preview_probe(H6Stream *st) {
    H6Session *s=st->session;
    if(!s || !st->dev)return false;
    if(!s->metadata_probe_active) {
        if(s->metadata_probe_started || st->frame_count<30 || st->frame_count%30u ||
           access(META_PROBE_ARM,0)!=0 || !meta_probe_eligible(st) ||
           st->dev->metadata_receive_used || !meta_exposure_symbols())return false;
        if(!__sync_bool_compare_and_swap(&meta_process_attempted,0u,1u))return false;
        if(unlink(META_PROBE_ARM)!=0) {
            h6log("[metadata-receive-v2.6] probe-refused cannot-consume-arm\n");
            return false;
        }
        st->dev->metadata_receive_used=true;
        s->metadata_probe_started=s->metadata_probe_active=true;
        s->metadata_probe_start_ns=trial_now_ns();
        h6log("[metadata-receive-v2.6] probe-start session=%u frame=%u diagnostic_us=%u synthetic=1 no_metadata_dma=1\n",
              s->id,st->frame_count,META_PROBE_EXPOSURE_US);
    }
    uint64_t now=trial_now_ns();
    if(!meta_probe_eligible(st) || !meta_exposure_symbols() ||
       s->metadata_probe_attempts>=META_PROBE_LIMIT_FRAMES ||
       now<s->metadata_probe_start_ns || now-s->metadata_probe_start_ns>=META_PROBE_LIMIT_NS) {
        meta_probe_end(s,"window-or-state");return false;
    }
    return true;
}
static bool meta_geometry(IOSurfaceRef surf,size_t *actual) {
    if(!surf || !meta_symbols())return false;
    *actual=p_IOSurfaceGetAllocSize(surf);
    return *actual>=META_ALLOC && *actual<=65536 &&
        p_IOSurfaceGetWidth(surf)==META_WIDTH && p_IOSurfaceGetHeight(surf)==META_HEIGHT &&
        p_IOSurfaceGetBytesPerRow(surf)==META_WIDTH && p_IOSurfaceGetBytesPerElement(surf)==1 &&
        p_IOSurfaceGetPlaneCount(surf)==0 && p_IOSurfaceGetPixelFormat(surf)==0 &&
        p_IOSurfaceGetID(surf)!=0;
}
static IOSurfaceRef meta_allocate(size_t *size) {
    if(!meta_symbols()) {
        h6log("[metadata-receive-v2.6] alloc-refused optional-symbol-missing\n");
        return NULL;
    }
    CFMutableDictionaryRef d=dict_create();
    if(!d)return NULL;
    dict_set_i32(d,*p_kIOSurfaceWidth,META_WIDTH);
    dict_set_i32(d,*p_kIOSurfaceHeight,META_HEIGHT);
    dict_set_i32(d,*p_kIOSurfaceBytesPerRow,META_WIDTH);
    dict_set_i32(d,*p_kIOSurfaceBytesPerElement,1);
    dict_set_i32(d,*p_kIOSurfaceAllocSize,META_ALLOC);
    IOSurfaceRef surf=p_IOSurfaceCreate(d);
    p_CFRelease(d);
    if(!surf) {h6log("[metadata-receive-v2.6] alloc-refused create-failed\n");return NULL;}
    bool ok=meta_geometry(surf,size);
    h6log("[metadata-receive-v2.6] layout valid=%u sid=%u alloc=%u w=%u h=%u bpr=%u bpe=%u planes=%u format=0x%08x\n",
          ok,p_IOSurfaceGetID(surf),(unsigned)*size,(unsigned)p_IOSurfaceGetWidth(surf),
          (unsigned)p_IOSurfaceGetHeight(surf),(unsigned)p_IOSurfaceGetBytesPerRow(surf),
          (unsigned)p_IOSurfaceGetBytesPerElement(surf),(unsigned)p_IOSurfaceGetPlaneCount(surf),
          (unsigned)p_IOSurfaceGetPixelFormat(surf));
    if(!ok || p_IOSurfaceLock(surf,0,NULL)) {p_CFRelease(surf);return NULL;}
    uint8_t *base=p_IOSurfaceGetBaseAddress(surf);
    if(base)memset(base,META_FILL,*size);
    kern_return_t rc=p_IOSurfaceUnlock(surf,0,NULL);
    if(!base || rc){p_CFRelease(surf);return NULL;}
    return surf;
}
static bool meta_callback_matches(H6Session *s,kern_return_t result,void **args,uint32_t count) {
    /* Kernel batches use two initial scalar slots followed by returned
     * IOSurface IDs. The normal single return has 3 args; observed pool-1
     * callback has 4, matching the two-buffer batch path. Never interpret
     * a scalar as a pointer or read an unverified surface. */
    if(!s || !s->metadata_surface || !s->metadata_submitted || s->metadata_completed ||
       result || !args || (count!=3 && count!=4))return false;
    unsigned matches=0;
    for(uint32_t i=2;i<count;i++)if((uintptr_t)args[i]==s->metadata_sid)++matches;
    return matches==1;
}
typedef struct {
    uint32_t frame, section, exposure_us;
    uint16_t gain_a, gain_b, gain_c;
} MetaAE;
static uint16_t meta_read16(const uint8_t *b) {
    return (uint16_t)((unsigned)b[0] | ((unsigned)b[1]<<8));
}
static uint32_t meta_read32(const uint8_t *b) {
    return (uint32_t)meta_read16(b) | ((uint32_t)meta_read16(b+2)<<16);
}
/* Observed Poseidon 0x032c header and section directory, not a fixed
 * absolute AE offset. Writer uses the AE section base and stores a
 * 32-bit microsecond exposure and three 16-bit gain values at +0,+4,+6,+8.
 * Exposure is used only after verified matching. */
static bool meta_decode_ae(const uint8_t *b,size_t n,MetaAE *out) {
    if(!b || !out || n!=META_BYTES || meta_read16(b)!=0x032c ||
       meta_read16(b+2)!=1 || meta_read32(b+0x10)!=25)return false;
    uint32_t start=meta_read32(b+0x1c),end=meta_read32(b+0x20);
    if(start<0x78 || start>n-10 || end>n || end<start+10 ||
       (start&3) || meta_read32(b+0x18)>=start)return false;
    MetaAE ae;
    ae.frame=meta_read32(b+0xc);ae.section=start;
    ae.exposure_us=meta_read32(b+start);
    ae.gain_a=meta_read16(b+start+4);ae.gain_b=meta_read16(b+start+6);
    ae.gain_c=meta_read16(b+start+8);
    if(!ae.frame || ae.frame==0xa5a5a5a5u || !ae.exposure_us ||
       ae.exposure_us>1000000 || !ae.gain_a || !ae.gain_b || !ae.gain_c ||
       ae.gain_a==0xa5a5 || ae.gain_b==0xa5a5 || ae.gain_c==0xa5a5)return false;
    *out=ae;return true;
}
/* ISO calibration is part of the same firmware payload, not cached.
 * Header directory matches the stock H6ISP frame metadata layout. The
 * three nonzero gains are Q8; base ISO is integer; range gain is Q8.
 * Formula is the mathematical relationship from native calibration.
 * Refuse absent, out-of-bounds, sentinel or implausible fields. */
typedef struct { uint32_t base_iso,dn_per_lux_sec; uint16_t range_q8; double iso; } MetaISO;
static bool meta_decode_iso(const uint8_t *b,size_t n,const MetaAE *ae,MetaISO *out) {
    if(!b || !ae || !out || n!=META_BYTES)return false;
    uint32_t start=meta_read32(b+0x14), end=meta_read32(b+0x18);
    if(start<0x78 || (start&3) || start>n-0x186 || end>n ||
       end<start+0x186 || end>=ae->section)return false;
    MetaISO v={0};
    v.base_iso=meta_read32(b+start+0x168);
    v.dn_per_lux_sec=meta_read32(b+start+0x16c);
    v.range_q8=meta_read16(b+start+0x184);
    if(v.base_iso<1 || v.base_iso>1000 || v.dn_per_lux_sec<1 ||
       v.dn_per_lux_sec>10000000 || v.range_q8<128 || v.range_q8>4096 ||
       !ae->gain_a || !ae->gain_b || !ae->gain_c)return false;
    v.iso=(double)v.base_iso*((double)ae->gain_a/256.0)*
        ((double)ae->gain_b/256.0)*((double)ae->gain_c/256.0)/
        ((double)v.range_q8/256.0);
    if(!(v.iso>=1.0 && v.iso<=128000.0))return false;
    *out=v;return true;
}
/* Still requests are observed under the existing stream lock. Consume the
 * explicit arm at the shutter, not while previewing; no IOConnect in the
 * setter. An ambiguous/repeated request simply uses the normal still path. */
static void meta_note_still_request(H6Stream *st,bool ordinary) {
    H6Session *s=st->session;
    if(s && (s->metadata_still_wait || s->metadata_still_intent)) {
        s->metadata_still_wait=false;s->metadata_still_intent=false;
        h6log("[metadata-receive-v2.6] still-fallback session=%u reason=duplicate-request\n",s->id);
        return;
    }
    if(access(META_STILL_ARM,0)!=0)return;
    if(unlink(META_STILL_ARM)!=0) {
        h6log("[metadata-receive-v2.6] still-refused cannot-consume-arm\n");return;
    }
    if(!ordinary || !s || !st->dev || st->still_pending || st->channel!=0 ||
       !st->running || st->draining || st->dev->metadata_receive_used ||
       s->metadata_still_trial || access(META_ALLOC_ARM,0)==0 || access(META_RECEIVE_ARM,0)==0 || access(META_DENSE_ARM,0)==0 || access(META_TIGHT_ARM,0)==0 || access(META_SUSTAIN_ARM,0)==0 || access(META_DUPLEX_ARM,0)==0 || access(META_ROLLING_ARM,0)==0 || access(META_GAIN_ARM,0)==0) {
        h6log("[metadata-receive-v2.6] still-refused request-ineligible\n");return;
    }
    s->metadata_still_intent=true;s->metadata_still_before=st->still_count;
    h6log("[metadata-receive-v2.6] still-request session=%u host_frame=%u still_before=%u\n",
          s->id,st->frame_count,st->still_count);
}
/* No blocking wait. Let ordinary preview/recycle run while capture is
 * deferred. Expire at the next callback on any ambiguity or deadline. */
static bool meta_still_wait_active(H6Stream *st,uint64_t now) {
    H6Session *s=st->session;
    if(!s || !s->metadata_still_wait)return false;
    if(!st->still_pending || st->still_count!=s->metadata_still_before ||
       s->metadata_fault || !st->running || st->draining ||
       st->focus_frames || st->settle_frames || st->native_bracket.active ||
       st->hdr_camera.mode || st->hdr_camera.holding ||
       now<s->metadata_still_started || now-s->metadata_still_started>=META_STILL_LIMIT_NS ||
       st->frame_count-s->metadata_last_submit_frame>=META_STILL_LIMIT_FRAMES) {
        s->metadata_still_wait=false;
        h6log("[metadata-receive-v2.6] still-fallback session=%u reason=deadline-or-state host_frame=%u\n",s->id,st->frame_count);
        return false;
    }
    return true;
}
/* Identify the unique outstanding image in the verified pair.
 * Keep ownership unchanged until the ordinary locked callback worker
 * consumes it. Every accepted pair now contributes a host frame count;
 * the firmware sequence must therefore equal the next host frame. */
static H6CallbackTicket *meta_match_peer(H6Session *s,const uint32_t a[4],uint32_t count,const MetaAE *ae) {
    H6Stream *st=s?s->stream:NULL;
    if(!st || !ae || count!=4 || a[0] || a[1] ||
       st->session!=s || !st->running || st->draining || (st->still_pending && !s->metadata_still_trial) ||
       st->channel!=0 || st->pool_id!=2 || !st->trial_full_photo || !st->trial_yuv_photo ||
       st->focus_frames || st->settle_frames || st->hdr_camera.mode ||
       st->native_bracket.active || st->hdr_fixed_target || !st->active_fmt_desc ||
       access(NB_ARM,0)==0 || access(NH_ARM,0)==0 || access(HDR_ARM_FLAG,0)==0 ||
       !s->metadata_completed || s->metadata_fault || s->metadata_peer_sid ||
       ae->frame!=st->frame_count+1u)return NULL;
    if((a[2]==s->metadata_sid)==(a[3]==s->metadata_sid))return NULL;
    uint32_t peer=a[2]==s->metadata_sid?a[3]:a[2];
    if(!peer)return NULL;
    unsigned matches=0,idx=0;
    for(unsigned i=0;i<H6_NUM_SLOTS;i++)
        if(st->slots[i].sid==peer){++matches;idx=i;}
    if(matches!=1 || !st->slots[idx].in_isp || !st->slots[idx].pb ||
       !st->slots[idx].surf || s->tickets[idx].session!=s || s->tickets[idx].index!=idx)return NULL;
    s->metadata_peer_sid=peer;
    if(s->metadata_rolling) {
        if(s->metadata_rolling_last_frame && ae->frame!=s->metadata_rolling_last_frame+1u) {
            s->metadata_rolling_gap=true;
            h6log("[metadata-receive-v2.6] rolling-gap session=%u last=%u next=%u no_refill=1\n",
                  s->id,s->metadata_rolling_last_frame,ae->frame);
        }
        s->metadata_rolling_last_frame=ae->frame;
    }
    ++s->metadata_pairs;
    h6log("[metadata-receive-v2.6] peer-matched session=%u sample=%u slot=%u sid=%u fw_frame=%u host_before=%u route=normal\n",
          s->id,meta_current_sample(s),idx,peer,ae->frame,st->frame_count);
    return &s->tickets[idx];
}
static void meta_done(void *refcon,kern_return_t result,void **args,uint32_t count) {
    H6MetadataTicket *t=(H6MetadataTicket *)refcon;
    if(!t || !t->session)return;
    H6Session *s=t->session;
    if(!s->stream)return;
    H6Stream *st=s->stream;
    uint64_t entry_ns=trial_now_ns();
    pthread_mutex_lock(&st->lock);
    uint64_t locked_ns=trial_now_ns();
    bool live=s==st->session && st->running && !st->draining;
    /* The callback carries a distinct immutable ticket. Serialise use of
     * the ordinary worker's one active pair state. Never accept the second
     * return before the first pair has been processed and recycled. */
    if(s->metadata_duplex) {
        bool ticket=t->ordinal && t->ordinal<=meta_request_cap(s) && t->ordinal<=s->metadata_attempts &&
            t==&s->metadata_tickets[t->ordinal-1u] && t->surface && t->sid && t->alloc_size;
        if(!live || (ticket && t->ordinal<=s->metadata_pairs) || s->metadata_fault) {
            pthread_mutex_unlock(&st->lock);return;
        }
        if(!ticket || t->ordinal!=s->metadata_pairs+1u ||
           (t->ordinal>1u && (!s->metadata_duplex_overlap || !s->metadata_completed ||
            s->metadata_processed!=t->ordinal-1u || !s->metadata_peer_recycled))) {
            s->metadata_fault=true;
            h6log("[metadata-receive-v2.6] duplex-refused session=%u sample=%u pairs=%u processed=%u recycled=%u reason=order-or-recycle\n",
                  s->id,t->ordinal,s->metadata_pairs,s->metadata_processed,s->metadata_peer_recycled);
            pthread_mutex_unlock(&st->lock);return;
        }
        s->metadata_surface=t->surface;s->metadata_sid=t->sid;s->metadata_alloc_size=t->alloc_size;
        s->metadata_active_ordinal=t->ordinal;s->metadata_completed=false;
        s->metadata_peer_sid=0;s->metadata_peer_recycled=false;s->metadata_peer_recycle_attempted=false;
    }
    bool current=t->ordinal && t->ordinal<=meta_request_cap(s) &&
        t==&s->metadata_tickets[t->ordinal-1u] &&
        t->ordinal==meta_current_sample(s) && t->surface==s->metadata_surface &&
        t->sid==s->metadata_sid && t->alloc_size==s->metadata_alloc_size;
    bool match=current && meta_callback_matches(s,result,args,count);
    uint32_t a[4]={0};
    if(args && (count==3 || count==4))
        for(uint32_t i=0;i<count;i++)a[i]=(uint32_t)(uintptr_t)args[i];
    unsigned peers=0;
    if(count==4 && match && live) {
        uint32_t peer=a[2]==s->metadata_sid?a[3]:a[2];
        for(unsigned i=0;i<H6_NUM_SLOTS;i++)
            if(st->slots[i].sid && st->slots[i].sid==peer)++peers;
        /* Ownership remains unchanged until payload and frame identity
         * are validated below. */
    }
    h6log("[metadata-receive-v2.6] callback session=%u sample=%u live=%u rc=0x%08x argc=%u expected_sid=%u match=%u args=%08x,%08x,%08x,%08x image_peers=%u\n",
          s->id,t->ordinal,live,(unsigned)result,count,t->sid,match,a[0],a[1],a[2],a[3],peers);
    if(!match || !live) {
        /* Stale/duplicate tickets must not change the new attempt. */
        if(current && live && !s->metadata_completed)s->metadata_fault=true;
        pthread_mutex_unlock(&st->lock);return;
    }
    s->metadata_completed=true;
    IOSurfaceRef surf=s->metadata_surface;
    size_t actual=0;
    if(!meta_geometry(surf,&actual) || actual!=s->metadata_alloc_size ||
       p_IOSurfaceGetID(surf)!=s->metadata_sid) {
        s->metadata_fault=true;
        h6log("[metadata-receive-v2.6] read-refused geometry-changed\n");
        pthread_mutex_unlock(&st->lock);return;
    }
    if(p_IOSurfaceLock(surf,1,NULL)!=0) {
        s->metadata_fault=true;
        h6log("[metadata-receive-v2.6] read-refused lock-failed\n");
        pthread_mutex_unlock(&st->lock);return;
    }
    const uint8_t *base=p_IOSurfaceGetBaseAddress(surf);
    MetaAE ae={0};MetaISO iso={0};
    bool parsed=false,iso_valid=false;
    if(base) {
        unsigned changed=0,overrun=0;
        for(unsigned i=0;i<META_BYTES;i++)changed+=base[i]!=META_FILL;
        for(size_t i=META_BYTES;i<s->metadata_alloc_size;i++)overrun+=base[i]!=META_FILL;
        unsigned version=(unsigned)base[0]|((unsigned)base[1]<<8);
        h6log("[metadata-receive-v2.6] data session=%u frame=%u version=0x%04x changed=%u guard_changed=%u bytes=%u\n",
              s->id,st->frame_count,version,changed,overrun,META_BYTES);
        /* Do not expose image surfaces or uninitialized memory: this
         * allocation was filled before submitting and is metadata only.
         * Capture one complete bounded diagnostic payload. */
        parsed=changed && !overrun && meta_decode_ae(base,META_BYTES,&ae);
        if(parsed)h6log("[metadata-receive-v2.6] decoded session=%u sample=%u frame=%u section=0x%04x exposure_us=%u gain_a=%u gain_b=%u gain_c=%u\n",
                       s->id,t->ordinal,ae.frame,ae.section,ae.exposure_us,ae.gain_a,ae.gain_b,ae.gain_c);
        else h6log("[metadata-receive-v2.6] decode-refused session=%u\n",s->id);
        if(parsed && (s->metadata_gain || s->metadata_still_trial || s->metadata_sustain || s->metadata_rolling))
            iso_valid=meta_decode_iso(base,META_BYTES,&ae,&iso);
        if(parsed && s->metadata_gain && ae.section<=META_BYTES-40u &&
           meta_read32(base+0x20)>=ae.section+40u)
            h6log("[metadata-receive-v2.6] gain-raw session=%u sample=%u frame=%u extra_0a=%u extra_0c=%u extra_10=%u extra_14=%u extra_18=%u extra_1c=%u extra_20=%u extra_24=%u semantics=unverified\n",
                  s->id,t->ordinal,ae.frame,meta_read16(base+ae.section+0xa),
                  meta_read32(base+ae.section+0xc),meta_read32(base+ae.section+0x10),meta_read32(base+ae.section+0x14),
                  meta_read32(base+ae.section+0x18),meta_read32(base+ae.section+0x1c),meta_read32(base+ae.section+0x20),meta_read32(base+ae.section+0x24));
        static const char hex[]="0123456789abcdef";
        if(t->ordinal==1 && changed && !overrun)for(unsigned i=0;i<META_BYTES;i+=256) {
            char line[513];
            unsigned row=META_BYTES-i; if(row>256)row=256;
            for(unsigned j=0;j<row;j++) {
                uint8_t x=base[i+j];line[2*j]=hex[x>>4];line[2*j+1]=hex[x&15];
            }
            line[row*2]=0;
            h6log("[metadata-receive-v2.6] raw offset=%04x %s\n",i,line);
        }
    } else h6log("[metadata-receive-v2.6] read-refused null-base\n");
    kern_return_t unlock_rc=p_IOSurfaceUnlock(surf,1,NULL);
    /* Never use a decoder failure or unlock failure to infer ownership.
     * Keep the previous cold-close fallback on any ambiguity. */
    H6CallbackTicket *peer=(parsed && !unlock_rc)?meta_match_peer(s,a,count,&ae):NULL;
    if(!peer) {
        s->metadata_fault=true;
        h6log("[metadata-receive-v2.6] peer-not-released session=%u parsed=%u unlock_rc=0x%08x\n",
              s->id,parsed,(unsigned)unlock_rc);
        pthread_mutex_unlock(&st->lock);return;
    }
    if(s->metadata_gain || s->metadata_still_trial || s->metadata_sustain || s->metadata_rolling)
        h6log("[metadata-receive-v2.6] iso-pair session=%u frame=%u valid=%u base=%u dn_per_lux_sec=%u range_q8=%u analog_q8=%u isp_q8=%u sensor_q8=%u iso_milli=%u\n",
              s->id,ae.frame,iso_valid,iso.base_iso,iso.dn_per_lux_sec,iso.range_q8,
              ae.gain_a,ae.gain_b,ae.gain_c,(unsigned)(iso.iso*1000.0+0.5));
    /* Transfer the held stream lock directly to the ordinary worker. */
    uint32_t delivery_us=ae.exposure_us;
    if(s->metadata_still_trial) {
        bool select=meta_still_wait_active(st,trial_now_ns());
        s->metadata_still_wait=false;
        if(!select)delivery_us=0; /* Late return is an ordinary image, never an exposure for a later shutter. */
        h6log("[metadata-receive-v2.6] still-pair session=%u frame=%u selected=%u\n",s->id,ae.frame,select);
    }
    frame_done_locked(peer,0,entry_ns,locked_ns,ae.frame,delivery_us,
                      (iso_valid && (s->metadata_still_trial || s->metadata_sustain || (s->metadata_rolling && !s->metadata_gain)) && delivery_us)?iso.iso:0.0,(HdrGains){0});
}
/* Exact checked Poseidon image: opcode 0x011d dispatch at file+0x15550.
 * Reads an index at +0xc and copies 8 bytes from channel+0x298+index*8
 * to +0x10. Index zero only: no enumeration of unchecked indices.
 * These two words are parameters, NOT a per-frame measured ISO.
 * Run once before metadata DMA, while the caller holds the existing ISP lock. */
typedef struct { uint32_t reserved, opcode, channel, index, words[2]; } MetaISOQuery;
typedef char meta_iso_query_size_check[(sizeof(MetaISOQuery)==24)?1:-1];
static bool meta_read_iso_params(H6Session *s,H6Device *d) {
    MetaISOQuery q={0,0x011d,0,0,{0,0}};
    h6log("[metadata-receive-v2.6] iso-params-begin session=%u opcode=0x011d index=0 packet=24 no_dma=1\n",s->id);
    kern_return_t rc=isp_send_cmd(d->conn,&q,sizeof(q),"MetadataISOParamsGet");
    bool ok=!rc && q.opcode==0x011d && q.channel==0 && q.index==0;
    h6log("[metadata-receive-v2.6] iso-params-%s session=%u rc=0x%08x index=%u raw0=%u raw1=%u hex0=0x%08x hex1=0x%08x mode_calibration=1 iso_unchanged=1\n",
          ok?"observed":"refused",s->id,(unsigned)rc,q.index,q.words[0],q.words[1],q.words[0],q.words[1]);
    return ok;
}
static void metadata_receive_tick(H6Stream *st) {
    H6Session *s=st->session;H6Device *d=st->dev;
    if(!s || !d || s->metadata_probe_started || access(META_PROBE_ARM,0)==0)return;
    if(s->metadata_still_trial || (s->metadata_attempts>=meta_request_cap(s) && s->metadata_peer_recycled))return;
    bool still=s->metadata_still_intent && st->still_pending;
    if(still)s->metadata_still_intent=false; /* exactly one opportunity on the next valid frame */
    if(st->channel!=0 || !st->trial_full_photo ||
       !st->trial_yuv_photo || st->out_w!=4032 || st->out_h!=3024 ||
       st->out_pixfmt!=PIXFMT_420F || !st->running || st->draining ||
       !st->first_published || st->startup_good<4 || !st->ae_enabled || (st->ae_locked && !still) ||
       (still && (!st->still_queue || p_CMBufferQueueGetBufferCount(st->still_queue)!=0)) ||
       (st->still_pending && !still) || st->focus_frames || st->settle_frames ||
       st->hdr_camera.mode || st->native_bracket.active || st->hdr_fixed_target ||
       access(AE_COMPARE_ARM,0)!=0 || access(NB_ARM,0)==0 || access(NH_ARM,0)==0 ||
       access(AE_READ_BIAS,0)==0 || access(AE_READ_PARAMS,0)==0 ||
       access(META_POOL_ARM,0)==0 || access(HDR_ARM_FLAG,0)==0) {
        if(s->metadata_batch_armed)s->metadata_fault=true;
        if(still)h6log("[metadata-receive-v2.6] still-fallback session=%u reason=ineligible-frame\n",s->id);
        return;
    }
    bool alloc=false,overlap=false;
    if(s->metadata_batch_armed) {
        if(s->metadata_duplex) {
            bool bootstrap=s->metadata_attempts==1u && !s->metadata_pairs && !s->metadata_completed;
            bool refill=s->metadata_rolling && s->metadata_pairs && s->metadata_duplex_overlap &&
                !s->metadata_rolling_gap && s->metadata_completed && s->metadata_peer_recycled &&
                s->metadata_attempts==s->metadata_pairs+1u &&
                s->metadata_processed==s->metadata_pairs && s->metadata_published==s->metadata_pairs &&
                s->metadata_exposure_verified==s->metadata_pairs &&
                st->frame_count==s->metadata_rolling_last_frame;
            overlap=(bootstrap||refill) && !s->metadata_fault &&
                st->frame_count-s->metadata_last_submit_frame==1u;
            if(!overlap)return;
        }
        if(s->metadata_fault || s->metadata_attempts>=meta_request_cap(s) ||
           (!overlap && (!s->metadata_completed || !s->metadata_peer_recycled ||
           s->metadata_pairs!=s->metadata_attempts || s->metadata_processed!=s->metadata_attempts ||
           st->frame_count-s->metadata_last_submit_frame<(s->metadata_tight?META_TIGHT_SPACING:s->metadata_dense?META_DENSE_SPACING:30u))) ||
           access(META_ALLOC_ARM,0)==0 || access(META_RECEIVE_ARM,0)==0 || access(META_DENSE_ARM,0)==0 || access(META_TIGHT_ARM,0)==0 || access(META_SUSTAIN_ARM,0)==0 || access(META_DUPLEX_ARM,0)==0 || access(META_ROLLING_ARM,0)==0 || access(META_GAIN_ARM,0)==0)return;
        if(pthread_mutex_trylock(&d->isp_lock)!=0)return;
    } else {
        if(d->metadata_receive_used)return;
        alloc=access(META_ALLOC_ARM,0)==0;
        bool receive=access(META_RECEIVE_ARM,0)==0;
        bool dense=access(META_DENSE_ARM,0)==0;
        bool tight=access(META_TIGHT_ARM,0)==0;
        bool sustain=access(META_SUSTAIN_ARM,0)==0;
        bool duplex=access(META_DUPLEX_ARM,0)==0;
        bool rolling=access(META_ROLLING_ARM,0)==0;
        bool gain=access(META_GAIN_ARM,0)==0;
        if((unsigned)alloc+(unsigned)receive+(unsigned)still+(unsigned)dense+(unsigned)tight+(unsigned)sustain+(unsigned)duplex+(unsigned)rolling+(unsigned)gain!=1u ||
           access(META_STILL_ARM,0)==0 || pthread_mutex_trylock(&d->isp_lock)!=0) {
            if(still)h6log("[metadata-receive-v2.6] still-fallback session=%u reason=conflict-or-busy\n",s->id);
            return;
        }
        d->metadata_receive_used=true;
        /* One explicit process-wide arm. No restart/rearm after failure. */
        if(!__sync_bool_compare_and_swap(&meta_process_attempted,0u,1u)) {
            pthread_mutex_unlock(&d->isp_lock);return;
        }
        if((receive || dense || tight || sustain || duplex || rolling || gain) && unlink(gain?META_GAIN_ARM:rolling?META_ROLLING_ARM:duplex?META_DUPLEX_ARM:sustain?META_SUSTAIN_ARM:tight?META_TIGHT_ARM:dense?META_DENSE_ARM:META_RECEIVE_ARM)!=0) {
            h6log("[metadata-receive-v2.6] receive-refused cannot-consume-arm\n");
            pthread_mutex_unlock(&d->isp_lock);return;
        }
        s->metadata_batch_armed=receive||dense||tight||sustain||duplex||rolling||gain;s->metadata_still_trial=still;s->metadata_dense=dense;
        s->metadata_tight=tight||sustain;s->metadata_sustain=sustain;s->metadata_duplex=duplex||rolling||gain;s->metadata_rolling=rolling||gain;s->metadata_gain=gain;
        if(rolling||gain)h6log("[metadata-receive-v2.6] rolling-start session=%u cap=%u max_outstanding=2 exact_only=1 after_recycle=1\n",s->id,meta_request_cap(s));
        if(duplex)h6log("[metadata-receive-v2.6] duplex-start session=%u cap=2 max_outstanding=2 exact_only=1\n",s->id);
        if(sustain)h6log("[metadata-receive-v2.6] sustain-start session=%u spacing=%u cap=%u after_recycle=1 exact_only=1 max_outstanding=1\n",s->id,META_TIGHT_SPACING,META_SUSTAIN_LIMIT);
        if(tight)h6log("[metadata-receive-v2.6] tight-start session=%u spacing=%u cap=%u after_recycle=1 exact_only=1\n",s->id,META_TIGHT_SPACING,META_BURST_LIMIT);
        if(dense)h6log("[metadata-receive-v2.6] dense-start session=%u spacing=%u cap=%u exact_only=1\n",s->id,META_DENSE_SPACING,META_BURST_LIMIT);
    }
    if(!meta_exposure_symbols()) {
        s->metadata_fault=true;
        h6log("[metadata-receive-v2.6] exposure-symbols-refused missing key or getter\n");
        goto out;
    }
    MetaPoolQuery q;
    memset(&q,0,sizeof(q));q.opcode=0x0116;q.count=15;
    kern_return_t rc=0;
    bool match=true;
    /* No additional catalogue command while the first DMA is pending:
     * the first submission validated this exact session and image pool. */
    if(!overlap) {
        rc=isp_send_cmd(d->conn,&q,sizeof(q),"MetaReceiveCatalogue");
        match=!rc && meta_catalogue_matches(&q,st->pool_id);
    } else match=st->pool_id==2;
    h6log("[metadata-receive-v2.6] catalogue rc=0x%08x count=%u match=%u session=%u mode=%s\n",
          (unsigned)rc,q.count,match,s->id,alloc?"allocation":still?"still":s->metadata_rolling?(overlap?"rolling-cached":"rolling"):s->metadata_duplex?(overlap?"duplex-cached":"duplex"):s->metadata_sustain?"sustain":s->metadata_tight?"tight":s->metadata_dense?"dense":"receive");
    if(!match){s->metadata_fault=true;goto out;}
    if(s->metadata_gain && !s->metadata_attempts && !overlap && !meta_read_iso_params(s,d)) {
        s->metadata_fault=true;goto out;
    }
    size_t size=0;
    IOSurfaceRef surf=meta_allocate(&size);
    if(!surf){s->metadata_fault=true;goto out;}
    if(alloc){
        h6log("[metadata-receive-v2.6] alloc-ok session=%u alloc=%u no_dma=1\n",s->id,(unsigned)size);
        p_CFRelease(surf);goto out;
    }
    /* A distinct surface and ticket for each submission, retained until
     * confirmed client close + notification runloop join. Never reuse a
     * metadata identity, retry an ambiguous submission, or exceed the cap. */
    uint32_t surface_id=p_IOSurfaceGetID(surf);
    for(unsigned i=0;i<s->metadata_attempts;i++)
        if(s->metadata_tickets[i].sid==surface_id) {
            s->metadata_fault=true;h6log("[metadata-receive-v2.6] submit-refused repeated-metadata-sid\n");
            p_CFRelease(surf);goto out;
        }
    for(unsigned i=0;i<H6_NUM_SLOTS;i++)
        if(st->slots[i].sid==surface_id) {
            s->metadata_fault=true;h6log("[metadata-receive-v2.6] submit-refused image-sid-collision\n");
            p_CFRelease(surf);goto out;
        }
    H6MetadataTicket *t=&s->metadata_tickets[s->metadata_attempts++];
    t->session=s;t->ordinal=s->metadata_attempts;t->surface=surf;t->sid=surface_id;t->alloc_size=size;
    struct H6ISPSendBufferArgs arg;
    memset(&arg,0,sizeof(arg));
    arg.callback=(uint64_t)(uintptr_t)meta_done;
    arg.refcon=(uint64_t)(uintptr_t)t;
    arg.surfaceID=surface_id;
    arg.width=META_WIDTH;arg.height=META_HEIGHT;arg.format=0;arg.channel=META_POOL;
    uint64_t async_ref[8]={0};
    if(!overlap) {
        s->metadata_surface=surf;s->metadata_sid=arg.surfaceID;s->metadata_alloc_size=size;
        s->metadata_active_ordinal=t->ordinal;
        s->metadata_submitted=true;s->metadata_completed=false;
        s->metadata_peer_sid=0;s->metadata_peer_recycled=false;s->metadata_peer_recycle_attempted=false;
    }
    s->metadata_last_submit_frame=st->frame_count;
    h6log("[metadata-receive-v2.6] submit-begin session=%u sample=%u pool=%u sid=%u alloc=%u host_frame=%u\n",
          s->id,t->ordinal,META_POOL,arg.surfaceID,(unsigned)size,st->frame_count);
    rc=p_IOConnectCallAsyncMethod(d->conn,5,d->wake_port,async_ref,8,NULL,0,&arg,sizeof(arg),
                                 NULL,NULL,NULL,NULL);
    if(rc)s->metadata_fault=true;
    if(overlap) {
        if(!rc)s->metadata_duplex_overlap=true;
        h6log("[metadata-receive-v2.6] duplex-overlap session=%u first_sid=%u second_sid=%u accepted=%u\n",
              s->id,s->metadata_tickets[t->ordinal-2u].sid,t->sid,rc==0);
        if(s->metadata_rolling)
            h6log("[metadata-receive-v2.6] rolling-refill session=%u sample=%u outstanding=%u host_frame=%u accepted=%u\n",
                  s->id,t->ordinal,s->metadata_attempts-s->metadata_pairs,st->frame_count,rc==0);
    }
    if(still && !rc) {
        s->metadata_still_started=trial_now_ns();
        s->metadata_still_wait=true;
    }
    h6log("[metadata-receive-v2.6] submit-result session=%u sample=%u rc=0x%08x retained=1 no_retry=1\n",
          s->id,t->ordinal,(unsigned)rc);
out:
    pthread_mutex_unlock(&d->isp_lock);
}
#endif
