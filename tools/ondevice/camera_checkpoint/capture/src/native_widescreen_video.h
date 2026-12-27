/* GPL-2.0-or-later. Exact observed cfg 3 widescreen geometry.
 * The returned 0x0c word is 15360 (consistent with nominal Q8 60 Hz),
 * but actual callback cadence and physical FoV still need testing.
 * Trim the 4096x2304 reported readout to the 4032x2268 photo-width
 * area, centered and 16:9, leaving native 1920x1080 output unchanged.
 */
#ifndef SKEUSE_NATIVE_WIDESCREEN_VIDEO_H
#define SKEUSE_NATIVE_WIDESCREEN_VIDEO_H
#define NVIDEO_FLAG "/Library/SkeuSECameraRecovery-v1/flags/skeuse_video_native_widescreen"
#define NVIDEO_CFG 3u
#define NVIDEO_RAW_W 4096u
#define NVIDEO_RAW_H 2304u
#define NVIDEO_RAW_WORD0C 15360u
static inline void native_widescreen_apply(H6ISPPreset *p) {
    memset(p,0,sizeof(*p));
    p->cfg_idx=NVIDEO_CFG;
    p->sc_crop_x=(NVIDEO_RAW_W-VFOV_SENSOR_WIDTH)/2u;
    p->sc_crop_y=(NVIDEO_RAW_H-VFOV_CROP_HEIGHT)/2u;
    p->sc_crop_w=VFOV_SENSOR_WIDTH;
    p->sc_crop_h=VFOV_CROP_HEIGHT;
}
/* A hardware-identity check against the actual catalog reply, not an
 * interpretation of every field. No reliance on undocumented values
 * other than the observed dimensions and raw word0c. */
static inline bool native_widescreen_reply_ok(const uint8_t *raw,size_t n) {
    return n>=0x14 &&
        vcata_u16(raw,n,0)==NVIDEO_RAW_W &&
        vcata_u16(raw,n,2)==NVIDEO_RAW_H &&
        vcata_u16(raw,n,4)==NVIDEO_RAW_W &&
        vcata_u16(raw,n,6)==NVIDEO_RAW_H &&
        vcata_u16(raw,n,12)==NVIDEO_RAW_WORD0C;
}
#endif
