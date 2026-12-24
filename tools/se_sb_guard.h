/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SE_SB_GUARD_H
#define SE_SB_GUARD_H
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#ifndef SB_OFF
#define SB_OFF "/Library/MobileSubstrate/skeuse_sb_legacy"
#define SB_ONE "/private/var/mobile/Library/Preferences/.skeuse_sb_v2_first"
#define SB_TWO "/private/var/mobile/Library/Preferences/.skeuse_sb_v2_second"
#endif
#ifndef SB_DELAY
#define SB_DELAY 20
#endif
/* Two unfinished launches leave both slots occupied. No startup clears
 * another launch's marks until the current alternate survives the window. */
static void *se_sb_survived(void *unused) {
    (void)unused;
    unsigned left = SB_DELAY;
    while (left) left = sleep(left);
    unlink(SB_TWO);
    unlink(SB_ONE);
    return NULL;
}
static const char *se_sb_block_reason(void) {
    if (access(SB_OFF,F_OK)==0) return "manual";
    if (errno!=ENOENT) return "switch-unreadable";
    int fd=open(SB_ONE,O_CREAT|O_EXCL|O_WRONLY,0600);
    if (fd<0 && errno==EEXIST)
        fd=open(SB_TWO,O_CREAT|O_EXCL|O_WRONLY,0600);
    if (fd<0) return errno==EEXIST ? "early-exits" : "guard-unavailable";
    close(fd);
    pthread_t tid;
    if (pthread_create(&tid,NULL,se_sb_survived,NULL)!=0) return "timer-unavailable";
    pthread_detach(tid);
    return NULL;
}
#endif
