/* SPDX-License-Identifier: GPL-2.0-or-later
 * Mock Mach header, no extracted code. Host-only guard tests. */
#include "trace.c"
#include <assert.h>
static void store32(unsigned char *p,uint32_t n){memcpy(p,&n,4);}
int main(void){
 unsigned char h[52]={0};
 static const unsigned char uuid[]={0x93,0xdb,0x8c,0x3c,0x7c,0x9e,0x30,0xa0,0xa9,0x68,0xc3,0xc9,0x0e,0xa9,0xd0,0x8d};
 store32(h,0xfeedface);store32(h+4,12);store32(h+8,11);store32(h+16,1);store32(h+20,24);
 store32(h+28,0x1b);store32(h+32,24);memcpy(h+36,uuid,16);
 assert(hdr_uuid(h));
 h[36]^=1;assert(!hdr_uuid(h));h[36]^=1;
 store32(h+32,8);assert(!hdr_uuid(h));store32(h+32,24);
 store32(h+20,16);assert(!hdr_uuid(h));store32(h+20,24);
 store32(h+8,9);assert(!hdr_uuid(h));store32(h+8,11);
 assert(hdr_uuid(h));puts("HDR UUID guard: PASS");return 0;
}
