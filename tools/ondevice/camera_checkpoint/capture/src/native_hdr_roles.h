/* SPDX-License-Identifier: GPL-2.0-or-later
 * Native HDR role metadata, in the same per-still dictionary as exposure.
 * Stock A9 H6ISP GenerateAndAttachCoreMediaMetaDataDictionary writes
 * PreBracketingFrame as a CFNumber integer, and when bracket capture is
 * active writes BracketedCaptureSequenceNumber as firmware index + 1.
 * Reference has pre=1 and no bracket index; bracket inputs have pre=0
 * and indices 1..3 in the order requested by the legacy consumer.
 * This is a compatibility trial: actual iOS 6 fusion remains to be verified.
 */
#ifndef SKEUSE_NATIVE_HDR_ROLES_H
#define SKEUSE_NATIVE_HDR_ROLES_H
static bool nb_role_symbols(void) {
    return meta_exposure_symbols() &&
        p_kFigCaptureStreamMetadata_PreBracketingFrame &&
        *p_kFigCaptureStreamMetadata_PreBracketingFrame &&
        p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber &&
        *p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber &&
        p_CFGetTypeID(*p_kFigCaptureStreamMetadata_PreBracketingFrame)==p_CFStringGetTypeID() &&
        p_CFGetTypeID(*p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber)==p_CFStringGetTypeID() &&
        !p_CFEqual(*p_kFigCaptureStreamMetadata_PreBracketingFrame,
                   *p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber);
}
static bool nb_role_number(CFTypeRef v,int32_t want) {
    int32_t actual=-1;
    return v && p_CFGetTypeID(v)==p_CFNumberGetTypeID() &&
        p_CFNumberGetValue(v,kCFNumberSInt32Type,&actual) && actual==want;
}
static bool nb_role_values(CFTypeRef dict,unsigned step) {
    if(step>3 || !dict || !nb_role_symbols() ||
       p_CFGetTypeID(dict)!=p_CFDictionaryGetTypeID())return false;
    CFTypeRef pre=p_CFDictionaryGetValue(dict,*p_kFigCaptureStreamMetadata_PreBracketingFrame);
    CFTypeRef seq=p_CFDictionaryGetValue(dict,*p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber);
    return nb_role_number(pre,step==0?1:0) && (step==0?!seq:nb_role_number(seq,(int32_t)step));
}
static bool nb_role_write(CFMutableDictionaryRef dict,unsigned step) {
    if(step>3 || !dict || !nb_role_symbols() ||
       p_CFGetTypeID(dict)!=p_CFDictionaryGetTypeID())return false;
    CFStringRef pre_key=*p_kFigCaptureStreamMetadata_PreBracketingFrame;
    CFStringRef seq_key=*p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber;
    /* A fresh still dictionary must not already contain bracket markers. */
    if(p_CFDictionaryGetValue(dict,pre_key)||p_CFDictionaryGetValue(dict,seq_key))return false;
    int32_t pre=step==0?1:0,seq=(int32_t)step;
    CFNumberRef n=p_CFNumberCreate(NULL,kCFNumberSInt32Type,&pre);
    if(!n)return false;
    p_CFDictionarySetValue(dict,pre_key,n);p_CFRelease(n);
    if(step!=0) {
        n=p_CFNumberCreate(NULL,kCFNumberSInt32Type,&seq);
        if(!n)return false;
        p_CFDictionarySetValue(dict,seq_key,n);p_CFRelease(n);
    }
    return nb_role_values(dict,step);
}
static bool nb_role_verify(CMSampleBufferRef sample,unsigned step) {
    if(!sample||!nb_role_symbols())return false;
    uint32_t mode=0xffffffffu;
    CFTypeRef dict=p_CMGetAttachment(sample,*p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary,&mode);
    return mode==kCMAttachmentMode_ShouldPropagate && nb_role_values(dict,step);
}
#endif
