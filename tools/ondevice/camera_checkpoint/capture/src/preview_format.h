/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Output buffer format attachments are not frame metadata. CoreMedia requires
 * the image buffer and its format description to agree on their common keys.
 * Restore only keys from the pristine consumer buffer, never the ISP buffer
 * or the independently verified per-frame sample metadata.
 */
#ifndef SKEUSE_PREVIEW_FORMAT_H
#define SKEUSE_PREVIEW_FORMAT_H
#define PREVIEW_FORMAT_LOG "[preview-format-v1]"
#define PREVIEW_INVALID_MEDIA_FORMAT (-12743)
static void preview_format_clear(H6Stream *st) {
    H6PreviewFormat *f=&st->preview_format;
    for(unsigned i=0;i<f->count;i++) {
        if(f->keys[i].key)p_CFRelease(f->keys[i].key);
        if(f->keys[i].value)p_CFRelease(f->keys[i].value);
    }
    memset(f,0,sizeof(*f));
}
static void preview_format_capture(H6Stream *st,CVPixelBufferRef pb) {
    preview_format_clear(st);
    H6PreviewFormat *f=&st->preview_format;
    if(!pb || !p_CMVideoFormatDescriptionGetExtensionKeysCommonWithImageBuffers ||
       !p_CVBufferGetAttachment || !p_CVBufferRemoveAttachment ||
       !p_CFArrayGetCount || !p_CFArrayGetValueAtIndex ||
       !p_CVPixelBufferGetWidth || !p_CVPixelBufferGetHeight || !p_CVPixelBufferGetPixelFormatType) {
        h6log(PREVIEW_FORMAT_LOG " canonical-unavailable\n");
        return;
    }
    CFArrayRef keys=p_CMVideoFormatDescriptionGetExtensionKeysCommonWithImageBuffers();
    CFIndex n=keys?p_CFArrayGetCount(keys):0;
    if(n<=0 || n>(CFIndex)PREVIEW_FORMAT_MAX_KEYS) {
        h6log(PREVIEW_FORMAT_LOG " canonical-key-count-invalid count=%ld\n",(long)n);
        return;
    }
    f->width=p_CVPixelBufferGetWidth(pb);
    f->height=p_CVPixelBufferGetHeight(pb);
    f->pixel_format=p_CVPixelBufferGetPixelFormatType(pb);
    if(!f->width || !f->height || f->pixel_format!=PIXFMT_420F ||
       (p_CMVideoFormatDescriptionMatchesImageBuffer &&
        !p_CMVideoFormatDescriptionMatchesImageBuffer(st->active_fmt_desc,pb))) {
        h6log(PREVIEW_FORMAT_LOG " canonical-geometry-or-format-invalid\n");
        return;
    }
    for(CFIndex i=0;i<n;i++) {
        CFStringRef key=p_CFArrayGetValueAtIndex(keys,i);
        if(!key) { preview_format_clear(st);return; }
        H6PreviewFormatKey *k=&f->keys[f->count++];
        k->key=p_CFRetain(key);
        CFTypeRef v=p_CVBufferGetAttachment(pb,key,&k->mode);
        if(v)k->value=p_CFRetain(v);
    }
    f->ready=true;
    h6log(PREVIEW_FORMAT_LOG " canonical-ready keys=%u dims=%lux%lu pixel=0x%08x\n",
        f->count,(unsigned long)f->width,(unsigned long)f->height,f->pixel_format);
}
static void preview_format_report(H6Stream *st,H6Session *s,const char *stage) {
    H6PreviewFormat *f=&st->preview_format;
    h6log(PREVIEW_FORMAT_LOG " %s session=%u ready=%u attempts=%u repaired=%u failed=%u slots=0x%02x\n",
          stage,s->id,(unsigned)f->ready,f->attempts,f->repaired,f->failed,f->seen_slots);
}
static OSStatus preview_create_sample(H6Stream *st,H6Session *s,H6BufferSlot *slot,
                                      CVPixelBufferRef pb,const CMSampleTimingInfo *timing,
                                      CMSampleBufferRef *out) {
    OSStatus rc=p_CMSampleBufferCreateForImageBuffer(NULL,pb,true,NULL,NULL,
                         st->active_fmt_desc,timing,out);
    if(rc!=PREVIEW_INVALID_MEDIA_FORMAT || !s || !s->ring_active)return rc;
    H6PreviewFormat *f=&st->preview_format;
    ++f->attempts;
    /* Error output must not be retained across retry. */
    if(*out){p_CFRelease(*out);*out=NULL;}
    unsigned index=slot?(unsigned)(slot-st->slots):H6_NUM_SLOTS;
    bool exclusive=slot && index<H6_NUM_SLOTS && pb==slot->bgra_pb &&
                   p_CFGetRetainCount(pb)==1;
    bool geometry=f->ready && p_CVPixelBufferGetWidth(pb)==f->width &&
        p_CVPixelBufferGetHeight(pb)==f->height && p_CVPixelBufferGetPixelFormatType(pb)==f->pixel_format;
    if(!exclusive || !geometry) {
        ++f->failed;
        if(f->failed<=8)h6log(PREVIEW_FORMAT_LOG " skipped session=%u frame=%u slot=%u exclusive=%u geometry=%u ready=%u rc=%d\n",
            s->id,st->frame_count,index,(unsigned)exclusive,(unsigned)geometry,(unsigned)f->ready,(int)rc);
        return rc;
    }
    unsigned changed=0;
    bool first=!(f->seen_slots&(1u<<index));
    f->seen_slots|=1u<<index;
    for(unsigned i=0;i<f->count;i++) {
        H6PreviewFormatKey *k=&f->keys[i];uint32_t mode=0;
        CFTypeRef v=p_CVBufferGetAttachment(pb,k->key,&mode);
        if(v==k->value && (!v || mode==k->mode))continue;
        if(v && k->value && mode==k->mode && p_CFEqual(v,k->value))continue;
        ++changed;
        if(first) {
            char name[96];
            if(p_CFStringGetCString && p_CFStringGetCString(k->key,name,sizeof(name),kCFStringEncodingUTF8))
                h6log(PREVIEW_FORMAT_LOG " attachment-reset session=%u frame=%u slot=%u key=%s\n",s->id,st->frame_count,index,name);
        }
        if(k->value)p_CVBufferSetAttachment(pb,k->key,k->value,k->mode);
        else p_CVBufferRemoveAttachment(pb,k->key);
    }
    /* Preserve the same stream format description. No fabricated format,
     * no DMA buffer mutation, and no retry on unrelated CoreMedia errors. */
    if(changed) {
        rc=p_CMSampleBufferCreateForImageBuffer(NULL,pb,true,NULL,NULL,
                            st->active_fmt_desc,timing,out);
    }
    if(rc==0 && *out)++f->repaired;
    else { if(*out){p_CFRelease(*out);*out=NULL;} ++f->failed; }
    if(first || (rc && f->failed<=8))h6log(PREVIEW_FORMAT_LOG " retry session=%u frame=%u slot=%u changed=%u rc=%d\n",
         s->id,st->frame_count,index,changed,(int)rc);
    return rc;
}
#endif
