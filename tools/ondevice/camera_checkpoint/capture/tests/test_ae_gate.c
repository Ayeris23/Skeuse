/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../src/ae_compare_gate.h"
int main(void) {
    for(int photo=0;photo<2;photo++)
    for(int compare=0;compare<2;compare++)
    for(int native=0;native<2;native++)
    for(int hdr_off=0;hdr_off<2;hdr_off++)
        assert(ae_compare_native_gate(photo,compare,native,hdr_off)==(photo&&compare&&native&&hdr_off));
    puts("AE compare gate PASS");
}
