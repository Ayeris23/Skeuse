/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SE_MAPS_TRIAL_H
#define SE_MAPS_TRIAL_H
#include <string.h>
#include <unistd.h>
static inline int se_maps_process(const char *p) {
    return p && (!strcmp(p, "Maps") || !strcmp(p, "geod"));
}
static inline int se_maps_trial_enabled(const char *p) {
    return se_maps_process(p) &&
           access("/Library/MobileSubstrate/skeuse_maps_legacy", F_OK) != 0 &&
           access("/Library/MobileSubstrate/DynamicLibraries/MapsX.dylib", F_OK) == 0;
}
static inline int se_web_process(const char *p) {
    return p && (!strcmp(p, "MobileSafari") || !strcmp(p, "WebSheet"));
}
static inline int se_web_enabled(const char *p) {
    if (!se_web_process(p)) return 0;
    const char *flag = !strcmp(p,"MobileSafari") ? "/private/var/tmp/skeuse_web_trial" :
                                                    "/private/var/tmp/skeuse_websheet_trial";
    /* A persistent Safari opt-in survives reboot; the legacy trial flag remains
       supported for an existing installation. The persistent off switch has priority. */
    if (!strcmp(p,"MobileSafari")) {
        if (access("/Library/MobileSubstrate/skeuse_wk26_legacy",F_OK)==0) return 0;
        return (access("/Library/MobileSubstrate/skeuse_wk26_enabled",F_OK)==0 ||
                access(flag,F_OK)==0) &&
               access("/Library/MobileSubstrate/DynamicLibraries/WK26.dylib",F_OK)==0;
    }
    return access(flag,F_OK)==0 &&
           access("/Library/MobileSubstrate/DynamicLibraries/WK26.dylib",F_OK)==0;
}
#endif
