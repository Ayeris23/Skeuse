/* GPL-2.0-or-later. Opt-in rear 1080p sensor geometry trial.
 * cfg 7 is the working 4032 x 3024 photo readout. Its ability to
 * drive a cropped/scaled 1920x1080 video stream is unverified.
 * Keep the original output dimensions, pool format and pacer. */
#ifndef SKEUSE_VIDEO_WIDE_FOV_H
#define SKEUSE_VIDEO_WIDE_FOV_H
#define VFOV_FLAG "/Library/SkeuSECameraRecovery-v1/flags/skeuse_video_wide_fov"
#define VFOV_SENSOR_WIDTH 4032u
#define VFOV_SENSOR_HEIGHT 3024u
#define VFOV_CROP_HEIGHT 2268u
static inline bool wide_video_eligible(unsigned ch,unsigned w,unsigned h,
                                       bool full_photo,bool yuv_video,bool armed) {
    return armed && ch==0 && w==1920 && h==1080 && !full_photo && yuv_video;
}
/* Caller already established the regular preset. This is a replacement
 * of the sensor/scaler geometry only, never the IOSurface dimensions. */
static inline void wide_video_apply(H6ISPPreset *p) {
    memset(p,0,sizeof(*p));
    p->cfg_idx=7;
    p->sc_crop_x=0;
    p->sc_crop_y=(VFOV_SENSOR_HEIGHT-VFOV_CROP_HEIGHT)/2u;
    p->sc_crop_w=VFOV_SENSOR_WIDTH;
    p->sc_crop_h=VFOV_CROP_HEIGHT;
}
#endif
