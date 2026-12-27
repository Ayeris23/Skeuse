#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "../src/hdr_bracket.h"
int main(void) {
    assert(hdr_parse_target("64\n",3)==64);
    assert(hdr_parse_target("112\n",4)==112);
    assert(hdr_parse_target("158\n",4)==158);
    assert(hdr_parse_target("256\n",4)==0);
    assert(hdr_parse_target("64",2)==0);
    assert(hdr_parse_target("64\nX",4)==0);
    assert(hdr_parse_target("",0)==0);
    uint8_t *y=malloc(4032u*3024u);
    assert(y);
    memset(y,112,4032u*3024u);
    HDRLumaStats s=hdr_sample_luma(y,4032);
    assert(s.count && s.sum/s.count==112 && !s.dark && !s.clipped);
    memset(y,255,4032u*3024u);
    s=hdr_sample_luma(y,4032);
    assert(s.count==s.clipped && s.count==s.bright);
    memset(y,0,4032u*3024u);
    s=hdr_sample_luma(y,4032);
    assert(s.count==s.dark && !s.clipped);
    assert(!hdr_sample_luma(y,4000).count);
    free(y);
    return 0;
}
