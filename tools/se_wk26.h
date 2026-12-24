/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SE_WK26_H
#define SE_WK26_H
/* Called by the tweak loader only for MobileSafari, in engine-mapping order. */
__attribute__((visibility("hidden"))) int se_wk26_vm_start(void);
__attribute__((visibility("hidden"))) int se_wk26_vm_ready(void);
__attribute__((visibility("hidden"))) void se_wk26_handoff_start(void);
#endif
