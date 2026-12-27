/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../src/unpaced_gate.h"
int main(void) {
    for(int cfg3=0;cfg3<2;cfg3++)
    for(int diagnosed=0;diagnosed<2;diagnosed++)
    for(int arm=0;arm<2;arm++)
    for(int fast=0;fast<2;fast++)
        assert(unpaced_switch_gate(cfg3,diagnosed,arm,fast)==(cfg3&&diagnosed&&arm&&fast));
    puts("Unpaced switch gate PASS");
}
