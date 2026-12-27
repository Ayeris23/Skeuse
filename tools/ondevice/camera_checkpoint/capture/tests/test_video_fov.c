/* GPL-2.0-or-later. Pure geometry and eligibility test. */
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
int main(void) {
    assert(wide_video_eligible(0,1920,1080,false,true,true));
    assert(!wide_video_eligible(0,1920,1080,false,true,false));
    assert(!wide_video_eligible(0,1920,1080,false,false,true));
    assert(!wide_video_eligible(0,1920,1080,true,true,true));
    assert(!wide_video_eligible(1,1920,1080,false,true,true));
    assert(!wide_video_eligible(0,1280,720,false,true,true));
    assert(!wide_video_eligible(0,4032,3024,true,false,true));
    H6ISPPreset p;memset(&p,0xff,sizeof(p));wide_video_apply(&p);
    assert(p.cfg_idx==7&&!p.use_fes&&!p.fes_out_w&&!p.fes_crop_h);
    assert(!p.sc_crop_x&&p.sc_crop_y==378&&p.sc_crop_w==4032&&p.sc_crop_h==2268);
    assert(p.sc_crop_w*9==p.sc_crop_h*16);
    assert(p.sc_crop_y*2+p.sc_crop_h==3024);
    assert(!(p.sc_crop_y&1)&&!(p.sc_crop_h&1));
    puts("Video FoV geometry and exact mode eligibility PASS");
}
