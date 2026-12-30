/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Continuous pool-1 receiver. The stock receiver batches the initial pool
 * and resubmits returned surfaces. No metadata surface escapes this module.
 * All slot transitions occur under st->lock; only the verified return makes
 * a surface writable. Unknown ownership requires the cold-close boundary. */
#ifndef SKEUSE_METADATA_RING_H
#define SKEUSE_METADATA_RING_H
#define RING_LOG "[metadata-continuous-v1.6]"
/* Retain the prior marker for compatibility checks, not old scheduler logs. */
#define RING_PRIOR_LOG "[metadata-continuous-v1.4]"
static void meta_ring_done(void *,kern_return_t,void **,uint32_t);
static unsigned meta_ring_pending(H6Session *s) {
    unsigned n=0;
    if(s)for(unsigned i=0;i<META_RING_DEPTH;i++)n+=s->ring[i].pending;
    return n;
}
static void meta_ring_fault(H6Session *s,const char *reason) {
    if(!s->ring_fault)h6log(RING_LOG " fault session=%u reason=%s submitted=%u returned=%u pending=%u\n",
        s->id,reason,s->ring_submitted,s->ring_returned,meta_ring_pending(s));
    s->ring_fault=true;
}
static void meta_ring_report(H6Session *s,const char *stage) {
    if(!s || !s->ring_active)return;
    h6log(RING_LOG " %s session=%u allocated=%u submitted=%u returned=%u pending=%u pairs=%u missing=%u invalid=%u preview_verified=%u preview_published=%u still_published=%u paced=%u fault=%u fw_last=%u host_last=%u gap_events=%u fw_skipped=%u meta_only=%u meta_only_empty=%u unpaired_batches=%u unpaired_images=%u stale_cookie=%u hdr=%u hdr_stills=%u\n",
        stage,s->id,s->ring_allocated,s->ring_submitted,s->ring_returned,meta_ring_pending(s),
        s->ring_pairs,s->ring_missing,s->ring_invalid,s->ring_verified,s->ring_published,
        s->ring_stills,s->ring_paced,s->ring_fault,s->ring_last_fw,s->ring_last_host,s->ring_gap_events,s->ring_fw_skipped,
        s->ring_unpaired_meta,s->ring_unpaired_empty,s->ring_unpaired_batch,s->ring_unpaired_image,s->ring_stale_cookie,s->ring_hdr,s->ring_hdr_stills);
}
/* Warm switch eligibility: ALL metadata returns must be explicitly
 * accounted for. An ambiguous submission or any receiver fault prevents
 * reuse even if the image ring happens to be empty. Caller owns st->lock. */
static bool meta_ring_can_hold(const H6Session *s) {
    if(!s || !s->ring_active || s->ring_fault ||
       s->ring_allocated!=META_RING_DEPTH || !s->ring_submitted ||
       s->ring_returned!=s->ring_submitted)return false;
    for(unsigned i=0;i<META_RING_DEPTH;i++)
        if(s->ring[i].pending || !s->ring[i].surface || !s->ring[i].sid)return false;
    return true;
}
/* Release after confirmed cold close, or before ANY DMA submission.
 * A warm stop transfers already-returned surfaces to held_metadata instead.
 * Callback tickets remain alive until notification thread joins. */
static void meta_ring_release(H6Session *s) {
    if(!s)return;
    for(unsigned i=0;i<META_RING_DEPTH;i++) {
        H6RingSlot *r=&s->ring[i];
        if(r->surface)p_CFRelease(r->surface);
        r->surface=NULL;r->pending=false;
    }
}
static bool meta_ring_eligible(H6Stream *st) {
    return st->channel==0 && st->trial_full_photo && st->trial_yuv_photo &&
        st->out_w==4032 && st->out_h==3024 && st->out_pixfmt==PIXFMT_420F;
}
static bool meta_ring_no_conflicts(bool hdr) {
    if((!access(NB_ARM,0))!=hdr)return false;
    const char *flags[]={NH_ARM,HDR_ARM_FLAG,AE_READ_BIAS,AE_READ_PARAMS,META_POOL_ARM,
        META_ALLOC_ARM,META_RECEIVE_ARM,META_STILL_ARM,META_PROBE_ARM,META_DENSE_ARM,
        META_TIGHT_ARM,META_SUSTAIN_ARM,META_DUPLEX_ARM,META_ROLLING_ARM,META_GAIN_ARM};
    for(unsigned i=0;i<sizeof(flags)/sizeof(flags[0]);i++)if(!access(flags[i],0))return false;
    return true;
}
/* Caller holds stream + ISP lock at start. In the callback the stream lock
 * serializes against StopCamera and the normal image recycle path. */
static bool meta_ring_submit_free(H6Stream *st) {
    H6Session *s=st->session;
    if(!s || !s->ring_active || s->ring_fault || st->draining || !st->dev->conn)return false;
    struct H6ISPSendBufferArgs batch[META_RING_DEPTH];
    H6RingSlot *selected[META_RING_DEPTH];
    unsigned n=0;
    memset(batch,0,sizeof(batch));
    for(unsigned i=0;i<META_RING_DEPTH;i++) {
        H6RingSlot *r=&s->ring[i];
        if(r->pending)continue;
        size_t size=0;
        if(!meta_geometry(r->surface,&size) || size!=r->alloc_size ||
           p_IOSurfaceGetID(r->surface)!=r->sid || p_IOSurfaceLock(r->surface,0,NULL)) {
            meta_ring_fault(s,"refill-geometry-or-lock");return false;
        }
        void *base=p_IOSurfaceGetBaseAddress(r->surface);
        if(base)memset(base,META_FILL,size);
        kern_return_t urc=p_IOSurfaceUnlock(r->surface,0,NULL);
        if(!base || urc){meta_ring_fault(s,"refill-unlock");return false;}
        selected[n]=r;
        batch[n].callback=(uint64_t)(uintptr_t)meta_ring_done;
        /* No cookie reuse even after stream stop, until device teardown.
         * A completion from an earlier submission cannot requeue a surface
         * that is already back in DMA. */
        if(st->dev->ring_cookie_next==0xffffffffu){meta_ring_fault(s,"cookie-exhausted");return false;}
        r->cookie=++st->dev->ring_cookie_next;
        batch[n].refcon=(uint64_t)r->cookie;
        batch[n].surfaceID=r->sid;batch[n].width=META_WIDTH;batch[n].height=META_HEIGHT;
        batch[n].channel=META_POOL;
        ++n;
    }
    if(!n)return true;
    /* Failure may mean partial acceptance. Never retry this batch. */
    for(unsigned i=0;i<n;i++)selected[i]->pending=true;
    s->ring_submitted+=n;
    uint64_t refs[8]={0};
    kern_return_t rc=p_IOConnectCallAsyncMethod(st->dev->conn,5,st->dev->wake_port,
        refs,8,NULL,0,batch,n*sizeof(batch[0]),NULL,NULL,NULL,NULL);
    if(rc){meta_ring_fault(s,"submit-ambiguous");return false;}
    return true;
}
static bool meta_ring_start(H6Stream *st) {
    if(access(META_RING_ARM,0)!=0 || !meta_ring_eligible(st))return true;
    H6Session *s=st->session;
    /* HDR is allowed only by the dedicated explicit arm in addition to
     * the stock HDR capability. Legacy HDR and custom fusion are not
     * silently mixed with the continuous receiver. */
    bool hdr=!access(NB_ARM,0) && !access(META_HDR_ARM,0);
    if((!access(NB_ARM,0) && !hdr) || !access(HDR_ARM_FLAG,0)) {
        h6log(RING_LOG " bypass session=%u reason=hdr-mode\n",s->id);return true;
    }
    s->ring_active=true;s->ring_hdr=hdr;
    if(!st->dev->ring_context_ready || !meta_ring_no_conflicts(hdr) || !meta_exposure_symbols() ||
       !p_kFigCaptureStreamMetadata_ISOSpeedRating || !*p_kFigCaptureStreamMetadata_ISOSpeedRating) {
        meta_ring_fault(s,"conflicting-mode-or-symbols");return false;
    }
    MetaPoolQuery q={0};q.opcode=0x0116;q.count=15;
    if(isp_send_cmd(st->dev->conn,&q,sizeof(q),"ContinuousMetadataCatalogue") ||
       !meta_catalogue_matches(&q,st->pool_id)) {
        meta_ring_fault(s,"catalogue");return false;
    }
    for(unsigned i=0;i<META_RING_DEPTH;i++) {
        H6RingSlot *r=&s->ring[i];
        r->session=s;r->index=i;r->surface=meta_allocate(&r->alloc_size);
        if(!r->surface){meta_ring_fault(s,"allocate");return false;}
        ++s->ring_allocated;r->sid=p_IOSurfaceGetID(r->surface);
        for(unsigned j=0;j<i;j++)if(s->ring[j].sid==r->sid) {
            meta_ring_fault(s,"duplicate-metadata-id");return false;
        }
        for(unsigned j=0;j<H6_NUM_SLOTS;j++)if(st->slots[j].sid==r->sid) {
            meta_ring_fault(s,"image-id-collision");return false;
        }
    }
    (void)__sync_lock_test_and_set(&st->dev->ring_callback_session,s);
    bool ok=meta_ring_submit_free(st);
    h6log(RING_LOG " lifecycle base=" RING_PRIOR_LOG " session=%u\n",s->id);
    meta_ring_report(s,"start");
    return ok;
}
/* Both possible callback refcons route here. IDs are authoritative; the
 * originating ticket must also be one of the returned IDs. A count-three
 * return is ownership only, never a verified image/metadata pair. */
static void meta_ring_return_locked(H6Session *s,uint32_t origin,bool cookie_verified,kern_return_t result,
        void **args,uint32_t count,uint64_t entry,uint64_t locked) {
    H6Stream *st=s->stream;
    if(st->session!=s || !s->ring_active){pthread_mutex_unlock(&st->lock);return;}
    H6RingSlot *meta[META_RING_DEPTH]={0};
    H6CallbackTicket *images[H6_NUM_SLOTS]={0};
    unsigned mn=0,in=0;bool origin_seen=false;
    bool live=st->running && !st->draining;
    if(result || !args || count<3 || count>2+META_RING_DEPTH+H6_NUM_SLOTS || args[0] || args[1]) {
        if(live)meta_ring_fault(s,"callback-envelope");
        pthread_mutex_unlock(&st->lock);return;
    }
    for(unsigned a=2;a<count;a++) {
        uint32_t sid=(uint32_t)(uintptr_t)args[a];unsigned matches=0;
        if(!sid){if(live)meta_ring_fault(s,"zero-return-id");goto reject;}
        for(unsigned j=2;j<a;j++)if(args[j]==args[a]) {
            if(live)meta_ring_fault(s,"duplicate-return-id");
            goto reject;
        }
        if(sid==origin)origin_seen=true;
        for(unsigned i=0;i<META_RING_DEPTH;i++)if(s->ring[i].sid==sid && s->ring[i].pending) {
            if(mn>=META_RING_DEPTH)goto reject;
            meta[mn++]=&s->ring[i];++matches;
        }
        for(unsigned i=0;i<H6_NUM_SLOTS;i++)if(st->slots[i].sid==sid && st->slots[i].in_isp &&
                st->slots[i].pb && st->slots[i].surf) {
            if(in>=H6_NUM_SLOTS)goto reject;
            images[in++]=&s->tickets[i];++matches;
        }
        if(matches!=1){if(live)meta_ring_fault(s,"unowned-return-id");goto reject;}
    }
    if(!origin_seen){if(live)meta_ring_fault(s,"origin-not-returned");goto reject;}
    if(!live) {
        for(unsigned i=0;i<mn;i++){meta[i]->pending=false;++s->ring_returned;}
        for(unsigned i=0;i<in;i++)st->slots[images[i]->index].in_isp=0;
        pthread_mutex_unlock(&st->lock);return;
    }
    if(s->ring_fault){pthread_mutex_unlock(&st->lock);return;}
    if(mn==0 && in==1) {
        ++s->ring_missing;
        if(s->ring_missing<=8 || s->ring_missing%120==0)meta_ring_report(s,"missing-image-metadata");
        frame_done_locked(images[0],0,entry,locked,0,0,0.0,(HdrGains){0});return;
    }
    if(mn!=1 || in!=1) {
        /* Stock FrameDone returns registered IDs even when there is no
         * corresponding image. Ownership and metadata availability are
         * independent. A metadata-only callback must carry its current
         * submission cookie. In an ambiguous multi-return batch, do not
         * infer pairs from array order. Retire each explicitly returned ID
         * and discard all unpaired image data. */
        if(!in && !cookie_verified){meta_ring_fault(s,"metadata-return-without-cookie");goto reject;}
        for(unsigned i=0;i<mn;i++) {
            H6RingSlot *r=meta[i];size_t size=0;
            if(!meta_geometry(r->surface,&size) || size!=r->alloc_size ||
               p_IOSurfaceGetID(r->surface)!=r->sid || p_IOSurfaceLock(r->surface,1,NULL)){
                meta_ring_fault(s,"unpaired-read-geometry-or-lock");goto reject;
            }
            const uint8_t *base=p_IOSurfaceGetBaseAddress(r->surface);
            bool guard=base!=NULL,empty=base!=NULL;
            if(base) {
                for(size_t j=META_BYTES;j<size;j++)if(base[j]!=META_FILL){guard=false;break;}
                for(size_t j=0;j<META_BYTES;j++)if(base[j]!=META_FILL){empty=false;break;}
            }
            kern_return_t urc=p_IOSurfaceUnlock(r->surface,1,NULL);
            if(urc || !guard){meta_ring_fault(s,"unpaired-read-unlock-or-guard");goto reject;}
            if(empty)++s->ring_unpaired_empty;
        }
        for(unsigned i=0;i<mn;i++) {
            meta[i]->pending=false;++s->ring_returned;++s->ring_unpaired_meta;
        }
        for(unsigned i=0;i<in;i++) {
            st->slots[images[i]->index].in_isp=0;++s->ring_unpaired_image;++s->ring_missing;
        }
        if(count>4)++s->ring_unpaired_batch;
        if(s->ring_unpaired_meta<=12 || s->ring_unpaired_meta%120u==0)
            h6log(RING_LOG " unpaired-return session=%u metadata=%u images=%u argc=%u empty_total=%u cookie=%u continuing=1\n",
                s->id,mn,in,count,s->ring_unpaired_empty,cookie_verified);
        if(meta_ring_submit_free(st))recycle_free_slots_locked(st);
        pthread_mutex_unlock(&st->lock);return;
    }
    H6RingSlot *r=meta[0];
    H6CallbackTicket *peer=images[0];
    size_t size=0;
    if(!meta_geometry(r->surface,&size) || size!=r->alloc_size ||
       p_IOSurfaceGetID(r->surface)!=r->sid || p_IOSurfaceLock(r->surface,1,NULL)) {
        meta_ring_fault(s,"read-geometry-or-lock");goto reject;
    }
    const uint8_t *b=p_IOSurfaceGetBaseAddress(r->surface);
    MetaAE ae={0};MetaISO iso={0};
    bool guard=b!=NULL;
    if(b)for(size_t i=META_BYTES;i<size;i++)if(b[i]!=META_FILL){guard=false;break;}
    bool valid=guard && meta_decode_ae(b,META_BYTES,&ae);
    bool iso_valid=valid && meta_decode_iso(b,META_BYTES,&ae,&iso);
    kern_return_t urc=p_IOSurfaceUnlock(r->surface,1,NULL);
    if(urc || !guard){meta_ring_fault(s,"read-unlock-or-guard");goto reject;}
    /* The kernel completion identifies the two buffers that belong to
     * this image. Firmware frame IDs track sensor frames, not the number
     * of callbacks received by userspace. Real device traces show valid
     * forward skips (343->344 expected/actual, etc.) with no intervening
     * image-only event. Require fresh, strictly increasing IDs both per
     * surface and per session, but do NOT compare to the host counter.
     * The sentinel/guard and ownership checks above still apply. */
    if(!valid || ae.frame<=r->last_frame || (s->ring_last_fw && ae.frame<=s->ring_last_fw)) {
        ++s->ring_invalid;
        h6log(RING_LOG " invalid session=%u host_next=%u actual=%u last_fw=%u last_slot=%u valid=%u\n",
            s->id,st->frame_count+1u,ae.frame,s->ring_last_fw,r->last_frame,valid);
        if(!cookie_verified){meta_ring_fault(s,"invalid-payload-or-nonmonotonic-sequence");goto reject;}
        r->pending=false;++s->ring_returned;
        if(!meta_ring_submit_free(st)){pthread_mutex_unlock(&st->lock);return;}
        frame_done_locked(peer,0,entry,locked,0,0,0.0,(HdrGains){0});return;
    }
    if(s->ring_last_fw && ae.frame-s->ring_last_fw>1u) {
        unsigned skipped=ae.frame-s->ring_last_fw-1u;
        ++s->ring_gap_events;s->ring_fw_skipped+=skipped;
        if(s->ring_gap_events<=12 || s->ring_gap_events%120u==0)
            h6log(RING_LOG " forward-gap session=%u last_fw=%u next_fw=%u skipped=%u host_delta=%u continuing=1\n",
                  s->id,s->ring_last_fw,ae.frame,skipped,st->frame_count+1u-s->ring_last_host);
    }
    s->ring_last_fw=ae.frame;s->ring_last_host=st->frame_count+1u;
    r->pending=false;r->last_frame=ae.frame;
    ++s->ring_returned;
    if(iso_valid)++s->ring_pairs;else ++s->ring_invalid;
    /* Refill before any preview copying, focus commands, queue propagation
     * or still processing. No payload pointer is retained. */
    if(!meta_ring_submit_free(st)){pthread_mutex_unlock(&st->lock);return;}
    frame_done_locked(peer,0,entry,locked,iso_valid?ae.frame:0,iso_valid?ae.exposure_us:0,iso_valid?iso.iso:0.0,
        iso_valid?hdr_gains_from_ae(ae.gain_a,ae.gain_b,ae.gain_c):(HdrGains){0});return;
reject:
    pthread_mutex_unlock(&st->lock);
}
static void meta_ring_done(void *refcon,kern_return_t result,void **args,uint32_t count) {
    if(meta_ring_tls_state!=2u)return;
    H6Device *dev=pthread_getspecific(meta_ring_tls_key);
    if(!dev)return;
    H6Session *s=__sync_val_compare_and_swap(&dev->ring_callback_session,NULL,NULL);
    if(!s || !s->stream)return;
    H6Stream *st=s->stream;
    uint64_t entry=trial_now_ns();
    pthread_mutex_lock(&st->lock);
    if(st->session!=s){pthread_mutex_unlock(&st->lock);return;}
    uint32_t cookie=(uint32_t)(uintptr_t)refcon;
    for(unsigned i=0;i<META_RING_DEPTH;i++)if(s->ring[i].cookie==cookie && cookie && s->ring[i].pending){
        meta_ring_return_locked(s,s->ring[i].sid,true,result,args,count,entry,trial_now_ns());
        return;
    }
    ++s->ring_stale_cookie;
    if(s->ring_stale_cookie<=8 || s->ring_stale_cookie%120u==0)
        h6log(RING_LOG " stale-cookie session=%u cookie=%u ignored=1\n",s->id,cookie);
    pthread_mutex_unlock(&st->lock);
}
#endif
