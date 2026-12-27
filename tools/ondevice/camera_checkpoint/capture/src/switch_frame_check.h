/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SWITCH_FRAME_CHECK_H
#define SWITCH_FRAME_CHECK_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
/* Sparse, bounded chroma check for startup only. All sampled UV pairs
 * equal zero is a plausible uninitialized plane (green), not a normal
 * neutral/black NV12 image (128,128). Never reject dark luma itself.
 * This is not a proof of a coherent image or a general color filter. */
static inline bool switch_uv_ready(const uint8_t *uv, size_t stride,
                                  size_t rows, unsigned w, unsigned h) {
    if(!uv || w<2 || h<2 || (w&1u) || (h&1u) || stride<w || rows<h/2u)
        return false;
    unsigned pairs=w/2u, lines=h/2u;
    for(unsigned y=0;y<4;y++) {
        size_t yy=(size_t)(lines-1u)*y/3u;
        for(unsigned x=0;x<4;x++) {
            size_t xx=((size_t)(pairs-1u)*x/3u)*2u;
            const uint8_t *p=uv+yy*stride+xx;
            if(p[0] || p[1])return true;
        }
    }
    return false;
}
#endif
