/* SPDX-License-Identifier: GPL-2.0-or-later
 * Write the three native raw integer gain keys only into a fresh measured
 * bracket still dictionary. No preview/ordinary-photo changes.
 */
#ifndef SKEUSE_NATIVE_HDR_GAINS_H
#define SKEUSE_NATIVE_HDR_GAINS_H
static bool nb_gain_symbols(void) {
    if(!meta_exposure_symbols() || !p_CFStringGetTypeID || !p_CFEqual ||
       !p_kFigCaptureStreamMetadata_AGC || !p_kFigCaptureStreamMetadata_sensorDGain ||
       !p_kFigCaptureStreamMetadata_ispDGain)return false;
    CFStringRef keys[]={*p_kFigCaptureStreamMetadata_AGC,
        *p_kFigCaptureStreamMetadata_sensorDGain,*p_kFigCaptureStreamMetadata_ispDGain};
    for(unsigned i=0;i<3;i++) {
        if(!keys[i] || p_CFGetTypeID(keys[i])!=p_CFStringGetTypeID())return false;
        for(unsigned j=0;j<i;j++)if(p_CFEqual(keys[i],keys[j]))return false;
    }
    return true;
}
static bool nb_gain_values(CFTypeRef dict,HdrGains g) {
    if(!dict || !hdr_gains_valid(g) || !nb_gain_symbols() ||
       p_CFGetTypeID(dict)!=p_CFDictionaryGetTypeID())return false;
    CFStringRef keys[]={*p_kFigCaptureStreamMetadata_AGC,
        *p_kFigCaptureStreamMetadata_sensorDGain,*p_kFigCaptureStreamMetadata_ispDGain};
    int32_t values[]={g.agc,g.sensor,g.isp};
    for(unsigned i=0;i<3;i++)
        if(!nb_role_number(p_CFDictionaryGetValue(dict,keys[i]),values[i]))return false;
    return true;
}
static bool nb_gain_write(CFMutableDictionaryRef dict,HdrGains g) {
    if(!dict || !hdr_gains_valid(g) || !nb_gain_symbols() ||
       p_CFGetTypeID(dict)!=p_CFDictionaryGetTypeID())return false;
    CFStringRef keys[]={*p_kFigCaptureStreamMetadata_AGC,
        *p_kFigCaptureStreamMetadata_sensorDGain,*p_kFigCaptureStreamMetadata_ispDGain};
    int32_t values[]={g.agc,g.sensor,g.isp};
    for(unsigned i=0;i<3;i++)if(p_CFDictionaryGetValue(dict,keys[i]))return false;
    for(unsigned i=0;i<3;i++) {
        CFNumberRef n=p_CFNumberCreate(NULL,kCFNumberSInt32Type,&values[i]);
        if(!n)return false;
        p_CFDictionarySetValue(dict,keys[i],n);p_CFRelease(n);
    }
    return nb_gain_values(dict,g);
}
static bool nb_gain_verify(CMSampleBufferRef sample,HdrGains g) {
    if(!sample || !nb_gain_symbols())return false;
    uint32_t mode=0xffffffffu;
    CFTypeRef dict=p_CMGetAttachment(sample,*p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary,&mode);
    return mode==kCMAttachmentMode_ShouldPropagate && nb_gain_values(dict,g);
}
#endif
