/* GPL-2.0-or-later. Native HDR-only still delivery. Never expose a preview
 * or ISP DMA surface to the still queue. Use a fresh format description
 * from the actual still pixel buffer, after setting color attachments.
 * Caller holds H6Stream.lock and the source ISP slot is not yet recycled.
 * No permanent allocations or changes to the native bracket timing. */
#ifndef SKEUSE_NATIVE_STILL_ISOLATE_H
#define SKEUSE_NATIVE_STILL_ISOLATE_H

static OSStatus nb_deliver_isolated(H6Stream *st, H6BufferSlot *slot,
                                   const CMSampleTimingInfo *timing,
                                   CFMutableDictionaryRef meta,H6Session *session,
                                   uint32_t fw_frame,uint32_t exposure_us,double iso,HdrGains gains) {
    NativeBracket *b=&st->native_bracket;
    CFMutableDictionaryRef attrs=NULL, props=NULL;
    CVPixelBufferRef pb=NULL;
    IOSurfaceRef surf=NULL;
    CMVideoFormatDescriptionRef desc=NULL;
    CMSampleBufferRef sample=NULL;
    const char *stage="attributes";
    OSStatus rc=kFigBaseObjectError_AllocationFailed;
    uint64_t start=trial_now_ns();
    uint32_t sid=0;
    int cached_match=-1, fresh_match=-1;
    if(b->measured && (!session || !session->ring_active || !session->ring_hdr ||
       session->ring_fault || session->ring_last_fw!=fw_frame || !fw_frame ||
       !exposure_us || !(iso>=1.0 && iso<=128000.0) || !meta || !hdr_gains_valid(gains))) {
        stage="unverified-frame";rc=kFigBaseObjectError_InvalidParameter;goto done;
    }
    attrs=dict_create();
    props=dict_create();
    if(!attrs||!props)goto done;
    dict_set_i32(attrs,*p_kCVPixelBufferWidthKey,HDR_W);
    dict_set_i32(attrs,*p_kCVPixelBufferHeightKey,HDR_H);
    dict_set_i32(attrs,*p_kCVPixelBufferPixelFormatTypeKey,PIXFMT_420F);
    dict_set_i32(attrs,*p_kCVPixelBufferBytesPerRowAlignmentKey,64);
    p_CFDictionarySetValue(attrs,*p_kCVPixelBufferIOSurfacePropertiesKey,props);

    stage="allocate";
    rc=p_CVPixelBufferCreate(NULL,HDR_W,HDR_H,PIXFMT_420F,attrs,&pb);
    if(rc||!pb){if(!rc)rc=kFigBaseObjectError_AllocationFailed;goto done;}
    stage="surface";
    surf=p_CVPixelBufferGetIOSurface(pb);
    if(!surf||surf==slot->surf){rc=kFigBaseObjectError_InvalidParameter;goto done;}
    sid=p_IOSurfaceGetID(surf);
    if(!sid||sid==p_IOSurfaceGetID(slot->surf)){
        rc=kFigBaseObjectError_InvalidParameter;goto done;
    }
    /* Verify geometry/type when legacy CoreVideo exports those getters. */
    stage="geometry";
    if((p_CVPixelBufferGetWidth&&p_CVPixelBufferGetWidth(pb)!=HDR_W)||
       (p_CVPixelBufferGetHeight&&p_CVPixelBufferGetHeight(pb)!=HDR_H)||
       (p_CVPixelBufferGetPixelFormatType&&p_CVPixelBufferGetPixelFormatType(pb)!=PIXFMT_420F)){
        rc=kFigBaseObjectError_InvalidParameter;goto done;
    }
    /* Preserve the established native 12MP 420f color attachments. */
    if(p_kCVImageBufferYCbCrMatrixKey && p_kCVImageBufferYCbCrMatrix_ITU_R_709_2 &&
       *p_kCVImageBufferYCbCrMatrixKey && *p_kCVImageBufferYCbCrMatrix_ITU_R_709_2)
        p_CVBufferSetAttachment(pb,*p_kCVImageBufferYCbCrMatrixKey,
            *p_kCVImageBufferYCbCrMatrix_ITU_R_709_2,kCVAttachmentMode_ShouldPropagate);
    if(p_kCVImageBufferColorPrimariesKey && p_kCVImageBufferColorPrimaries_ITU_R_709_2 &&
       *p_kCVImageBufferColorPrimariesKey && *p_kCVImageBufferColorPrimaries_ITU_R_709_2)
        p_CVBufferSetAttachment(pb,*p_kCVImageBufferColorPrimariesKey,
            *p_kCVImageBufferColorPrimaries_ITU_R_709_2,kCVAttachmentMode_ShouldPropagate);
    if(p_kCVImageBufferTransferFunctionKey && p_kCVImageBufferTransferFunction_ITU_R_709_2 &&
       *p_kCVImageBufferTransferFunctionKey && *p_kCVImageBufferTransferFunction_ITU_R_709_2)
        p_CVBufferSetAttachment(pb,*p_kCVImageBufferTransferFunctionKey,
            *p_kCVImageBufferTransferFunction_ITU_R_709_2,kCVAttachmentMode_ShouldPropagate);

    stage="copy";
    if(!trial_copy_nv12(slot->surf,surf,HDR_W,HDR_H,rear_needs_rotate180())){
        rc=kFigBaseObjectError_InvalidParameter;goto done;
    }
    stage="format-description";
    rc=p_CMVideoFormatDescriptionCreateForImageBuffer(NULL,pb,&desc);
    if(rc||!desc){if(!rc)rc=kFigBaseObjectError_AllocationFailed;goto done;}
    /* Optional diagnostic only. Never use the cached preview description
     * for an HDR still or change policy based on this optional function. */
    if(p_CMVideoFormatDescriptionMatchesImageBuffer){
        if(st->active_fmt_desc)
            cached_match=p_CMVideoFormatDescriptionMatchesImageBuffer(st->active_fmt_desc,pb)?1:0;
        fresh_match=p_CMVideoFormatDescriptionMatchesImageBuffer(desc,pb)?1:0;
    }
    nh_log("[native-bracket-v1] still-create seq=%u step=%u role=%s requested_ev=%d target=%u frame=%u metadata=%s",
        b->serial,b->step,b->step==0?"reference":"bracket",nb_ev(b->step),b->targets[b->step],st->frame_count,
        b->measured?"matched-measured":"legacy-uncalibrated");
    stage="sample-create";
    rc=p_CMSampleBufferCreateForImageBuffer(NULL,pb,true,NULL,NULL,desc,timing,&sample);
    if(rc||!sample){if(!rc)rc=kFigBaseObjectError_AllocationFailed;goto done;}
    if(b->measured) {
        stage="bracket-role-write";
        if(!nb_role_write(meta,b->step)) {
            rc=kFigBaseObjectError_InvalidParameter;goto done;
        }
        stage="gain-write";
        if(!nb_gain_write(meta,gains)) {
            rc=kFigBaseObjectError_InvalidParameter;goto done;
        }
        stage="metadata-verify";
        if(!meta_attach_exposure_kind(session,sample,meta,fw_frame,exposure_us,false,iso)) {
            rc=kFigBaseObjectError_InvalidParameter;goto done;
        }
        stage="bracket-role-verify";
        if(!nb_role_verify(sample,b->step)) {
            rc=kFigBaseObjectError_InvalidParameter;goto done;
        }
        stage="gain-verify";
        if(!nb_gain_verify(sample,gains)) {
            rc=kFigBaseObjectError_InvalidParameter;goto done;
        }
        h6log("[native-hdr-gains-v1] session=%u seq=%u step=%u fw_frame=%u agc_q8=%u sensor_q8=%u isp_q8=%u verified=1\n",
              session->id,b->serial,b->step,fw_frame,(unsigned)gains.agc,(unsigned)gains.sensor,(unsigned)gains.isp);
        h6log("[native-hdr-roles-v1] session=%u seq=%u step=%u pre=%u index=%u index_present=%u verified=1\n",
              session->id,b->serial,b->step,b->step==0,b->step,b->step!=0);
    } else if(meta&&p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary)
        p_CMSetAttachment(sample,*p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary,
                         meta,kCMAttachmentMode_ShouldPropagate);

    nh_log("[nativehdr-v2] still-sample ch=%u frame=%u dims=%ux%u format=0x%08x pts=%lld/%d realExposureMetadata=%u metadataAttachmentAvailable=%d",
        st->channel,st->frame_count,HDR_W,HDR_H,PIXFMT_420F,
        (long long)timing->presentationTimeStamp.value,(int)timing->presentationTimeStamp.timescale,
        b->measured,!!(meta&&p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary));
    if(!access(NH_ARM,0)){
        unsigned budget=128;
        nh_dump_tree(meta,"still-metadata","Metadata",0,&budget,0);
    }

    stage="queue-enqueue";
    CFIndex before=p_CMBufferQueueGetBufferCount(st->still_queue);
    rc=p_CMBufferQueueEnqueue(st->still_queue,sample);
    st->nh_last_still_frame=st->frame_count;
    nh_log("[nativehdr-v2] still-queue ch=%u frame=%u before=%ld after=%ld rc=%d",
        st->channel,st->frame_count,(long)before,(long)p_CMBufferQueueGetBufferCount(st->still_queue),(int)rc);
    nh_log("still-enqueue ch=%u still=%u frame=%u rc=%d",
        st->channel,st->still_count,st->frame_count,(int)rc);
    if(!rc) {
        stage="complete";
        if(b->measured)h6log("[metadata-hdr-v1] published session=%u seq=%u step=%u role=%s requested_ev=%d target=%u host_frame=%u fw_frame=%u exposure_us=%u iso_milli=%u verified=1\n",
            session->id,b->serial,b->step,b->step==0?"reference":"bracket",nb_ev(b->step),b->targets[b->step],
            st->frame_count,fw_frame,exposure_us,(unsigned)(iso*1000.0+0.5));
    }

done:
    nh_log("[native-still-isolate-v1] seq=%u step=%u frame=%u stage=%s rc=%d isp_sid=%u still_sid=%u cached_match=%d fresh_match=%d elapsed_us=%llu",
        b->serial,b->step,st->frame_count,stage,(int)rc,slot->sid,sid,cached_match,fresh_match,
        (unsigned long long)((trial_now_ns()-start)/1000));
    if(rc)h6log("[native-still-isolate-v1] still failure seq=%u step=%u stage=%s rc=%d\n",b->serial,b->step,stage,(int)rc);
    /* The sample owns the description and image; a successful queue
     * enqueue retains the sample. Local references are always released. */
    if(sample)p_CFRelease(sample);
    if(desc)p_CFRelease(desc);
    if(pb)p_CFRelease(pb);
    if(props)p_CFRelease(props);
    if(attrs)p_CFRelease(attrs);
    return rc;
}
#endif
