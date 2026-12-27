/* GPL-2.0-or-later. Exact mode geometry and observed catalog guard. */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
typedef struct {
    uint32_t cfg_idx; int use_fes;
    uint32_t fes_out_w,fes_out_h,fes_crop_x,fes_crop_y,fes_crop_w,fes_crop_h;
    uint32_t sc_crop_x,sc_crop_y,sc_crop_w,sc_crop_h;
} H6ISPPreset;
#include "../src/video_wide_fov.h"
#include "../src/video_sensor_catalog.h"
#include "../src/native_widescreen_video.h"
int main(void) {
    H6ISPPreset p;memset(&p,0xff,sizeof(p));native_widescreen_apply(&p);
    assert(p.cfg_idx==3&&!p.use_fes&&!p.fes_out_w&&!p.fes_crop_h);
    assert(p.sc_crop_x==32&&p.sc_crop_y==18&&p.sc_crop_w==4032&&p.sc_crop_h==2268);
    assert(p.sc_crop_x*2+p.sc_crop_w==NVIDEO_RAW_W);
    assert(p.sc_crop_y*2+p.sc_crop_h==NVIDEO_RAW_H);
    assert(p.sc_crop_w*9==p.sc_crop_h*16&&!(p.sc_crop_x&1)&&!(p.sc_crop_y&1));
    uint8_t raw[VCATA_BYTES]={0x00,0x10,0x00,0x09,0x00,0x10,0x00,0x09,0,0,0,0,0,0x3c};
    assert(native_widescreen_reply_ok(raw,sizeof(raw)));
    assert(!native_widescreen_reply_ok(raw,19));
    raw[13]=0x1e;assert(!native_widescreen_reply_ok(raw,sizeof(raw)));
    raw[13]=0x3c;raw[3]=0x0b;assert(!native_widescreen_reply_ok(raw,sizeof(raw)));
    puts("Native widescreen geometry and observed catalog guard PASS");
}
