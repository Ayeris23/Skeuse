/*
 * Skeuse - iOS 6.1.4 on iPhone SE (1st gen, A9).
 * Copyright (C) 2026  KiwiOnGit
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/* h6isp_mediacapture.c — Skeuse Camera Milestone 2 (32-bit armv7s)
 * Pure 32-bit armv7s MediaCapture plugin loaded in-process by iOS 6.1.4 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define TRIAL_HAVE_NEON 1
#else
#define TRIAL_HAVE_NEON 0
#endif

/* -------------------------------------------------------------------------- */
/* libSystem / POSIX / pthread / dlfcn declarations                           */
/* -------------------------------------------------------------------------- */
extern void    *malloc(size_t size);
extern void    *calloc(size_t count, size_t size);
extern void     free(void *ptr);
extern void    *memcpy(void *dst, const void *src, size_t n);
extern void    *memset(void *s, int c, size_t n);
extern int      snprintf(char *str, size_t size, const char *fmt, ...);
extern int      vsnprintf(char *str, size_t size, const char *fmt, va_list ap);
extern int      open(const char *path, int oflag, ...);
extern long     read(int fd, void *buf, size_t nbyte);
extern long     write(int fd, const void *buf, size_t nbyte);
extern int64_t  lseek(int fd, int64_t offset, int whence);
extern int      close(int fd);
extern int      access(const char *, int);
extern int      unlink(const char *);
extern int      usleep(unsigned int usec);
extern void    *dlopen(const char *path, int mode);
extern void    *dlsym(void *handle, const char *symbol);
extern char    *dlerror(void);
extern uint32_t mach_task_self_;
extern uint64_t mach_absolute_time(void);

typedef struct { long __sig; char __opaque[40]; } pthread_mutex_t;
typedef void *pthread_t;
extern int pthread_mutex_init(pthread_mutex_t *m, const void *attr);
extern int pthread_mutex_lock(pthread_mutex_t *m);
extern int pthread_mutex_trylock(pthread_mutex_t *m);
extern pthread_t pthread_self(void);
extern int pthread_mutex_unlock(pthread_mutex_t *m);
extern int pthread_mutex_destroy(pthread_mutex_t *m);
extern int pthread_create(pthread_t *t, const void *attr, void *(*fn)(void *), void *arg);
extern int pthread_join(pthread_t t, void **ret);
extern int pthread_key_create(uint32_t *key, void (*destructor)(void *));
extern int pthread_setspecific(uint32_t key, const void *value);
extern void *pthread_getspecific(uint32_t key);

#define O_RDONLY     0x0000
#define O_WRONLY     0x0001
#define O_APPEND     0x0008
#define O_CREAT      0x0200
#define SEEK_SET     0
#define SEEK_END     2
#define RTLD_NOW     2
#define RTLD_GLOBAL  8
#define RTLD_DEFAULT ((void *)(intptr_t)-2)

/* -------------------------------------------------------------------------- */
/* Base Apple Framework Types (32-bit armv7s ABI)                             */
/* -------------------------------------------------------------------------- */
typedef int32_t     OSStatus;
typedef int32_t     kern_return_t;
typedef uint32_t    mach_port_t;
typedef uint32_t    io_object_t;
typedef uint32_t    io_service_t;
typedef uint32_t    io_connect_t;
typedef void       *IONotificationPortRef;

typedef const void *CFTypeRef;
typedef const void *CFAllocatorRef;
typedef const void *CFStringRef;
typedef const void *CFNumberRef;
typedef const void *CFBooleanRef;
typedef const void *CFArrayRef;
typedef void       *CFMutableArrayRef;
typedef const void *CFDictionaryRef;
typedef void       *CFMutableDictionaryRef;
typedef void       *CFRunLoopRef;
typedef void       *CFRunLoopSourceRef;
typedef int32_t     CFIndex;
typedef double      CFTimeInterval;
typedef uint32_t    CFTypeID;

typedef void       *IOSurfaceRef;
typedef void       *CVPixelBufferRef;
typedef void       *CVBufferRef;

typedef void       *CMBaseObjectRef;
typedef void       *FigCaptureDeviceRef;
typedef void       *FigCaptureStreamRef;
typedef void       *CMClockRef;
typedef void       *CMBufferQueueRef;
typedef void       *CMVideoFormatDescriptionRef;
typedef void       *CMSampleBufferRef;
typedef void       *CMNotificationCenterRef;
typedef uint32_t    CMBaseClassID;

typedef struct {
    int64_t  value;
    int32_t  timescale;
    uint32_t flags;
    int64_t  epoch;
} CMTime;

typedef struct {
    CMTime duration;
    CMTime presentationTimeStamp;
    CMTime decodeTimeStamp;
} CMSampleTimingInfo;

typedef struct {
    uint32_t version;           /* 1 */
    size_t   derivedStorageSize;
    OSStatus (*init)(CMBaseObjectRef);
    void     (*finalize)(CMBaseObjectRef);
    OSStatus (*invalidate)(CMBaseObjectRef);
    CFStringRef (*copyFormattingDescription)(CMBaseObjectRef, CFDictionaryRef);
    OSStatus (*copyProperty)(CMBaseObjectRef, CFStringRef, CFAllocatorRef, void *);
    OSStatus (*setProperty)(CMBaseObjectRef, CFStringRef, CFTypeRef);
    void     *reserved;         /* NULL */
} CMBaseClass;

typedef struct {
    uint32_t version;           /* 0 */
    const CMBaseClass *baseClass;
    const void *derivedClass;
} CMBaseVTable;

typedef struct {
    uint32_t version;           /* 1 (verified @ 0x39967c24 in iOS 6 H4ISP) */
    OSStatus (*Start)(FigCaptureStreamRef stream);
    OSStatus (*Stop)(FigCaptureStreamRef stream);
    void     *reserved;         /* NULL */
} FigCaptureStreamVTable;

#define kCFStringEncodingUTF8           0x08000100u
#define kCFNumberSInt32Type             3
#define kCFNumberFloat32Type            5
#define kCFNumberFloat64Type            6
#define kCMAttachmentMode_ShouldPropagate 1u
#define kCVAttachmentMode_ShouldPropagate 1u

#define kFigBaseObjectError_PropertyNotFound  (-12784)
#define kFigBaseObjectError_InvalidParameter  (-12780)
#define kFigBaseObjectError_AllocationFailed  (-12786)

#define H6_NUM_STREAMS  2
#define H6_NUM_SLOTS    8
#define H6_ASSET_DIR    "/System/Library/MediaCapture/H6ISP"
#define H6_LOG_PATH     "/Library/SkeuSECameraRecovery-v1/logs/skeuse_h6isp.log"
#define PIXFMT_420V     0x34323076u /* '420v' */
#define PIXFMT_420F     0x34323066u /* '420f' */
#define MODULE_PARAMS_SIZE 0x364u

/* -------------------------------------------------------------------------- */
/* Logging to /var/log/skeuse_h6isp.log                                       */
/* -------------------------------------------------------------------------- */
static pthread_mutex_t g_log_mu;
static int g_log_mu_init = 0;
static int g_log_fd = -1;

static void h6log_init(void) {
    if (!g_log_mu_init) {
        pthread_mutex_init(&g_log_mu, NULL);
        g_log_mu_init = 1;
    }
}

static void h6log(const char *fmt, ...) {
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n >= sizeof(buf)) n = (int)(sizeof(buf) - 1);

    if (g_log_mu_init) pthread_mutex_lock(&g_log_mu);
    if (g_log_fd < 0) {
        g_log_fd = open(H6_LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (g_log_fd < 0) {
            g_log_fd = open("/private/var/tmp/skeuse_h6isp.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
        }
    }
    if (g_log_fd >= 0) {
        (void)write(g_log_fd, buf, (size_t)n);
    }
    if (g_log_mu_init) pthread_mutex_unlock(&g_log_mu);
}

/* -------------------------------------------------------------------------- */
/* Dynamically Resolved Framework Symbols                                     */
/* -------------------------------------------------------------------------- */
/* CoreFoundation */
static CFTypeRef    (*p_CFRetain)(CFTypeRef);
static void         (*p_CFRelease)(CFTypeRef);
static CFIndex      (*p_CFGetRetainCount)(CFTypeRef);
static bool         (*p_CFEqual)(CFTypeRef, CFTypeRef);
static CFTypeID     (*p_CFGetTypeID)(CFTypeRef);
static CFIndex      (*p_CFDictionaryGetCount)(CFDictionaryRef);
static CFTypeID     (*p_CFArrayGetTypeID)(void);
static CFIndex      (*p_CFArrayGetCount)(CFArrayRef);
static const void * (*p_CFArrayGetValueAtIndex)(CFArrayRef, CFIndex);
static CFTypeID     (*p_CFDataGetTypeID)(void);
static CFIndex      (*p_CFDataGetLength)(CFTypeRef);
static const uint8_t *(*p_CFDataGetBytePtr)(CFTypeRef);
static void         (*p_CFDictionaryGetKeysAndValues)(CFDictionaryRef, const void **, const void **);
static uint32_t     (*nh_image_count)(void);
static const char * (*nh_image_name)(uint32_t);
extern int getpid(void);
extern char *strstr(const char *, const char *);
static CFTypeID     (*p_CFNumberGetTypeID)(void);
static CFTypeID     (*p_CFBooleanGetTypeID)(void);
static CFTypeID     (*p_CFDictionaryGetTypeID)(void);
static CFTypeID     (*p_CFStringGetTypeID)(void);
static bool         (*p_CFBooleanGetValue)(CFBooleanRef);
static CFStringRef  (*p_CFStringCreateWithCString)(CFAllocatorRef, const char *, uint32_t);
static bool         (*p_CFStringGetCString)(CFStringRef, char *, CFIndex, uint32_t);
static CFNumberRef  (*p_CFNumberCreate)(CFAllocatorRef, int32_t, const void *);
static bool         (*p_CFNumberGetValue)(CFNumberRef, int32_t, void *);
static CFMutableDictionaryRef (*p_CFDictionaryCreateMutable)(CFAllocatorRef, CFIndex, const void *, const void *);
static void         (*p_CFDictionarySetValue)(CFMutableDictionaryRef, const void *, const void *);
static const void  *(*p_CFDictionaryGetValue)(CFDictionaryRef, const void *);
static CFMutableArrayRef (*p_CFArrayCreateMutable)(CFAllocatorRef, CFIndex, const void *);
static void         (*p_CFArrayAppendValue)(CFMutableArrayRef, const void *);
static CFRunLoopRef (*p_CFRunLoopGetCurrent)(void);
static void         (*p_CFRunLoopAddSource)(CFRunLoopRef, CFRunLoopSourceRef, CFStringRef);
static int32_t      (*p_CFRunLoopRunInMode)(CFStringRef, CFTimeInterval, bool);
static void         (*p_CFRunLoopStop)(CFRunLoopRef);
static const void  *p_kCFTypeDictionaryKeyCallBacks;
static const void  *p_kCFTypeDictionaryValueCallBacks;
static const void  *p_kCFTypeArrayCallBacks;
static CFStringRef *p_kCFRunLoopDefaultMode;
static CFBooleanRef *p_kCFBooleanTrue;
static CFBooleanRef *p_kCFBooleanFalse;

/* IOKit */
static mach_port_t  *p_kIOMasterPortDefault;
static void        *(*p_IOServiceMatching)(const char *);
static io_service_t (*p_IOServiceGetMatchingService)(mach_port_t, void *);
static kern_return_t (*p_IOServiceOpen)(io_service_t, mach_port_t, uint32_t, io_connect_t *);
static kern_return_t (*p_IOServiceClose)(io_connect_t);
static kern_return_t (*p_IOObjectRelease)(io_object_t);
static kern_return_t (*p_IOConnectCallScalarMethod)(io_connect_t, uint32_t, const uint64_t *, uint32_t, uint64_t *, uint32_t *);
static kern_return_t (*p_IOConnectCallMethod)(io_connect_t, uint32_t, const uint64_t *, uint32_t, const void *, size_t, uint64_t *, uint32_t *, void *, size_t *);
static kern_return_t (*p_IOConnectCallAsyncMethod)(io_connect_t, uint32_t, mach_port_t, uint64_t *, uint32_t, const uint64_t *, uint32_t, const void *, size_t, uint64_t *, uint32_t *, void *, size_t *);
static IONotificationPortRef (*p_IONotificationPortCreate)(mach_port_t);
static mach_port_t  (*p_IONotificationPortGetMachPort)(IONotificationPortRef);
static CFRunLoopSourceRef (*p_IONotificationPortGetRunLoopSource)(IONotificationPortRef);
static void         (*p_IONotificationPortDestroy)(IONotificationPortRef);

/* IOSurface */
static IOSurfaceRef (*p_IOSurfaceCreate)(CFDictionaryRef);
static size_t (*p_IOSurfaceGetAllocSize)(IOSurfaceRef);
static size_t (*p_IOSurfaceGetWidth)(IOSurfaceRef);
static size_t (*p_IOSurfaceGetHeight)(IOSurfaceRef);
static size_t (*p_IOSurfaceGetBytesPerElement)(IOSurfaceRef);
static size_t (*p_IOSurfaceGetPlaneCount)(IOSurfaceRef);
static uint32_t (*p_IOSurfaceGetPixelFormat)(IOSurfaceRef);
static CFStringRef *p_kIOSurfaceWidth, *p_kIOSurfaceHeight, *p_kIOSurfaceBytesPerRow,
                   *p_kIOSurfaceBytesPerElement, *p_kIOSurfaceAllocSize;
static uint32_t     (*p_IOSurfaceGetID)(IOSurfaceRef);
static bool         (*p_IOSurfaceIsInUse)(IOSurfaceRef);
static kern_return_t (*p_IOSurfaceLock)(IOSurfaceRef, uint32_t, uint32_t *);
static kern_return_t (*p_IOSurfaceUnlock)(IOSurfaceRef, uint32_t, uint32_t *);
static void        *(*p_IOSurfaceGetBaseAddress)(IOSurfaceRef);
static void        *(*p_IOSurfaceGetBaseAddressOfPlane)(IOSurfaceRef, size_t);
static size_t       (*p_IOSurfaceGetBytesPerRow)(IOSurfaceRef);
static size_t       (*p_IOSurfaceGetBytesPerRowOfPlane)(IOSurfaceRef, size_t);
static size_t       (*p_IOSurfaceGetWidthOfPlane)(IOSurfaceRef, size_t);
static size_t       (*p_IOSurfaceGetHeightOfPlane)(IOSurfaceRef, size_t);

/* CoreVideo */
static OSStatus     (*p_CVPixelBufferCreate)(CFAllocatorRef, size_t, size_t, uint32_t, CFDictionaryRef, CVPixelBufferRef *);
static IOSurfaceRef (*p_CVPixelBufferGetIOSurface)(CVPixelBufferRef);
static size_t       (*p_CVPixelBufferGetWidth)(CVPixelBufferRef);
static size_t       (*p_CVPixelBufferGetHeight)(CVPixelBufferRef);
static uint32_t     (*p_CVPixelBufferGetPixelFormatType)(CVPixelBufferRef);
static void         (*p_CVBufferSetAttachment)(CVBufferRef, CFStringRef, CFTypeRef, uint32_t);
static CFTypeRef    (*p_CVBufferGetAttachment)(CVBufferRef, CFStringRef, uint32_t *);
static void         (*p_CVBufferRemoveAttachment)(CVBufferRef, CFStringRef);
static CFStringRef *p_kCVPixelBufferWidthKey;
static CFStringRef *p_kCVPixelBufferHeightKey;
static CFStringRef *p_kCVPixelBufferPixelFormatTypeKey;
static CFStringRef *p_kCVPixelBufferBytesPerRowAlignmentKey;
static CFStringRef *p_kCVPixelBufferIOSurfacePropertiesKey;
static CFStringRef *p_kCVImageBufferYCbCrMatrixKey;
static CFStringRef *p_kCVImageBufferYCbCrMatrix_ITU_R_601_4;
static CFStringRef *p_kCVImageBufferYCbCrMatrix_ITU_R_709_2;
static CFStringRef *p_kCVImageBufferColorPrimariesKey;
static CFStringRef *p_kCVImageBufferColorPrimaries_ITU_R_709_2;
static CFStringRef *p_kCVImageBufferTransferFunctionKey;
static CFStringRef *p_kCVImageBufferTransferFunction_ITU_R_709_2;

/* CoreMedia / MediaToolbox / Celestial */
static OSStatus     (*p_CMDerivedObjectCreate)(CFAllocatorRef, const CMBaseVTable *, CMBaseClassID, CMBaseObjectRef *);
static void        *(*p_CMBaseObjectGetDerivedStorage)(CMBaseObjectRef);
static CMBaseClassID (*p_FigCaptureDeviceGetClassID)(void);
static CMBaseClassID (*p_FigCaptureStreamGetClassID)(void);
static CMNotificationCenterRef (*p_FigCaptureDeviceGetNotificationCenter)(void);
static OSStatus     (*p_CMNotificationCenterPostNotification)(CMNotificationCenterRef, CFStringRef, const void *, CFTypeRef);
static CMClockRef   (*p_CMClockGetHostTimeClock)(void);
static OSStatus     (*p_CMBufferQueueCreate)(CFAllocatorRef, CFIndex, const void *, CMBufferQueueRef *);
static const void  *(*p_CMBufferQueueGetCallbacksForUnsortedSampleBuffers)(void);
static OSStatus     (*p_CMBufferQueueEnqueue)(CMBufferQueueRef, CFTypeRef);
static CFIndex      (*p_CMBufferQueueGetBufferCount)(CMBufferQueueRef);
static OSStatus     (*p_CMBufferQueueReset)(CMBufferQueueRef);
static OSStatus     (*p_CMVideoFormatDescriptionCreate)(CFAllocatorRef, uint32_t, int32_t, int32_t, CFDictionaryRef, CMVideoFormatDescriptionRef *);
static OSStatus     (*p_CMVideoFormatDescriptionCreateForImageBuffer)(CFAllocatorRef, CVPixelBufferRef, CMVideoFormatDescriptionRef *);
static CFArrayRef   (*p_CMVideoFormatDescriptionGetExtensionKeysCommonWithImageBuffers)(void);
static bool         (*p_CMVideoFormatDescriptionMatchesImageBuffer)(CMVideoFormatDescriptionRef, CVPixelBufferRef);
static OSStatus     (*p_CMSampleBufferCreateForImageBuffer)(CFAllocatorRef, CVPixelBufferRef, bool, void *, void *, CMVideoFormatDescriptionRef, const CMSampleTimingInfo *, CMSampleBufferRef *);
static void         (*p_CMSetAttachment)(CFTypeRef, CFStringRef, CFTypeRef, uint32_t);
static CFTypeRef    (*p_CMGetAttachment)(CFTypeRef, CFStringRef, uint32_t *);
static int64_t      (*p_FigHostTimeToNanoseconds)(uint64_t);
static CMTime       (*p_CMTimeMake)(int64_t, int32_t);
static const CMTime *p_kCMTimeInvalid;

/* FigCapture Constants */
static CFStringRef *p_kFigCaptureDeviceProperty_StreamArray;
static CFStringRef *p_kFigCaptureDeviceProperty_Clock;
static CFStringRef *p_kFigCaptureDeviceProperty_FirmwareVersion;
static CFStringRef *p_kFigCaptureProperty_SupportedPropertiesDictionary;

static CFStringRef *p_kFigCaptureStreamProperty_PortType;
static CFStringRef *p_kFigCaptureStreamProperty_SupportedFormatsArray;
static CFStringRef *p_kFigCaptureStreamProperty_FormatIndex;
static CFStringRef *p_kFigCaptureStreamProperty_FormatDescription;
static CFStringRef *p_kFigCaptureStreamProperty_AlternateOutputSize;
static CFStringRef *p_kFigCaptureStreamProperty_AlternateOutputSizeLimits;
static CFStringRef *p_kFigCaptureStreamProperty_BufferQueue;
static CFStringRef *p_kFigCaptureStreamProperty_StillImageBufferQueue;
static CFStringRef *p_kFigCaptureStreamProperty_StillImageCaptureNow;
static CFStringRef *p_kFigCaptureStreamProperty_ModuleInfo;
static CFStringRef *p_kFigCaptureStreamProperty_ColorRange;
static CFStringRef *p_kFigCaptureStreamProperty_MinimumFrameRate;
static CFStringRef *p_kFigCaptureStreamProperty_MaximumFrameRate;
static CFStringRef *p_kFigCaptureStreamProperty_AEEnabled;
static CFStringRef *p_kFigCaptureStreamProperty_AWBEnabled;
static CFStringRef *p_kFigCaptureStreamProperty_AutoFocusNow;
static CFStringRef *p_kFigCaptureStreamProperty_LockAENow;
static CFStringRef *p_kFigCaptureStreamProperty_UnlockAENow;
static CFStringRef *p_kFigCaptureStreamProperty_LockAWBNow;
static CFStringRef *p_kFigCaptureStreamProperty_UnlockAWBNow;

static CFStringRef *p_kFigCapturePortType_Camera;
static CFStringRef *p_kFigCapturePortType_FrontFacingCamera;

static CFStringRef *p_kFigSupportedFormat_FormatDescription;
static CFStringRef *p_kFigSupportedFormat_VideoMinFrameRate;
static CFStringRef *p_kFigSupportedFormat_VideoMaxFrameRate;
static CFStringRef *p_kFigSupportedFormat_VideoIsBinned;
static CFStringRef *p_kFigSupportedFormat_VideoScaleFactor;

static CFStringRef *p_kFigCaptureStreamNotification_StreamStarted;
static CFStringRef *p_kFigCaptureStreamNotification_StreamStopped;
static CFStringRef *p_kFigCaptureStreamNotification_AFOperationCompleted;

static CFStringRef *p_kFigCapturePropertyValue_ColorRangeFull;
static CFStringRef *p_kFigCapturePropertyValue_ColorRangeSDVideo;
static CFStringRef *p_kFigCapturePropertyValue_SensorID;
static CFStringRef *p_kFigCapturePropertyValue_ModuleIntegratorInfo;

static CFStringRef *p_kFigCaptureStreamPropertyValue_OutputWidth;
static CFStringRef *p_kFigCaptureStreamPropertyValue_OutputHeight;
static CFStringRef *p_kFigCaptureStreamPropertyValue_OutputWidthMinimum;
static CFStringRef *p_kFigCaptureStreamPropertyValue_OutputWidthMaximum;
static CFStringRef *p_kFigCaptureStreamPropertyValue_OutputHeightMinimum;
static CFStringRef *p_kFigCaptureStreamPropertyValue_OutputHeightMaximum;
static CFStringRef *p_kFigCaptureStreamPropertyValue_FirmwareName;
static CFStringRef *p_kFigCaptureStreamPropertyValue_MetadataVersion;

static CFStringRef *p_kFigCapturePropertyReadWriteStatusKey;
static CFStringRef *p_kFigCapturePropertyReadWriteStatus_ReadOnly;
static CFStringRef *p_kFigCapturePropertyReadWriteStatus_ReadWrite;
static CFStringRef *p_kFigCapturePropertyReadWriteStatus_WriteOnly;
static CFStringRef *p_kFigCapturePropertyTypeKey;
static CFStringRef *p_kFigCapturePropertyType_Collection;
static CFStringRef *p_kFigCapturePropertyType_Clock;
static CFStringRef *p_kFigCapturePropertyType_BufferQueue;
static CFStringRef *p_kFigCapturePropertyType_FormatDescription;
static CFStringRef *p_kFigCapturePropertyType_Number;
static CFStringRef *p_kFigCapturePropertyType_Boolean;
static CFStringRef *p_kFigCapturePropertyType_String;

static CFStringRef *p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary;
static CFStringRef *p_kFigCaptureStreamMetadata_SensorID;
static CFStringRef *p_kFigCaptureStreamMetadata_AEStable;
static CFStringRef *p_kFigCaptureStreamMetadata_AWBStable;
static CFStringRef *p_kFigCaptureStreamMetadata_AFStable;
static CFStringRef *p_kFigCaptureStreamMetadata_AFStatus;
static CFStringRef *p_kFigCaptureStreamMetadata_CurrentFocusPosition;
static CFStringRef *p_kFigCaptureStreamMetadata_FullyExposed;
static CFStringRef *p_kFigCaptureStreamMetadata_ExposureTime;
static CFStringRef *p_kFigCaptureStreamMetadata_AGC;
static CFStringRef *p_kFigCaptureStreamMetadata_sensorDGain;
static CFStringRef *p_kFigCaptureStreamMetadata_ispDGain;
static CFStringRef *p_kFigCaptureStreamMetadata_PreBracketingFrame;
static CFStringRef *p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber;
static CFStringRef *p_kFigCaptureStreamMetadata_ISOSpeedRating;
static CFStringRef *p_kFigCaptureStreamMetadata_Fnumber;
static CFStringRef *p_kFigCaptureStreamMetadata_FocalLength;

static int g_symbols_resolved = 0;

static void *sym_lookup(void *fallback_handle, const char *name) {
    void *p = dlsym(RTLD_DEFAULT, name);
    if (!p && fallback_handle) p = dlsym(fallback_handle, name);
    return p;
}

#define REQ_SYM(h, name) do { \
    p_##name = sym_lookup((h), #name); \
    if (!p_##name) { h6log("[h6isp] FAIL: required symbol %s not found\n", #name); return -1; } \
} while (0)

#define OPT_SYM(h, name) do { \
    p_##name = sym_lookup((h), #name); \
    if (!p_##name) { h6log("[h6isp] WARN: optional symbol %s not found\n", #name); } \
} while (0)

static int resolve_all_symbols(void) {
    if (g_symbols_resolved) return 0;

    void *hCF  = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_NOW | RTLD_GLOBAL);
    void *hIO  = dlopen("/System/Library/Frameworks/IOKit.framework/IOKit", RTLD_NOW | RTLD_GLOBAL);
    void *hIS  = dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface", RTLD_NOW | RTLD_GLOBAL);
    void *hCM  = dlopen("/System/Library/Frameworks/CoreMedia.framework/CoreMedia", RTLD_NOW | RTLD_GLOBAL);
    void *hCV  = dlopen("/System/Library/Frameworks/CoreVideo.framework/CoreVideo", RTLD_NOW | RTLD_GLOBAL);
    void *hMT  = dlopen("/System/Library/Frameworks/MediaToolbox.framework/MediaToolbox", RTLD_NOW | RTLD_GLOBAL);
    void *hCel = dlopen("/System/Library/PrivateFrameworks/Celestial.framework/Celestial", RTLD_NOW | RTLD_GLOBAL);

    h6log("[h6isp] resolve_all_symbols: hCF=%p hIO=%p hIS=%p hCM=%p hCV=%p hMT=%p hCel=%p\n",
          hCF, hIO, hIS, hCM, hCV, hMT, hCel);

    /* CoreFoundation */
    REQ_SYM(hCF, CFRetain);
    REQ_SYM(hCF, CFRelease);
    REQ_SYM(hCF, CFGetRetainCount);
    REQ_SYM(hCF, CFEqual);
    REQ_SYM(hCF, CFGetTypeID);
    OPT_SYM(hCF, CFDictionaryGetCount);
    OPT_SYM(hCF, CFArrayGetTypeID);
    OPT_SYM(hCF, CFArrayGetCount);
    OPT_SYM(hCF, CFArrayGetValueAtIndex);
    OPT_SYM(hCF, CFDataGetTypeID);
    OPT_SYM(hCF, CFDataGetLength);
    OPT_SYM(hCF, CFDataGetBytePtr);
    OPT_SYM(hCF, CFDictionaryGetKeysAndValues);
    nh_image_count = sym_lookup(NULL, "_dyld_image_count");
    nh_image_name = sym_lookup(NULL, "_dyld_get_image_name");
    REQ_SYM(hCF, CFNumberGetTypeID);
    REQ_SYM(hCF, CFBooleanGetTypeID);
    REQ_SYM(hCF, CFDictionaryGetTypeID);
    REQ_SYM(hCF, CFStringGetTypeID);
    REQ_SYM(hCF, CFBooleanGetValue);
    REQ_SYM(hCF, CFStringCreateWithCString);
    REQ_SYM(hCF, CFStringGetCString);
    REQ_SYM(hCF, CFNumberCreate);
    REQ_SYM(hCF, CFNumberGetValue);
    REQ_SYM(hCF, CFDictionaryCreateMutable);
    REQ_SYM(hCF, CFDictionarySetValue);
    REQ_SYM(hCF, CFDictionaryGetValue);
    REQ_SYM(hCF, CFArrayCreateMutable);
    REQ_SYM(hCF, CFArrayAppendValue);
    REQ_SYM(hCF, CFRunLoopGetCurrent);
    REQ_SYM(hCF, CFRunLoopAddSource);
    REQ_SYM(hCF, CFRunLoopRunInMode);
    REQ_SYM(hCF, CFRunLoopStop);
    REQ_SYM(hCF, kCFTypeDictionaryKeyCallBacks);
    REQ_SYM(hCF, kCFTypeDictionaryValueCallBacks);
    REQ_SYM(hCF, kCFTypeArrayCallBacks);
    REQ_SYM(hCF, kCFRunLoopDefaultMode);
    REQ_SYM(hCF, kCFBooleanTrue);
    REQ_SYM(hCF, kCFBooleanFalse);

    /* IOKit */
    REQ_SYM(hIO, kIOMasterPortDefault);
    REQ_SYM(hIO, IOServiceMatching);
    REQ_SYM(hIO, IOServiceGetMatchingService);
    REQ_SYM(hIO, IOServiceOpen);
    REQ_SYM(hIO, IOServiceClose);
    REQ_SYM(hIO, IOObjectRelease);
    REQ_SYM(hIO, IOConnectCallScalarMethod);
    REQ_SYM(hIO, IOConnectCallMethod);
    REQ_SYM(hIO, IOConnectCallAsyncMethod);
    REQ_SYM(hIO, IONotificationPortCreate);
    REQ_SYM(hIO, IONotificationPortGetMachPort);
    REQ_SYM(hIO, IONotificationPortGetRunLoopSource);
    REQ_SYM(hIO, IONotificationPortDestroy);

    /* IOSurface */
    OPT_SYM(hIS, IOSurfaceCreate);
    OPT_SYM(hIS, IOSurfaceGetAllocSize);
    OPT_SYM(hIS, IOSurfaceGetWidth);
    OPT_SYM(hIS, IOSurfaceGetHeight);
    OPT_SYM(hIS, IOSurfaceGetBytesPerElement);
    OPT_SYM(hIS, IOSurfaceGetPlaneCount);
    OPT_SYM(hIS, IOSurfaceGetPixelFormat);
    OPT_SYM(hIS, kIOSurfaceWidth);
    OPT_SYM(hIS, kIOSurfaceHeight);
    OPT_SYM(hIS, kIOSurfaceBytesPerRow);
    OPT_SYM(hIS, kIOSurfaceBytesPerElement);
    OPT_SYM(hIS, kIOSurfaceAllocSize);
    REQ_SYM(hIS, IOSurfaceGetID);
    REQ_SYM(hIS, IOSurfaceIsInUse);
    REQ_SYM(hIS, IOSurfaceLock);
    REQ_SYM(hIS, IOSurfaceUnlock);
    REQ_SYM(hIS, IOSurfaceGetBaseAddress);
    REQ_SYM(hIS, IOSurfaceGetBaseAddressOfPlane);
    REQ_SYM(hIS, IOSurfaceGetBytesPerRow);
    REQ_SYM(hIS, IOSurfaceGetBytesPerRowOfPlane);
    REQ_SYM(hIS, IOSurfaceGetWidthOfPlane);
    REQ_SYM(hIS, IOSurfaceGetHeightOfPlane);

    /* CoreVideo */
    REQ_SYM(hCV, CVPixelBufferCreate);
    REQ_SYM(hCV, CVPixelBufferGetIOSurface);
    OPT_SYM(hCV, CVPixelBufferGetWidth);
    OPT_SYM(hCV, CVPixelBufferGetHeight);
    OPT_SYM(hCV, CVPixelBufferGetPixelFormatType);
    REQ_SYM(hCV, CVBufferSetAttachment);
    OPT_SYM(hCV, CVBufferGetAttachment);
    OPT_SYM(hCV, CVBufferRemoveAttachment);
    REQ_SYM(hCV, kCVPixelBufferWidthKey);
    REQ_SYM(hCV, kCVPixelBufferHeightKey);
    REQ_SYM(hCV, kCVPixelBufferPixelFormatTypeKey);
    REQ_SYM(hCV, kCVPixelBufferBytesPerRowAlignmentKey);
    REQ_SYM(hCV, kCVPixelBufferIOSurfacePropertiesKey);
    OPT_SYM(hCV, kCVImageBufferYCbCrMatrixKey);
    OPT_SYM(hCV, kCVImageBufferYCbCrMatrix_ITU_R_601_4);
    OPT_SYM(hCV, kCVImageBufferYCbCrMatrix_ITU_R_709_2);
    OPT_SYM(hCV, kCVImageBufferColorPrimariesKey);
    OPT_SYM(hCV, kCVImageBufferColorPrimaries_ITU_R_709_2);
    OPT_SYM(hCV, kCVImageBufferTransferFunctionKey);
    OPT_SYM(hCV, kCVImageBufferTransferFunction_ITU_R_709_2);

    /* CoreMedia / MediaToolbox / Celestial */
    REQ_SYM(hCM, CMDerivedObjectCreate);
    REQ_SYM(hCM, CMBaseObjectGetDerivedStorage);
    REQ_SYM(hMT, FigCaptureDeviceGetClassID);
    REQ_SYM(hMT, FigCaptureStreamGetClassID);
    REQ_SYM(hMT, FigCaptureDeviceGetNotificationCenter);
    REQ_SYM(hCM, CMNotificationCenterPostNotification);
    REQ_SYM(hCM, CMClockGetHostTimeClock);
    REQ_SYM(hCM, CMBufferQueueCreate);
    REQ_SYM(hCM, CMBufferQueueGetCallbacksForUnsortedSampleBuffers);
    REQ_SYM(hCM, CMBufferQueueEnqueue);
    REQ_SYM(hCM, CMBufferQueueGetBufferCount);
    REQ_SYM(hCM, CMBufferQueueReset);
    REQ_SYM(hCM, CMVideoFormatDescriptionCreate);
    REQ_SYM(hCM, CMVideoFormatDescriptionCreateForImageBuffer);
    OPT_SYM(hCM, CMVideoFormatDescriptionMatchesImageBuffer);
    OPT_SYM(hCM, CMVideoFormatDescriptionGetExtensionKeysCommonWithImageBuffers);
    REQ_SYM(hCM, CMSampleBufferCreateForImageBuffer);
    REQ_SYM(hCM, CMSetAttachment);
    OPT_SYM(hCM, CMGetAttachment);
    REQ_SYM(hCM, FigHostTimeToNanoseconds);
    REQ_SYM(hCM, CMTimeMake);
    REQ_SYM(hCM, kCMTimeInvalid);

    /* FigCapture property keys */
    REQ_SYM(hMT, kFigCaptureDeviceProperty_StreamArray);
    REQ_SYM(hMT, kFigCaptureDeviceProperty_Clock);
    OPT_SYM(hMT, kFigCaptureDeviceProperty_FirmwareVersion);
    OPT_SYM(hMT, kFigCaptureProperty_SupportedPropertiesDictionary);

    REQ_SYM(hMT, kFigCaptureStreamProperty_PortType);
    REQ_SYM(hMT, kFigCaptureStreamProperty_SupportedFormatsArray);
    REQ_SYM(hMT, kFigCaptureStreamProperty_FormatIndex);
    REQ_SYM(hMT, kFigCaptureStreamProperty_FormatDescription);
    OPT_SYM(hMT, kFigCaptureStreamProperty_AlternateOutputSize);
    OPT_SYM(hMT, kFigCaptureStreamProperty_AlternateOutputSizeLimits);
    REQ_SYM(hMT, kFigCaptureStreamProperty_BufferQueue);
    REQ_SYM(hMT, kFigCaptureStreamProperty_StillImageBufferQueue);
    REQ_SYM(hMT, kFigCaptureStreamProperty_StillImageCaptureNow);
    OPT_SYM(hMT, kFigCaptureStreamProperty_ModuleInfo);
    OPT_SYM(hMT, kFigCaptureStreamProperty_ColorRange);
    OPT_SYM(hMT, kFigCaptureStreamProperty_MinimumFrameRate);
    OPT_SYM(hMT, kFigCaptureStreamProperty_MaximumFrameRate);
    OPT_SYM(hMT, kFigCaptureStreamProperty_AEEnabled);
    OPT_SYM(hMT, kFigCaptureStreamProperty_AWBEnabled);
    OPT_SYM(hMT, kFigCaptureStreamProperty_AutoFocusNow);
    OPT_SYM(hMT, kFigCaptureStreamProperty_LockAENow);
    OPT_SYM(hMT, kFigCaptureStreamProperty_UnlockAENow);
    OPT_SYM(hMT, kFigCaptureStreamProperty_LockAWBNow);
    OPT_SYM(hMT, kFigCaptureStreamProperty_UnlockAWBNow);

    REQ_SYM(hMT, kFigCapturePortType_Camera);
    REQ_SYM(hMT, kFigCapturePortType_FrontFacingCamera);

    REQ_SYM(hMT, kFigSupportedFormat_FormatDescription);
    REQ_SYM(hMT, kFigSupportedFormat_VideoMinFrameRate);
    REQ_SYM(hMT, kFigSupportedFormat_VideoMaxFrameRate);
    OPT_SYM(hMT, kFigSupportedFormat_VideoIsBinned);
    OPT_SYM(hMT, kFigSupportedFormat_VideoScaleFactor);

    REQ_SYM(hMT, kFigCaptureStreamNotification_StreamStarted);
    REQ_SYM(hMT, kFigCaptureStreamNotification_StreamStopped);
    OPT_SYM(hMT, kFigCaptureStreamNotification_AFOperationCompleted);

    OPT_SYM(hMT, kFigCapturePropertyValue_ColorRangeFull);
    OPT_SYM(hMT, kFigCapturePropertyValue_ColorRangeSDVideo);
    OPT_SYM(hMT, kFigCapturePropertyValue_SensorID);
    OPT_SYM(hMT, kFigCapturePropertyValue_ModuleIntegratorInfo);

    OPT_SYM(hMT, kFigCaptureStreamPropertyValue_OutputWidth);
    OPT_SYM(hMT, kFigCaptureStreamPropertyValue_OutputHeight);
    OPT_SYM(hMT, kFigCaptureStreamPropertyValue_OutputWidthMinimum);
    OPT_SYM(hMT, kFigCaptureStreamPropertyValue_OutputWidthMaximum);
    OPT_SYM(hMT, kFigCaptureStreamPropertyValue_OutputHeightMinimum);
    OPT_SYM(hMT, kFigCaptureStreamPropertyValue_OutputHeightMaximum);
    OPT_SYM(hMT, kFigCaptureStreamPropertyValue_FirmwareName);
    OPT_SYM(hMT, kFigCaptureStreamPropertyValue_MetadataVersion);

    OPT_SYM(hMT, kFigCapturePropertyReadWriteStatusKey);
    OPT_SYM(hMT, kFigCapturePropertyReadWriteStatus_ReadOnly);
    OPT_SYM(hMT, kFigCapturePropertyReadWriteStatus_ReadWrite);
    OPT_SYM(hMT, kFigCapturePropertyReadWriteStatus_WriteOnly);
    OPT_SYM(hMT, kFigCapturePropertyTypeKey);
    OPT_SYM(hMT, kFigCapturePropertyType_Collection);
    OPT_SYM(hMT, kFigCapturePropertyType_Clock);
    OPT_SYM(hMT, kFigCapturePropertyType_BufferQueue);
    OPT_SYM(hMT, kFigCapturePropertyType_FormatDescription);
    OPT_SYM(hMT, kFigCapturePropertyType_Number);
    OPT_SYM(hMT, kFigCapturePropertyType_Boolean);
    OPT_SYM(hMT, kFigCapturePropertyType_String);

    OPT_SYM(hMT, kFigCaptureSampleBufferAttachmentKey_MetadataDictionary);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_SensorID);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_AEStable);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_AWBStable);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_AFStable);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_AFStatus);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_CurrentFocusPosition);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_FullyExposed);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_ExposureTime);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_AGC);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_sensorDGain);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_ispDGain);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_PreBracketingFrame);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber);
    h6log("[native-hdr-roles-v1] symbols pre=%u sequence=%u\n",
          !!(p_kFigCaptureStreamMetadata_PreBracketingFrame && *p_kFigCaptureStreamMetadata_PreBracketingFrame),
          !!(p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber && *p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber));
    OPT_SYM(hMT, kFigCaptureStreamMetadata_ISOSpeedRating);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_Fnumber);
    OPT_SYM(hMT, kFigCaptureStreamMetadata_FocalLength);

    g_symbols_resolved = 1;
    h6log("[h6isp] resolve_all_symbols OK\n");
    h6log("[camera-recovery-v1] persistent settings; last stable paced widescreen code\n");
    return 0;
}

/* -------------------------------------------------------------------------- */
/* CoreFoundation Helper Utilities                                            */
/* -------------------------------------------------------------------------- */
static void cfstr_to_cstr(CFStringRef s, char *buf, size_t sz) {
    if (!s || !sz) { if (sz) buf[0] = '\0'; return; }
    if (!p_CFStringGetCString(s, buf, (CFIndex)sz, kCFStringEncodingUTF8)) {
        snprintf(buf, sz, "<CFString %p>", s);
    }
}

static bool key_eq(CFStringRef a, CFStringRef *b_sym) {
    return (a && b_sym && *b_sym && p_CFEqual(a, *b_sym));
}

static CFMutableDictionaryRef dict_create(void) {
    return p_CFDictionaryCreateMutable(NULL, 0,
                                       p_kCFTypeDictionaryKeyCallBacks,
                                       p_kCFTypeDictionaryValueCallBacks);
}

static void dict_set_i32(CFMutableDictionaryRef d, CFStringRef k, int32_t v) {
    if (!d || !k) return;
    CFNumberRef n = p_CFNumberCreate(NULL, kCFNumberSInt32Type, &v);
    if (n) {
        p_CFDictionarySetValue(d, k, n);
        p_CFRelease(n);
    }
}

static void dict_set_f32(CFMutableDictionaryRef d, CFStringRef k, float v) {
    CFNumberRef n = p_CFNumberCreate(NULL, kCFNumberFloat32Type, &v);
    if (n) {
        p_CFDictionarySetValue(d, k, n);
        p_CFRelease(n);
    }
}

static void dict_set_f64(CFMutableDictionaryRef d, CFStringRef k, double v) {
    if (!d || !k) return;
    CFNumberRef n = p_CFNumberCreate(NULL, kCFNumberFloat64Type, &v);
    if (n) {
        p_CFDictionarySetValue(d, k, n);
        p_CFRelease(n);
    }
}

static void dict_set_cstr(CFMutableDictionaryRef d, CFStringRef k, const char *s) {
    if (!d || !k || !s) return;
    CFStringRef cs = p_CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
    if (cs) {
        p_CFDictionarySetValue(d, k, cs);
        p_CFRelease(cs);
    }
}

static bool cf_to_i32(CFTypeRef v, int32_t *out) {
    if (!v || !out) return false;
    CFTypeID tid = p_CFGetTypeID(v);
    if (tid == p_CFNumberGetTypeID()) {
        return p_CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, out);
    }
    if (tid == p_CFBooleanGetTypeID()) {
        *out = p_CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
        return true;
    }
    return false;
}

static void add_supported_prop(CFMutableDictionaryRef dict, CFStringRef *key_sym,
                               CFStringRef *rw_sym, CFStringRef *type_sym) {
    if (!dict || !key_sym || !*key_sym) return;
    CFMutableDictionaryRef info = dict_create();
    if (!info) return;
    if (p_kFigCapturePropertyReadWriteStatusKey && rw_sym && *rw_sym) {
        p_CFDictionarySetValue(info, *p_kFigCapturePropertyReadWriteStatusKey, *rw_sym);
    }
    if (p_kFigCapturePropertyTypeKey && type_sym && *type_sym) {
        p_CFDictionarySetValue(info, *p_kFigCapturePropertyTypeKey, *type_sym);
    }
    p_CFDictionarySetValue(dict, *key_sym, info);
    p_CFRelease(info);
}

/* -------------------------------------------------------------------------- */
/* AppleH6CamInUserClient Structures & Hardware Helpers                       */
/* -------------------------------------------------------------------------- */
struct __attribute__((packed)) H6ISPSendBufferArgs {
    uint64_t callback;   /* +0x00: async completion callback */
    uint64_t refcon;     /* +0x08: async refcon */
    uint32_t surfaceID;  /* +0x10: IOSurfaceID */
    uint32_t width;      /* +0x14: frame width */
    uint32_t height;     /* +0x18: frame height */
    uint32_t format;     /* +0x1c: 0 = NV12 biplanar 4:2:0 */
    uint32_t channel;    /* +0x20: pool_id from sel 31 */
    uint32_t pad;        /* +0x24: 0 */
};

struct H6Device;
struct H6Stream;

/* Immutable callback identities: retained until the notification runloop
 * exits. Old completions must not mutate a slot belonging to a new stream. */
typedef struct H6Session H6Session;
typedef struct {
    H6Session *session;
    unsigned index;
} H6CallbackTicket;
/* Each diagnostic submission gets its own immutable identity and surface. */
#define META_BURST_LIMIT 6u
#define META_SUSTAIN_LIMIT 64u
typedef struct {
    H6Session *session;
    unsigned ordinal;
    IOSurfaceRef surface;
    uint32_t sid;
    size_t alloc_size;
} H6MetadataTicket;
#define META_RING_DEPTH 4u
#define META_RING_ARM "/private/var/tmp/skeuse_metadata_ring_v1"
#define META_WARM_ARM "/private/var/tmp/skeuse_metadata_warm_v1"
#define META_HDR_ARM "/private/var/tmp/skeuse_metadata_hdr_v1"
#define META_HDR_REQUIRE "/Library/SkeuSECameraRecovery-v1/flags/skeuse_metadata_hdr_required"
typedef struct {
    H6Session *session; unsigned index; IOSurfaceRef surface;
    uint32_t sid,last_frame,cookie; size_t alloc_size; bool pending;
} H6RingSlot;
struct H6Session {
    struct H6Stream *stream;
    H6Session *next;
    unsigned id;
    H6CallbackTicket tickets[H6_NUM_SLOTS];
    unsigned ae_readback_count;
    bool ae_readback_fault;
    bool metadata_pool_attempted;
    IOSurfaceRef metadata_surface;
    uint32_t metadata_sid;
    size_t metadata_alloc_size;
    bool metadata_submitted, metadata_completed;
    uint32_t metadata_peer_sid;
    bool metadata_peer_recycled, metadata_peer_recycle_attempted;
    bool metadata_batch_armed, metadata_fault, metadata_dense, metadata_tight, metadata_sustain;
    unsigned metadata_attempts, metadata_pairs, metadata_last_submit_frame;
    bool metadata_duplex, metadata_duplex_overlap, metadata_rolling, metadata_rolling_gap, metadata_gain;
    unsigned metadata_rolling_last_frame;
    unsigned metadata_active_ordinal;
    unsigned metadata_processed, metadata_published, metadata_paced, metadata_exposure_verified;
    bool metadata_still_intent, metadata_still_trial, metadata_still_wait;
    unsigned metadata_still_before, metadata_still_verified, metadata_still_published;
    uint64_t metadata_still_started;
    bool metadata_probe_active, metadata_probe_started;
    unsigned metadata_probe_attempts, metadata_probe_verified, metadata_probe_published;
    uint64_t metadata_probe_start_ns;
    H6MetadataTicket metadata_tickets[META_SUSTAIN_LIMIT];
    H6RingSlot ring[META_RING_DEPTH];
    bool ring_active,ring_fault,ring_hdr;
    unsigned ring_allocated,ring_submitted,ring_returned,ring_pairs,ring_missing,ring_invalid;
    unsigned ring_verified,ring_published,ring_stills,ring_paced,ring_hdr_stills;
    uint32_t ring_last_fw,ring_last_host,ring_gap_events,ring_fw_skipped;
    unsigned ring_unpaired_meta,ring_unpaired_empty,ring_stale_cookie,ring_unpaired_batch,ring_unpaired_image;
};
static unsigned meta_current_sample(const H6Session *s) {
    return s->metadata_duplex ? s->metadata_active_ordinal : s->metadata_attempts;
}
#define H6_SESSION_LIMIT 1024u
#define SWITCH_WARM_FLAG "/private/var/tmp/skeuse_camera_warm_switch_v2"
#define SWITCH_DRAIN_FLAG "/private/var/tmp/skeuse_camera_drain_switch_v4"
#define SWITCH_FAST_FLAG "/private/var/tmp/skeuse_camera_fast_switch_v4"
#define SWITCH_DRAIN_LIMIT_MS 280u
#define SWITCH_POST_STOP_LIMIT_MS 35u
#define SWITCH_HOLD_NS 750000000ULL
#define SWITCH_DRAIN_TARGET 1u
#define SWITCH_DRAIN_SAFE_MAX 2u /* retain v3 eligibility at a bounded deadline */
#include "switch_frame_check.h"
#include "unpaced_gate.h"
#include "ae_compare_gate.h"

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t pixfmt;
    int32_t  min_fps;
    int32_t  max_fps;
    CMVideoFormatDescriptionRef fmt_desc;
    CFDictionaryRef dict;
} H6FormatDesc;

#include "video_pacer.h"
#include "adaptive_pacer.h"
#include "hdr_bracket.h"
#include "hdr_camera_state.h"
#include "native_bracket_state.h"

typedef struct {
    struct H6Stream *stream;
    uint32_t         index;
    CVPixelBufferRef pb;        /* NV12 (420f/420v) DMA target for AppleH6CamIn ISP */
    IOSurfaceRef     surf;
    uint32_t         sid;
    CVPixelBufferRef bgra_pb;   /* BGRA8888 output for CA_NO_ACCEL preview + fast SW JPEG */
    IOSurfaceRef     bgra_surf;
    volatile int     in_isp;
} H6BufferSlot;

/* Trial-only aggregate counters, protected by the stream lock. All time
 * measurements are host monotonic time, not sensor exposure timestamps. */
typedef struct {
    uint64_t last_entry_ns, interval_sum_us, interval_max_us;
    uint64_t convert_sum_us, convert_max_us, callback_sum_us, callback_max_us;
    uint64_t lock_sum_us, lock_max_us, stall_max_us;
    uint64_t delivery_min_us, delivery_max_us;
    uint32_t delivery_intervals, delivery_short, delivery_long;
    uint32_t source_stride[5];
    uint32_t callbacks, intervals, conversions, enqueued, queue_full, no_buffer;
    uint32_t errors, queue_max, long_intervals, paced;
} H6Perf;

#define PREVIEW_FORMAT_MAX_KEYS 64u
typedef struct {
    CFStringRef key;
    CFTypeRef value;
    uint32_t mode;
} H6PreviewFormatKey;
typedef struct {
    H6PreviewFormatKey keys[PREVIEW_FORMAT_MAX_KEYS];
    unsigned count, attempts, repaired, failed, seen_slots;
    size_t width,height;
    uint32_t pixel_format;
    bool ready;
} H6PreviewFormat;

typedef struct H6Stream {
    struct H6Device     *dev;
    FigCaptureStreamRef  self_ref;
    uint32_t             channel; /* 0 = Rear IMX247, 1 = Front OV9762 */
    pthread_mutex_t      lock;

    H6FormatDesc         formats[5];
    int                  num_formats;
    CFArrayRef           supported_formats_array;
    int32_t              format_index;

    uint32_t             alt_w;
    uint32_t             alt_h;
    int                  color_range_set;
    int                  color_range_full;
    int32_t              min_fps;
    int32_t              max_fps;
    int                  ae_enabled;
    int                  ae_locked;
    unsigned             rear_target;
    unsigned             hdr_fixed_target, hdr_saved_target;
    unsigned             hdr_change_frame;
    bool                 hdr_failed;
    HdrCamera            hdr_camera;
    int                  awb_enabled;

    CMBufferQueueRef     preview_queue;
    CMBufferQueueRef     still_queue;
    CMVideoFormatDescriptionRef active_fmt_desc;
    H6PreviewFormat preview_format;

    uint32_t             preview_w, preview_h;
    uint32_t             out_w;
    uint32_t             out_h;
    uint32_t             out_pixfmt;
    uint32_t             pool_id;

    volatile int         running;
    bool                 draining; /* stream lock: no DMA resubmissions */
    volatile int         still_pending;
    unsigned             nh_last_still_frame; /* trace only */
    NativeBracket        native_bracket;
    uint32_t             frame_count;
    bool                 focus_window_changed;
    unsigned             focus_frames;
    unsigned             settle_frames;
    unsigned             focus_stable_samples;
    unsigned             focus_dac;
    int                  focus_position;
    uint32_t             still_count;

    H6Perf               perf;
    bool                 trial_fast, trial_pace, trial_full_photo, trial_yuv_photo, trial_yuv_video;
    uint64_t             trial_next_ns, trial_period_ns;
    bool                 trial_video_phase, trial_video_diagnostics, trial_video_adaptive;
    AdaptivePacer        adaptive_pacer;
    uint64_t             trial_last_selected_ns, trial_last_delivery_ns;
    H6BufferSlot         slots[H6_NUM_SLOTS];
    H6Session           *session;
    unsigned             startup_good, startup_bad;
    bool                 first_published;
    uint64_t             startup_ns;


    int                  setfile_loaded;
    uint16_t             hw_sensor_id;
    uint16_t             hw_mod_id;
    uint32_t             hw_sf_variant;
} H6Stream;

typedef struct H6Device {
    pthread_mutex_t       isp_lock;
    pthread_mutex_t       transition_lock; /* start/stop transaction, not held in callbacks */
    H6Session            *sessions;
    H6Session *volatile ring_callback_session;
    uint32_t ring_cookie_next;
    bool ring_context_ready;
    unsigned              sessions_created, late_callbacks;
    bool                  transition_fault, closing;
    bool                  metadata_receive_used;
    uint64_t              last_stop_ns;
    bool                  held_sensor;  /* transition lock */
    bool                  held_meta_warm;
    unsigned              held_channel;
    uint64_t              hold_deadline_ns;
    CVPixelBufferRef      held_dma[H6_NUM_SLOTS]; /* old, completed ring until new preview or full close */
    IOSurfaceRef          held_metadata[META_RING_DEPTH]; /* same lifetime, never submitted again */

    io_connect_t          conn;
    int                   isp_opened;
    int                   isp_powered;
    int                   active_stream_count;

    IONotificationPortRef notif_port;
    mach_port_t           wake_port;
    pthread_t             rl_thread;
    int                   rl_thread_started;
    volatile int          rl_ready;
    volatile int          rl_stop;
    CFRunLoopRef          rl;

    FigCaptureStreamRef   streams[H6_NUM_STREAMS];
    CFArrayRef            stream_array;
} H6Device;

static uint8_t *load_file_blob(const char *path, size_t *out_len) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        h6log("[h6isp] FAIL: open('%s') failed\n", path);
        return NULL;
    }
    int64_t sz = lseek(fd, 0, SEEK_END);
    if (sz <= 0 || sz > (16 * 1024 * 1024)) {
        h6log("[h6isp] FAIL: invalid file size %lld for '%s'\n", (long long)sz, path);
        close(fd);
        return NULL;
    }
    lseek(fd, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        h6log("[h6isp] FAIL: malloc(%lld) failed\n", (long long)sz);
        close(fd);
        return NULL;
    }
    size_t got = 0;
    while (got < (size_t)sz) {
        long r = read(fd, buf + got, (size_t)sz - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    if (got != (size_t)sz) {
        h6log("[h6isp] FAIL: short read %u/%u for '%s'\n", (unsigned)got, (unsigned)sz, path);
        free(buf);
        return NULL;
    }
    *out_len = got;
    return buf;
}

static kern_return_t isp_send_cmd_ex(io_connect_t conn, const void *cmd, size_t len,
                                     uint64_t arg3, const char *name) {
    uint64_t s_in[4] = { (uint64_t)(uintptr_t)cmd, (uint64_t)len, 0, arg3 };
    kern_return_t kr = p_IOConnectCallScalarMethod(conn, 9, s_in, 4, NULL, NULL);
    h6log("[h6isp] sel 9 (%s, %u B, arg3=0x%llx): kr=0x%08x\n",
          name, (unsigned)len, (unsigned long long)arg3, (uint32_t)kr);
    return kr;
}

static kern_return_t isp_send_cmd(io_connect_t conn, const void *cmd, size_t len, const char *name) {
    return isp_send_cmd_ex(conn, cmd, len, 0xffffffffULL, name);
}

static void on_frame_done(void *refcon, kern_return_t result, void **args, uint32_t numArgs);
static uint64_t trial_now_ns(void);
/* Caller owns stream lock; worker consumes it, including on every early return. */
#include "native_hdr_gain_values.h"
static void frame_done_locked(H6CallbackTicket *ticket,kern_return_t result,uint64_t entry_ns,uint64_t locked_ns,uint32_t metadata_frame,uint32_t metadata_exposure_us,double metadata_iso,HdrGains metadata_gains);
static int isp_open_only_locked(H6Device *dev);

static unsigned switch_ms(uint64_t from) {
    return from ? (unsigned)((trial_now_ns()-from)/1000000ULL) : 0;
}

static bool switch_new_session(H6Stream *st) {
    H6Device *dev=st->dev;
    if(dev->sessions_created>=H6_SESSION_LIMIT) {
        h6log("[mode-switch-v1] session limit; close and reopen Camera\n");
        return false;
    }
    H6Session *s=calloc(1,sizeof(*s));
    if(!s)return false;
    s->stream=st;
    s->id=++dev->sessions_created;
    s->next=dev->sessions;
    dev->sessions=s;
    for(unsigned i=0;i<H6_NUM_SLOTS;i++){
        s->tickets[i].session=s;
        s->tickets[i].index=i;
    }
    st->session=s;
    st->startup_good=st->startup_bad=0;
    st->first_published=false;
    return true;
}

/* Existing power-off/close selectors only. Never call this while another
 * stream is running. A successful user-client close is our conservative
 * ownership boundary, not proof of an undocumented firmware DMA fence.
 * Failure poisons this device instance; no new buffers are submitted. */
static bool switch_has_held_dma(H6Device *dev) {
    for(unsigned i=0;i<H6_NUM_SLOTS;i++)if(dev->held_dma[i])return true;
    for(unsigned i=0;i<META_RING_DEPTH;i++)if(dev->held_metadata[i])return true;
    return false;
}
static void switch_release_held_dma(H6Device *dev) {
    for(unsigned i=0;i<H6_NUM_SLOTS;i++) {
        if(dev->held_dma[i]) {
            p_CFRelease(dev->held_dma[i]);
            dev->held_dma[i]=NULL;
        }
    }
    unsigned meta=0;
    for(unsigned i=0;i<META_RING_DEPTH;i++)if(dev->held_metadata[i]) {
        p_CFRelease(dev->held_metadata[i]);
        dev->held_metadata[i]=NULL;++meta;
    }
    if(meta)h6log("[metadata-warm-switch-v1] retained-metadata-retired count=%u\n",meta);
}
static bool switch_close_locked(H6Device *dev) {
    if(!dev->conn)return !dev->transition_fault;
    uint64_t t=trial_now_ns();
    kern_return_t power=0, close_cmd=0, close_service;
    h6log("[mode-switch-v1] close-begin conn=0x%x\n",dev->conn);
    h6log("[mode-switch-warm-v2] close mode=cold\n");
    if(dev->isp_powered)power=p_IOConnectCallScalarMethod(dev->conn,11,NULL,0,NULL,NULL);
    h6log("[mode-switch-v1] PowerOffCamera kr=0x%08x ms=%u\n",(unsigned)power,switch_ms(t));
    if(dev->isp_opened)
        close_cmd=p_IOConnectCallScalarMethod(dev->conn,1,NULL,0,NULL,NULL);
    h6log("[mode-switch-v1] Close selector kr=0x%08x ms=%u\n",(unsigned)close_cmd,switch_ms(t));
    close_service=p_IOServiceClose(dev->conn);
    h6log("[mode-switch-v1] IOServiceClose kr=0x%08x ms=%u\n",(unsigned)close_service,switch_ms(t));
    if(!close_service) {
        dev->conn=0; dev->isp_opened=dev->isp_powered=0;
        for(unsigned c=0;c<H6_NUM_STREAMS;c++) if(dev->streams[c]){
            H6Stream *other=(H6Stream *)p_CMBaseObjectGetDerivedStorage(dev->streams[c]);
            if(other)other->setfile_loaded=0;
        }
    }
    if(power||close_cmd||close_service)dev->transition_fault=true;
    if(!dev->transition_fault)switch_release_held_dma(dev);
    return !dev->transition_fault;
}

/* A held stream has been stopped and its entire submitted ring has
 * completed. The sensor is powered but not streaming. Expiry, different
 * channel, stop/failure or finalize take the previously tested cold path. */
static bool switch_drop_hold_locked(H6Device *dev, const char *why) {
    if(!dev->held_sensor)return true;
    unsigned ch=dev->held_channel;
    dev->held_sensor=false;
    dev->held_meta_warm=false;
    h6log("[mode-switch-drain-v4] release-hold ch=%u reason=%s\n",ch,why);
    if(dev->conn && dev->isp_opened) {
        uint64_t off[3]={ch,0,0};
        kern_return_t rc=p_IOConnectCallScalarMethod(dev->conn,21,off,3,NULL,NULL);
        h6log("[mode-switch-drain-v4] held SensorPower off rc=0x%08x\n",(unsigned)rc);
    }
    return switch_close_locked(dev);
}
static unsigned switch_pending_locked(H6Stream *st) {
    unsigned n=0;
    for(unsigned i=0;i<H6_NUM_SLOTS;i++)n+=(st->slots[i].in_isp!=0);
    return n;
}
static unsigned switch_pending_mask_locked(H6Stream *st) {
    unsigned mask=0;
    for(unsigned i=0;i<H6_NUM_SLOTS;i++)if(st->slots[i].in_isp)mask|=1u<<i;
    return mask;
}
static bool switch_can_hold(bool fast, bool drain_ready, kern_return_t stop_rc, unsigned pending,
                            bool powered, int active) {
    return fast && drain_ready && stop_rc==0 && pending==0 && powered && !active;
}
/* Do not wait for transition_lock on the notification thread: start/stop
 * may be waiting for this thread to deliver completions. */
static void switch_expire_hold(H6Device *dev) {
    if(pthread_mutex_trylock(&dev->transition_lock)!=0)return;
    if(dev->held_sensor && !dev->closing &&
       (trial_now_ns()>=dev->hold_deadline_ns || access(SWITCH_FAST_FLAG,0)!=0 ||
        (dev->held_meta_warm && (access(META_WARM_ARM,0)!=0 || access(META_RING_ARM,0)!=0)))) {
        pthread_mutex_lock(&dev->isp_lock);
        (void)switch_drop_hold_locked(dev,"expired-or-disarmed");
        pthread_mutex_unlock(&dev->isp_lock);
    }
    pthread_mutex_unlock(&dev->transition_lock);
}


static void recycle_free_slots_locked(H6Stream *st) {
    H6Device *dev = st->dev;
    if (!dev || !dev->conn || !st->running || !st->session || st->draining || st->session->ring_fault) return;
    uint64_t async_ref[8];
    for (int i = 0; i < H6_NUM_SLOTS; i++) {
        H6BufferSlot *s = &st->slots[i];
        CVPixelBufferRef chk_pb = st->out_w != 4032 && !st->trial_yuv_video && s->bgra_pb ? s->bgra_pb : s->pb;
        if (!s->in_isp && s->pb && s->surf && chk_pb && p_CFGetRetainCount(chk_pb) == 1) {
            struct H6ISPSendBufferArgs arg;
            memset(&arg, 0, sizeof(arg));
            arg.callback  = (uint64_t)(uintptr_t)on_frame_done;
            arg.refcon    = (uint64_t)(uintptr_t)&st->session->tickets[i];
            arg.surfaceID = s->sid;
            arg.width     = st->out_w;
            arg.height    = st->out_h;
            arg.format    = 0;
            arg.channel   = st->pool_id;
            arg.pad       = 0;

            memset(async_ref, 0, sizeof(async_ref));
            s->in_isp = 1;
            kern_return_t kr = p_IOConnectCallAsyncMethod(
                dev->conn, 5, dev->wake_port, async_ref, 8,
                NULL, 0, &arg, sizeof(arg),
                NULL, NULL, NULL, NULL);
            if (st->session->metadata_peer_sid && st->session->metadata_peer_sid == s->sid && !st->session->metadata_peer_recycle_attempted) {
                st->session->metadata_peer_recycle_attempted=true;
                st->session->metadata_peer_recycled = kr==0;
                if(kr)st->session->metadata_fault=true;
                h6log("[metadata-receive-v2.6] peer-recycle session=%u sample=%u slot=%u sid=%u rc=0x%08x\n",
                      st->session->id,meta_current_sample(st->session),s->index,s->sid,(unsigned)kr);
            }
            if (kr != 0) {
                if(st->session->ring_active)st->session->ring_fault=true;
                /* Submission failure is ambiguous: do not re-send this
                 * surface until a completion or a full client close. */
                h6log("[mode-switch-v1] recycle quarantined slot=%d kr=0x%08x\n",i,(uint32_t)kr);
            }
        }
    }
}

/* Unique per-submission cookies, without per-frame allocation. The IOKit
 * notification loop dispatches callbacks on this device's thread. TLS
 * supplies the device without embedding mutable slot pointers in refcon.
 * Device and sessions live until the notification thread joins. */
static volatile uint32_t meta_ring_tls_state;
static uint32_t meta_ring_tls_key;
static bool meta_ring_bind_context(H6Device *dev) {
    if(__sync_bool_compare_and_swap(&meta_ring_tls_state,0u,1u)) {
        uint32_t state=pthread_key_create(&meta_ring_tls_key,NULL)==0?2u:3u;
        __sync_lock_test_and_set(&meta_ring_tls_state,state);
    } else while(meta_ring_tls_state==1u)usleep(100);
    dev->ring_context_ready=meta_ring_tls_state==2u &&
        pthread_setspecific(meta_ring_tls_key,dev)==0;
    return dev->ring_context_ready;
}
static void *isp_runloop_thread_fn(void *arg) {
    H6Device *dev = (H6Device *)arg;
    (void)meta_ring_bind_context(dev);
    dev->notif_port = p_IONotificationPortCreate(*p_kIOMasterPortDefault);
    dev->wake_port  = p_IONotificationPortGetMachPort(dev->notif_port);
    dev->rl         = p_CFRunLoopGetCurrent();
    CFRunLoopSourceRef src = p_IONotificationPortGetRunLoopSource(dev->notif_port);
    p_CFRunLoopAddSource(dev->rl, src, *p_kCFRunLoopDefaultMode);
    dev->rl_ready = 1;
    h6log("[h6isp] runloop thread ready (wake_port=0x%x)\n", dev->wake_port);

    while (!dev->rl_stop) {
        p_CFRunLoopRunInMode(*p_kCFRunLoopDefaultMode, 0.03, false);
        for (int c = 0; c < H6_NUM_STREAMS; c++) {
            if (dev->streams[c]) {
                H6Stream *st = (H6Stream *)p_CMBaseObjectGetDerivedStorage(dev->streams[c]);
                if (st && st->running) {
                    pthread_mutex_lock(&st->lock);
                    recycle_free_slots_locked(st);
                    pthread_mutex_unlock(&st->lock);
                }
            }
        }
        switch_expire_hold(dev);
    }

    if (dev->notif_port) {
        p_IONotificationPortDestroy(dev->notif_port);
        dev->notif_port = NULL;
        dev->wake_port  = 0;
    }
    dev->rl = NULL;
    h6log("[h6isp] runloop thread exiting\n");
    return NULL;
}

static int isp_ensure_runloop(H6Device *dev) {
    if (dev->rl_thread_started) return 0;
    dev->rl_ready = 0;
    dev->rl_stop  = 0;
    if (pthread_create(&dev->rl_thread, NULL, isp_runloop_thread_fn, dev) != 0) {
        h6log("[h6isp] FAIL: pthread_create for ISP runloop failed\n");
        return -1;
    }
    dev->rl_thread_started = 1;
    for (int i = 0; i < 200 && !dev->rl_ready; i++) {
        usleep(5000);
    }
    if (!dev->rl_ready || !dev->wake_port) {
        h6log("[h6isp] FAIL: ISP runloop thread did not become ready\n");
        return -1;
    }
    return 0;
}

/* Caller must hold dev->isp_lock. Open only; do not boot or configure. */
static int isp_open_only_locked(H6Device *dev) {
    if (isp_ensure_runloop(dev) != 0) return -1;
    uint64_t s_in[4];
    kern_return_t kr;
    if (!dev->isp_opened) {
        uint64_t t=trial_now_ns();
        io_service_t svc = p_IOServiceGetMatchingService(*p_kIOMasterPortDefault,
                                                         p_IOServiceMatching("AppleH6CamIn"));
        if (!svc) {
            h6log("[h6isp] FAIL: AppleH6CamIn service not found\n");
            return -1;
        }
        kr = p_IOServiceOpen(svc, mach_task_self_, 0, &dev->conn);
        p_IOObjectRelease(svc);
        if (kr != 0 || !dev->conn) {
            h6log("[h6isp] FAIL: IOServiceOpen(AppleH6CamIn) kr=0x%08x\n", (uint32_t)kr);
            return -1;
        }
        s_in[0] = 0;
        kr = p_IOConnectCallScalarMethod(dev->conn, 0, s_in, 1, NULL, NULL);
        h6log("[h6isp] IOServiceOpen conn=0x%x sel 0 (Open): kr=0x%08x\n", dev->conn, (uint32_t)kr);
        if (kr != 0) {
            p_IOServiceClose(dev->conn);
            dev->conn = 0;
            return -1;
        }
        dev->isp_opened = 1;
        h6log("[mode-switch-warm-v2] open ms=%u\n",switch_ms(t));
    }
    return 0;
}

/* Caller must hold dev->isp_lock */
static int isp_ensure_powered_locked(H6Device *dev) {
    if(isp_open_only_locked(dev)!=0)return -1;
    uint64_t s_in[4], s_out[2];
    uint32_t s_out_cnt;
    kern_return_t kr;
    uint64_t t=trial_now_ns();
    if (dev->isp_powered) {
        s_out_cnt = 1; s_out[0] = 0;
        kr = p_IOConnectCallScalarMethod(dev->conn, 4, NULL, 0, s_out, &s_out_cnt);
        if(dev->held_sensor && (kr!=0 || s_out_cnt!=1 || s_out[0]>1)) {
            h6log("[mode-switch-drain-v4] held power query ambiguous; refusing start\n");
            return -1;
        }
        if (kr == 0 && s_out[0] != 0) {
            h6log("[mode-switch-warm-v2] ISP already powered; warm reuse ms=%u\n",switch_ms(t));
            return 0;
        }
        h6log("[h6isp] ISP auto-powered-off (sel 4 kr=0x%08x powered=%llu); re-powering and reloading setfiles\n",
              (uint32_t)kr, (unsigned long long)s_out[0]);
        dev->isp_powered = 0;
        dev->held_sensor=false;
        for (int c = 0; c < H6_NUM_STREAMS; c++) {
            if (dev->streams[c]) {
                H6Stream *cst = (H6Stream *)p_CMBaseObjectGetDerivedStorage(dev->streams[c]);
                if (cst) cst->setfile_loaded = 0;
            }
        }
    }

    kr = p_IOConnectCallScalarMethod(dev->conn, 10, NULL, 0, NULL, NULL);
    h6log("[h6isp] sel 10 (ISP_PowerOnCamera #1): kr=0x%08x\n", (uint32_t)kr);
    h6log("[mode-switch-warm-v2] power-on-first ms=%u rc=0x%08x\n",switch_ms(t),(unsigned)kr);

    /* Only load firmware if sel 10 failed (e.g. 0xe00002e4 kIOReturnNotReady on cold boot).
     * When firmware is already cached in AppleH6CamIn, sel 10 returns 0 and starts async
     * power_on_hardware — calling sel 4 immediately can return 0 while powering on, and
     * calling sel 6 while powering on returns 0xe00002eb (kIOReturnAborted)! */
    if (kr != 0) {
        /* For the armed experiment, only the observed cold-boot return
         * is a reason to load firmware. Other errors are not a retry cue. */
        if(!access(SWITCH_WARM_FLAG,0) && (uint32_t)kr!=0xe00002e4u)return -1;
        uint64_t ft=trial_now_ns();
        char fw_path[256];
        snprintf(fw_path, sizeof(fw_path), "%s/adc-poseidon.bin", H6_ASSET_DIR);
        size_t fw_len = 0;
        uint8_t *fw_buf = load_file_blob(fw_path, &fw_len);
        if (!fw_buf) return -1;
        h6log("[mode-switch-warm-v2] firmware-read ms=%u bytes=%u\n",switch_ms(ft),(unsigned)fw_len);
        ft=trial_now_ns();

        s_in[0] = (uint64_t)(uintptr_t)fw_buf;
        s_in[1] = (uint64_t)fw_len;
        s_in[2] = 0;
        kr = p_IOConnectCallScalarMethod(dev->conn, 6, s_in, 3, NULL, NULL);
        h6log("[h6isp] sel 6 (ISP_LoadFirmware %u B): kr=0x%08x\n", (unsigned)fw_len, (uint32_t)kr);
        free(fw_buf);
        h6log("[mode-switch-warm-v2] firmware-load ms=%u\n",switch_ms(ft));
        if (kr != 0 && (uint32_t)kr != 0xe00002ebu) return -1;

        kr = p_IOConnectCallScalarMethod(dev->conn, 10, NULL, 0, NULL, NULL);
        h6log("[h6isp] sel 10 (ISP_PowerOnCamera #2): kr=0x%08x\n", (uint32_t)kr);
        h6log("[mode-switch-warm-v2] power-on-second cumulative-ms=%u\n",switch_ms(t));
        if (kr != 0) return -1;
    }

    unsigned polls=0;
    uint64_t pt=trial_now_ns();
    for (int i = 0; i < 30; i++) {
        polls++;
        s_out_cnt = 1; s_out[0] = 0;
        kr = p_IOConnectCallScalarMethod(dev->conn, 4, NULL, 0, s_out, &s_out_cnt);
        if (s_out[0] != 0) break;
        usleep(100000);
    }
    h6log("[h6isp] sel 4 (IsPowered after boot): kr=0x%08x powered=%llu\n",
          (uint32_t)kr, (unsigned long long)s_out[0]);
    h6log("[mode-switch-warm-v2] ready-poll ms=%u count=%u total-power-ms=%u\n",switch_ms(pt),polls,switch_ms(t));
    if(kr!=0 || !s_out[0]) {
        h6log("[mode-switch-v1] ISP did not report powered; refusing setup\n");
        return -1;
    }
    dev->isp_powered = 1;
    return 0;
}

static const char *pick_setfile(uint32_t ch, uint16_t mod_id, uint32_t sf_variant, size_t *out_exact_len) {
    uint8_t vendor = (uint8_t)(mod_id >> 4);
    if (ch == 0) {
        if (sf_variant == 2) {
            if (vendor == 3) { *out_exact_len = 0x3fa8; return "IMX247_setfile_9613_03XX.bin"; }
            *out_exact_len = 0x4050;
            return "IMX247_setfile_9611_03XX.bin";
        }
        if (vendor == 2) { *out_exact_len = 0x9e24; return "IMX247_setfile_9612_01XX.bin"; }
        if (vendor == 3) { *out_exact_len = 0x9db4; return "IMX247_setfile_9613_01XX.bin"; }
        *out_exact_len = 0x9f3c;
        return "IMX247_setfile_9611_01XX.bin";
    } else {
        *out_exact_len = 0xa7f4;
        if (vendor == 2) return "OV9762_setfile_7152_01XX.bin";
        if (vendor == 3) return "OV9762_setfile_7153_01XX.bin";
        return "OV9762_setfile_7151_01XX.bin";
    }
}

/* Caller must hold dev->isp_lock */
static int isp_ensure_setfile_locked(H6Stream *st) {
    if (st->setfile_loaded) return 0;
    uint64_t t=trial_now_ns();
    H6Device *dev = st->dev;

    uint8_t mod_params[MODULE_PARAMS_SIZE];
    memset(mod_params, 0, sizeof(mod_params));
    size_t mp_len = sizeof(mod_params);
    uint64_t s_in[3] = { st->channel, 0, 0 };
    kern_return_t kr = p_IOConnectCallMethod(dev->conn, 13, s_in, 1, NULL, 0,
                                             NULL, NULL, mod_params, &mp_len);
    h6log("[h6isp] sel 13 (GetModuleParams ch=%u): kr=0x%08x outLen=0x%x\n",
          st->channel, (uint32_t)kr, (unsigned)mp_len);

    uint32_t mp_w1 = 0, sf_var = 0;
    uint16_t sensor_id = 0, mod_id = 0;
    if (kr == 0 && mp_len >= 0x360) {
        memcpy(&mp_w1, mod_params + 4, 4);
        memcpy(&mod_id, mod_params + 10, 2);
        memcpy(&sf_var, mod_params + 0x35c, 4);
        sensor_id = (uint16_t)(mp_w1 >> 16);
        st->hw_sensor_id  = sensor_id;
        st->hw_mod_id     = mod_id;
        st->hw_sf_variant = sf_var;
        h6log("[h6isp] ch=%u ModuleParams: sensorID=0x%04x modID=0x%04x(v=%u) sfVar=%u\n",
              st->channel, sensor_id, mod_id, (unsigned)(mod_id >> 4), sf_var);
    }

    size_t exact_len = 0;
    const char *sf_name = pick_setfile(st->channel, mod_id, sf_var, &exact_len);
    char path[256];
    snprintf(path, sizeof(path), "%s/%s", H6_ASSET_DIR, sf_name);
    size_t sf_len = 0;
    uint8_t *sf_buf = load_file_blob(path, &sf_len);
    if (!sf_buf) return -1;
    if (exact_len > 0 && exact_len <= sf_len) sf_len = exact_len;

    s_in[0] = (uint64_t)(uintptr_t)sf_buf;
    s_in[1] = (uint64_t)sf_len;
    s_in[2] = st->channel;
    kr = p_IOConnectCallScalarMethod(dev->conn, 7, s_in, 3, NULL, NULL);
    h6log("[h6isp] sel 7 (LoadSetfile ch=%u %s %u B): kr=0x%08x\n",
          st->channel, sf_name, (unsigned)sf_len, (uint32_t)kr);
    free(sf_buf);
    /* 0xe00002eb (kIOReturnAborted) / 0xe00002d5 (kIOReturnBusy) means AppleH6CamIn already
     * has the setfile cached for this channel from an earlier open — treat as loaded. */
    if (kr != 0 && (uint32_t)kr != 0xe00002ebu && (uint32_t)kr != 0xe00002d5u) return -1;

    st->setfile_loaded = 1;
    h6log("[mode-switch-warm-v2] setfile ms=%u ch=%u\n",switch_ms(t),st->channel);
    return 0;
}

typedef struct {
    uint32_t cfg_idx;
    int      use_fes;
    uint32_t fes_out_w, fes_out_h;
    uint32_t fes_crop_x, fes_crop_y, fes_crop_w, fes_crop_h;
    uint32_t sc_crop_x, sc_crop_y, sc_crop_w, sc_crop_h;
} H6ISPPreset;

#include "video_wide_fov.h"
#include "video_sensor_catalog.h"
#include "native_widescreen_video.h"

static void choose_isp_preset(uint32_t ch, uint32_t out_w, uint32_t out_h, H6ISPPreset *p) {
    memset(p, 0, sizeof(*p));
    /* Check if aspect ratio is roughly 16:9 (w/h > 1.55) */
    int is_16x9 = (out_w * 100 > out_h * 155);
    if (ch == 0 && out_w == 4032) {
        p->cfg_idx = 7;
        p->sc_crop_w = 4032;
        p->sc_crop_h = 3024;
        return;
    }
    if (ch == 0) {
        if (is_16x9 && out_w <= 1280) {
            /* Proven live in M1 */
            p->cfg_idx = 5;
            p->use_fes = 1;
            p->fes_out_w = 1408; p->fes_out_h = 792;
            p->fes_crop_w = 2048; p->fes_crop_h = 1152;
            p->sc_crop_w = 1408; p->sc_crop_h = 792;
        } else if (is_16x9) {
            p->cfg_idx = 4;
            p->use_fes = 0;
            p->sc_crop_w = 2048; p->sc_crop_h = 1152;
        } else {
            /* 4:3 (all widths): always use proven binned cfgIdx=5 + FES (cfgIdx=1 unbinned 4032x3024
             * causes continuous SIF Irq=0x800 FIFO overflows and 0 frames on S8003). */
            p->cfg_idx = 5;
            p->use_fes = 1;
            p->fes_crop_x = 256; p->fes_crop_y = 0;
            p->fes_crop_w = 1536; p->fes_crop_h = 1152;
            p->fes_out_w = 1024; p->fes_out_h = 768;
            p->sc_crop_w = 1024; p->sc_crop_h = 768;
        }
    } else {
        /* Front OV9762 */
        if (is_16x9) {
            p->cfg_idx = 1;
            p->use_fes = 0;
            p->sc_crop_w = 1376; p->sc_crop_h = 776;
        } else {
            p->cfg_idx = 0;
            p->use_fes = 0;
            p->sc_crop_w = 1280; p->sc_crop_h = 960;
        }
    }
}

/* -------------------------------------------------------------------------- */
/* Frame Delivery & Buffer Recycling Callback (runs on ISP RunLoop Thread)    */
/* -------------------------------------------------------------------------- */
#include "native_hdr_trace.h"
static CFMutableDictionaryRef build_frame_metadata(H6Stream *st) {
    CFMutableDictionaryRef m = dict_create();
    if (!m) return NULL;
    int32_t reported_sid = (st->channel == 0) ? 0x0149 : 0x9760;
    if (p_kFigCaptureStreamMetadata_SensorID)
        dict_set_i32(m, *p_kFigCaptureStreamMetadata_SensorID, reported_sid);
    /* Celestial reads AEStable/AWBStable/AFStable/AFStatus/AELimitsReached via CFNumberGetValue! */
    if (p_kFigCaptureStreamMetadata_AEStable)
        dict_set_i32(m, *p_kFigCaptureStreamMetadata_AEStable, 1);
    if (p_kFigCaptureStreamMetadata_AWBStable)
        dict_set_i32(m, *p_kFigCaptureStreamMetadata_AWBStable, 1);
    if (p_kFigCaptureStreamMetadata_AFStable)
        dict_set_i32(m, *p_kFigCaptureStreamMetadata_AFStable, !(st->focus_frames));
    if (p_kFigCaptureStreamMetadata_FullyExposed)
        dict_set_i32(m, *p_kFigCaptureStreamMetadata_FullyExposed, 1);
    {
        if (p_kFigCaptureStreamMetadata_CurrentFocusPosition && !st->channel && st->focus_position >= 0)
            dict_set_i32(m, *p_kFigCaptureStreamMetadata_CurrentFocusPosition, st->focus_position);
        CFStringRef kAE = p_CFStringCreateWithCString(NULL, "AELimitsReached", kCFStringEncodingUTF8);
        if (p_kFigCaptureStreamMetadata_AFStatus)
            dict_set_i32(m, *p_kFigCaptureStreamMetadata_AFStatus, st->focus_frames ? 2 : 4);
        if (kAE) { dict_set_i32(m, kAE, 0); p_CFRelease(kAE); }
    }
    if (p_kFigCaptureStreamMetadata_ExposureTime)
        dict_set_f64(m, *p_kFigCaptureStreamMetadata_ExposureTime, 0.033);
    if (p_kFigCaptureStreamMetadata_ISOSpeedRating)
        dict_set_i32(m, *p_kFigCaptureStreamMetadata_ISOSpeedRating, 100);
    if (p_kFigCaptureStreamMetadata_Fnumber)
        dict_set_f64(m, *p_kFigCaptureStreamMetadata_Fnumber, (st->channel == 0) ? 2.2 : 2.4);
    if (p_kFigCaptureStreamMetadata_FocalLength)
        dict_set_f64(m, *p_kFigCaptureStreamMetadata_FocalLength, (st->channel == 0) ? 4.15 : 2.15);
    return m;
}

static inline uint8_t clamp_u8(int v) {
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

/* Apply only to interior still-image samples. Adjacent chroma samples
 * of the same component are two bytes apart in NV12. */
static inline int smooth_sample(const uint8_t *p, int stride, int step, int limit) {
    int center = *p, delta = 0;
    for (int r = -stride; r <= stride; r += stride) {
        for (int x = -step; x <= step; x += step) {
            int d = p[r+x] - center;
            delta += (unsigned)(d + limit) <= (unsigned)(2 * limit) ? d : 0;
        }
    }
    return center + ((delta + 4) >> 3);
}

#if TRIAL_HAVE_NEON
/* Exact integer equivalent of the established scalar coefficients. Split
 * large products so every intermediate stays in signed 16-bit range:
 * 359V = 256V + 103V, 454U = 256U + 198U,
 * -88U - 183V = -256V - 88U + 73V. */
static inline void trial_color8(uint8x8_t y, uint8x8_t u8, uint8x8_t v8,
                                uint8x8_t *b, uint8x8_t *g, uint8x8_t *r) {
    int16x8_t bias = vdupq_n_s16(128);
    int16x8_t u = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(u8)), bias);
    int16x8_t v = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(v8)), bias);
    int16x8_t yy = vreinterpretq_s16_u16(vmovl_u8(y));
    int16x8_t rv = vaddq_s16(v, vshrq_n_s16(vmulq_n_s16(v, 103), 8));
    int16x8_t bu = vaddq_s16(u, vshrq_n_s16(vmulq_n_s16(u, 198), 8));
    int16x8_t guv = vsubq_s16(vshrq_n_s16(vaddq_s16(vmulq_n_s16(u, -88),
                                                   vmulq_n_s16(v, 73)), 8), v);
    *b = vqmovun_s16(vaddq_s16(yy, bu));
    *g = vqmovun_s16(vaddq_s16(yy, guv));
    *r = vqmovun_s16(vaddq_s16(yy, rv));
}
static inline uint8x16_t trial_reverse16(uint8x16_t x) {
    return vcombine_u8(vrev64_u8(vget_high_u8(x)), vrev64_u8(vget_low_u8(x)));
}
static void trial_neon_equal(const uint8_t *y_base, const uint8_t *uv_base,
                             uint8_t *dst_base, size_t y_bpr, size_t uv_bpr,
                             size_t dst_bpr, uint32_t w, uint32_t h, int rotate180) {
    for (uint32_t row = 0; row < h; row++) {
        const uint8_t *yp = y_base + row * y_bpr;
        const uint8_t *uvp = uv_base + (row >> 1) * uv_bpr;
        uint8_t *dp = dst_base + (rotate180 ? h - 1 - row : row) * dst_bpr;
        for (uint32_t x = 0; x < w; x += 16) {
            uint8x16_t y = vld1q_u8(yp + x);
            uint8x8x2_t uv = vld2_u8(uvp + x);
            uint8x8x2_t uu = vzip_u8(uv.val[0], uv.val[0]);
            uint8x8x2_t vv = vzip_u8(uv.val[1], uv.val[1]);
            uint8x8_t b0,g0,r0,b1,g1,r1;
            trial_color8(vget_low_u8(y), uu.val[0], vv.val[0], &b0,&g0,&r0);
            trial_color8(vget_high_u8(y),uu.val[1], vv.val[1], &b1,&g1,&r1);
            uint8x16x4_t rgba;
            rgba.val[0] = vcombine_u8(b0,b1);
            rgba.val[1] = vcombine_u8(g0,g1);
            rgba.val[2] = vcombine_u8(r0,r1);
            rgba.val[3] = vdupq_n_u8(255);
            if (rotate180) {
                rgba.val[0] = trial_reverse16(rgba.val[0]);
                rgba.val[1] = trial_reverse16(rgba.val[1]);
                rgba.val[2] = trial_reverse16(rgba.val[2]);
            }
            vst4q_u8(dp + 4 * (rotate180 ? w - x - 16 : x), rgba);
        }
    }
}
#endif

/* Full-resolution NV12-to-NV12 copy into independent consumer surfaces.
 * A 180-degree rotation reverses luma pixels, and reverses chroma sampling
 * pairs (never swaps U/V). Input remains owned by the ISP ring. */
static bool trial_copy_nv12(IOSurfaceRef src, IOSurfaceRef dst,
                            uint32_t w, uint32_t h, bool rotate) {
    if (!src || !dst || (w & 1u) || (h & 1u)) return false;
    if (p_IOSurfaceLock(src, 1, NULL)) return false;
    if (p_IOSurfaceLock(dst, 0, NULL)) {
        p_IOSurfaceUnlock(src, 1, NULL);
        return false;
    }
    bool ok = true;
    for (unsigned plane=0; plane<2; plane++) {
        uint32_t rows = plane ? h/2 : h;
        const uint8_t *base = p_IOSurfaceGetBaseAddressOfPlane(src, plane);
        uint8_t *target = p_IOSurfaceGetBaseAddressOfPlane(dst, plane);
        size_t sb = p_IOSurfaceGetBytesPerRowOfPlane(src, plane);
        size_t db = p_IOSurfaceGetBytesPerRowOfPlane(dst, plane);
        if (!base || !target || sb < w || db < w ||
            p_IOSurfaceGetHeightOfPlane(src, plane) < rows ||
            p_IOSurfaceGetHeightOfPlane(dst, plane) < rows) { ok=false; break; }
        for (uint32_t y=0; y<rows; y++) {
            const uint8_t *sp = base + y*sb;
            uint8_t *dp = target + (rotate ? rows-1-y : y)*db;
            if (!rotate) { memcpy(dp,sp,w); continue; }
            uint32_t x=0;
#if TRIAL_HAVE_NEON
            for (; x+16<=w; x+=16) {
                uint8x16_t v = trial_reverse16(vld1q_u8(sp+x));
                if (plane) v = vrev16q_u8(v);
                vst1q_u8(dp+w-x-16,v);
            }
#endif
            if (!plane) {
                for (; x<w; x++) dp[w-1-x]=sp[x];
            } else {
                for (; x<w; x+=2) {
                    dp[w-2-x]=sp[x];
                    dp[w-1-x]=sp[x+1];
                }
            }
        }
    }
    p_IOSurfaceUnlock(dst, 0, NULL);
    p_IOSurfaceUnlock(src, 1, NULL);
    return ok;
}

/* Fast integer NV12 (420f/420v) -> BGRA8888 conversion (~1 ms for 640x480 on A9).
 * When rotate180 != 0 (Rear IMX247 on N69, mounted 180 deg vs N41 IMX145), writes pixels
 * rotated 180 degrees in-place during conversion at zero extra memory/pass cost. */
static void convert_nv12_to_bgra(IOSurfaceRef src_nv12, IOSurfaceRef dst_bgra,
                                 uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, int rotate180, bool fast) {
    if (!src_nv12 || !dst_bgra) return;
    p_IOSurfaceLock(src_nv12, 1 /* ReadOnly */, NULL);
    p_IOSurfaceLock(dst_bgra, 0, NULL);
    const uint8_t *y_base  = (const uint8_t *)p_IOSurfaceGetBaseAddressOfPlane(src_nv12, 0);
    const uint8_t *uv_base = (const uint8_t *)p_IOSurfaceGetBaseAddressOfPlane(src_nv12, 1);
    size_t y_bpr  = p_IOSurfaceGetBytesPerRowOfPlane(src_nv12, 0);
    size_t uv_bpr = p_IOSurfaceGetBytesPerRowOfPlane(src_nv12, 1);
    uint8_t *dst_base = (uint8_t *)p_IOSurfaceGetBaseAddress(dst_bgra);
    size_t dst_bpr = p_IOSurfaceGetBytesPerRow(dst_bgra);

    if (y_base && uv_base && dst_base) {
#if TRIAL_HAVE_NEON
        if (fast && w == sw && h == sh && (w % 16u) == 0 &&
            y_bpr >= w && uv_bpr >= w && dst_bpr >= 4u*w) {
            trial_neon_equal(y_base, uv_base, dst_base, y_bpr, uv_bpr, dst_bpr, w, h, rotate180);
            p_IOSurfaceUnlock(dst_bgra, 0, NULL);
            p_IOSurfaceUnlock(src_nv12, 1, NULL);
            return;
        }
#else
        (void)fast;
#endif
        /* Match the iOS 6 still crop coordinate space. Both axes scale
         * by 21/17. Map pixel centers, preserving the entire sensor view. */
        bool still = sw == 4032 && sh == 3024 && w == 3264 && h == 2448;
        uint8_t *lines = still ? malloc(2 * sw) : NULL;
        int cached[2] = {-1, -1};
        for (uint32_t row = 0; row < h; row++) {
            unsigned sy = still ? (row * 21 + 2) / 17 : row * sh / h;
            unsigned fy = still ? (row * 21 + 2) % 17 : 0;
            const uint8_t *yp = y_base + sy * y_bpr;
            const uint8_t *uvp = uv_base + ((sy + (fy >= 9)) >> 1) * uv_bpr;
            if (lines) {
                for (int r = sy; r <= (int)sy + 1; r++) {
                    if (cached[r & 1] == r) continue;
                    uint8_t *line = lines + (r & 1) * sw;
                    const uint8_t *src = y_base + r * y_bpr;
                    for (unsigned i = 0; i < sw; i++)
                        line[i] = r && r + 1 < (int)sh && i && i + 1 < sw ?
                            smooth_sample(src + i, y_bpr, 1, 16) : src[i];
                    cached[r & 1] = r;
                }
            }
            uint32_t dst_row = rotate180 ? (h - 1u - row) : row;
            uint32_t *dp = (uint32_t *)(dst_base + dst_row * dst_bpr);
            for (uint32_t col = 0; col < w; col += 2) {
                uint32_t x = sw == w ? col : col * sw / w;
                uint32_t x1 = sw == w ? col + 1 : (col + 1) * sw / w;
                int u = (int)uvp[x & ~1u]     - 128;
                int v = (int)uvp[x | 1u] - 128;
                int y0 = yp[x], y1 = yp[x1];
                if (still) {
                    unsigned cx = 2 * ((col / 2 * 21 + 10) / 17);
                    if (sy >= 2 && sy + 3 < sh && cx >= 2 && cx + 3 < sw) {
                        u = smooth_sample(uvp + cx, uv_bpr, 2, 24) - 128;
                        v = smooth_sample(uvp + cx + 1, uv_bpr, 2, 24) - 128;
                    }
                    if (lines) {
                        const uint8_t *a = lines + (sy & 1) * sw;
                        const uint8_t *b = lines + ((sy + 1) & 1) * sw;
                        for (unsigned j = 0; j < 2; j++) {
                            unsigned px = (col + j) * 21 + 2;
                            unsigned ix = px / 17, fx = px % 17;
                            unsigned top = a[ix] * (17-fx) + a[ix+1] * fx;
                            unsigned bot = b[ix] * (17-fx) + b[ix+1] * fx;
                            int value = (top * (17-fy) + bot * fy + 144) / 289;
                            if (j) y1 = value; else y0 = value;
                        }
                    }
                }
                int rv = (359 * v) >> 8;
                int guv = (-88 * u - 183 * v) >> 8;
                int bu = (454 * u) >> 8;

                uint32_t p0 = 0xFF000000u | ((uint32_t)clamp_u8(y0 + rv) << 16)
                                          | ((uint32_t)clamp_u8(y0 + guv) << 8)
                                          |  (uint32_t)clamp_u8(y0 + bu);
                uint32_t p1 = 0xFF000000u | ((uint32_t)clamp_u8(y1 + rv) << 16)
                                          | ((uint32_t)clamp_u8(y1 + guv) << 8)
                                          |  (uint32_t)clamp_u8(y1 + bu);
                if (rotate180) {
                    dp[w - 1u - col] = p0;
                    dp[w - 2u - col] = p1;
                } else {
                    dp[col]          = p0;
                    dp[col + 1u]     = p1;
                }
            }
        }
        free(lines);
    }
    p_IOSurfaceUnlock(dst_bgra, 0, NULL);
    p_IOSurfaceUnlock(src_nv12, 1, NULL);
}

/* -------------------------------------------------------------------------- */
/* Per-device rear-camera orientation                                         */
/* The rear sensor's physical mounting differs by 180 deg between boards. The */
/* convert path above rotates the rear channel 180 deg, which is correct for  */
/* the iPhone SE (N69: IMX247 mounted 180 deg vs the N41 IMX145 this was first */
/* ported from). On the iPhone 6s (N71/N71m) the rear module is mounted the    */
/* other way round, so that same rotation leaves the preview upside down --    */
/* there the rear channel must NOT be rotated. Probe the board at runtime      */
/* (sysctl works in the unsandboxed mediaserverd) so one shared binary is      */
/* correct on every device: default to the proven N69 behaviour and only drop  */
/* the rotation on the known 6s boards. Used for the preview and for the      */
/* full-resolution still, the two rear NV12->BGRA conversions.                */
static int h6_str_has_prefix(const char *s, const char *pfx) {
    while (*pfx) { if (*s++ != *pfx++) return 0; }
    return 1;
}

static int h6_is_6s(void) {
    static int cached = -1;                 /* -1 = not yet probed */
    if (cached >= 0) return cached;
    extern int sysctlbyname(const char *, void *, size_t *, void *, size_t);
    char buf[64];
    size_t len;
    cached = 0;                             /* default: the SE (N69) */
    len = sizeof(buf); memset(buf, 0, sizeof(buf));
    if (sysctlbyname("hw.model", buf, &len, NULL, 0) == 0 &&
        h6_str_has_prefix(buf, "N71"))      /* iPhone 6s: N71AP / N71mAP */
        cached = 1;
    len = sizeof(buf); memset(buf, 0, sizeof(buf));
    if (sysctlbyname("hw.machine", buf, &len, NULL, 0) == 0 &&
        h6_str_has_prefix(buf, "iPhone8,1")) /* iPhone 6s */
        cached = 1;
    h6log("[h6isp] iPhone 6s=%d (hw.model/hw.machine probe)\n", cached);
    return cached;
}

static int rear_needs_rotate180(void) {
    return !h6_is_6s();                     /* rear module mounted the other way on the 6s */
}

static int start_sweep(H6Stream *st) {
    struct { uint32_t reserved, opcode, channel; } focus = {0, 0x0407, 0};
    pthread_mutex_lock(&st->dev->isp_lock);
    int err = isp_send_cmd(st->dev->conn, &focus, sizeof(focus), "OneShotAF");
    pthread_mutex_unlock(&st->dev->isp_lock);
    if (!err) {
        st->settle_frames = 0;
        st->focus_frames = 1;
        st->focus_stable_samples = 0;
    }
    return err;
}

/* Sample the full-range luma plane. Leave headroom for text on dark
 * screens, with separate entry and recovery thresholds for stability. */
static unsigned rear_bias(const uint8_t *y, size_t stride, unsigned current) {
    unsigned clipped = 0, bright = 0, samples = 0;
    if (!y || stride < 4032) return current;
    for (unsigned r = 12; r < 3024; r += 25) {
        for (unsigned x = 12; x < 4032; x += 25) {
            unsigned v = y[r * stride + x];
            clipped += v >= 251;
            bright += v >= 226;
            samples++;
        }
    }
    if (clipped * 500 >= samples && current > 64)
        return current > 80 ? current - 16 : 64;
    if (bright * 500 < samples && current < 158)
        return current < 142 ? current + 16 : 158;
    return current;
}

/* Opt-in exposure-only diagnostic. The regular adaptive target is restored
 * when the request is removed. Do not alter capture or HDR capability flags. */
static unsigned hdr_read_target(void) {
    char value[8];
    int fd = open("/private/var/tmp/skeuse_hdr_bracket_target", O_RDONLY);
    if (fd < 0) return 0;
    long n = read(fd, value, sizeof(value));
    close(fd);
    return n > 0 ? hdr_parse_target(value, (size_t)n) : 0;
}

/* Caller has locked the surface and holds the existing stream lock. This
 * helper unlocks the surface on every path before making an ISP call. */
static void hdr_apply_target(H6Stream *st, H6BufferSlot *slot, unsigned request) {
    unsigned previous = st->hdr_fixed_target;
    if (request == previous) {
        if (!st->hdr_failed && st->frame_count - st->hdr_change_frame >= 30 &&
            st->frame_count % 30 == 0) {
            HDRLumaStats l = hdr_sample_luma(
                p_IOSurfaceGetBaseAddressOfPlane(slot->surf, 0),
                p_IOSurfaceGetBytesPerRowOfPlane(slot->surf, 0));
            if (l.count)
                h6log("[hdrbracket-v1] post-change-sample target=%u frame=%u mean=%u dark=%u bright=%u clipped=%u samples=%u\n",
                    request, st->frame_count, l.sum/l.count, l.dark, l.bright, l.clipped, l.count);
        }
        p_IOSurfaceUnlock(slot->surf, 1, NULL);
        return;
    }
    p_IOSurfaceUnlock(slot->surf, 1, NULL);
    if (!previous) st->hdr_saved_target = st->rear_target;
    unsigned target = request ? request : st->hdr_saved_target;
    uint32_t cmd[5] = {0, 0x0204, 0, target, 0};
    pthread_mutex_lock(&st->dev->isp_lock);
    int err = isp_send_cmd(st->dev->conn, cmd, sizeof(cmd), "HDRBracketBias");
    pthread_mutex_unlock(&st->dev->isp_lock);
    h6log("[hdrbracket-v1] request=%u command-target=%u previous=%u frame=%u status=%d\n",
        request, target, st->rear_target, st->frame_count, err);
    st->hdr_fixed_target = request;
    st->hdr_change_frame = st->frame_count;
    st->hdr_failed = err != 0;
    if (!err) st->rear_target = target;
    if (!request) {
        st->hdr_saved_target = 0;
        if (err) h6log("[hdrbracket-v1] restore failed; close and reopen Camera before another capture\n");
        else h6log("[hdrbracket-v1] automatic highlight protection resumed\n");
    }
}

/* Sparse brightness observation only; no new ISP selector, no pixel
 * modification, and no work in the video or transition drain path. */
static void ae_compare_sample(H6Stream *st,H6BufferSlot *slot,const char *kind) {
    if(!st->session || st->channel!=0 || !st->trial_full_photo || !st->trial_yuv_photo ||
       st->out_w!=4032 || st->out_h!=3024 || st->out_pixfmt!=PIXFMT_420F ||
       !st->ae_enabled || st->hdr_camera.mode || st->native_bracket.active ||
       access(AE_COMPARE_ARM,0)!=0 || access(NB_ARM,0)==0 || !slot->surf)
        return;
    if(p_IOSurfaceLock(slot->surf,1,NULL)!=0)return;
    HDRLumaStats l={0};
    if(p_IOSurfaceGetHeightOfPlane(slot->surf,0)>=3024)
        l=hdr_sample_luma(p_IOSurfaceGetBaseAddressOfPlane(slot->surf,0),
                          p_IOSurfaceGetBytesPerRowOfPlane(slot->surf,0));
    p_IOSurfaceUnlock(slot->surf,1,NULL);
    if(l.count)h6log("[ae-compare-v1] sample=%s session=%u frame=%u still=%u target=%u ae_locked=%u mean_q8=%u dark=%u bright=%u clipped=%u samples=%u real_exposure_metadata=0\n",
        kind,st->session->id,st->frame_count,st->still_count,st->rear_target,st->ae_locked,
        hdr_mean_q8(l),l.dark,l.bright,l.clipped,l.count);
}

#include "ae_readback.h"
#include "metadata_pool.h"
#include "metadata_receive.h"
#include "metadata_ring.h"
#include "preview_format.h"

static uint64_t trial_now_ns(void) {
    return (uint64_t)p_FigHostTimeToNanoseconds(mach_absolute_time());
}

#include "hdr_camera_impl.h"
#include "native_bracket_impl.h"
#include "native_hdr_roles.h"
#include "native_hdr_gains.h"
#include "native_still_isolate.h"

static void trial_add_us(uint64_t ns, uint64_t *sum, uint64_t *max) {
    uint64_t us = ns / 1000;
    *sum += us;
    if (us > *max) *max = us;
}

static void trial_report(H6Stream *st) {
    H6Perf *p = &st->perf;
    if (!p->callbacks) return;
    h6log("[camtrial] ch=%u sensor=%ux%u preview=%ux%u frame=%u callbacks=%u "
          "interval_us(avg/max)=%llu/%llu long_gt50ms=%u "
          "convert_us(avg/max)=%llu/%llu conversions=%u "
          "callback_us(avg/max)=%llu/%llu lock_us(avg/max)=%llu/%llu "
          "enqueued=%u qmax=%u qfull=%u nobuffer=%u errors=%u paced=%u\n",
          st->channel, st->out_w, st->out_h, st->preview_w, st->preview_h,
          st->frame_count, p->callbacks,
          (unsigned long long)(p->intervals ? p->interval_sum_us / p->intervals : 0),
          (unsigned long long)p->interval_max_us, p->long_intervals,
          (unsigned long long)(p->conversions ? p->convert_sum_us / p->conversions : 0),
          (unsigned long long)p->convert_max_us, p->conversions,
          (unsigned long long)(p->callback_sum_us / p->callbacks),
          (unsigned long long)p->callback_max_us,
          (unsigned long long)(p->lock_sum_us / p->callbacks),
          (unsigned long long)p->lock_max_us, p->enqueued, p->queue_max,
          p->queue_full, p->no_buffer, p->errors, p->paced);
    if (st->trial_full_photo || st->trial_yuv_video) {
        unsigned avail = 0, allocated = 0, refs[H6_NUM_SLOTS] = {0};
        for (unsigned i=0; i<H6_NUM_SLOTS; i++) {
            if (st->slots[i].bgra_pb) {
                allocated++;
                refs[i] = (unsigned)p_CFGetRetainCount(st->slots[i].bgra_pb);
                if (refs[i] == 1) avail++;
            }
        }
        h6log("[camtrial] output pool allocated=%u available=%u refs=%u,%u,%u,%u,%u,%u,%u,%u\n",
              allocated,avail,refs[0],refs[1],refs[2],refs[3],refs[4],refs[5],refs[6],refs[7]);
    }
    if (st->trial_video_diagnostics) {
        h6log("[videopace-v3] mode=%s delivered=%u intervals=%u delivery_us(min/max)=%llu/%llu short_lt25ms=%u long_gt42ms=%u\n",
              !st->trial_pace ? "native-unpaced" : st->trial_video_adaptive ? "adaptive" : st->trial_video_phase ? "phase" : "legacy",
              p->enqueued, p->delivery_intervals,
              (unsigned long long)p->delivery_min_us, (unsigned long long)p->delivery_max_us,
              p->delivery_short, p->delivery_long);
        if (st->trial_video_adaptive)
            h6log("[videopace-v3] callback bins unknown=%u ~30Hz=%u ~60Hz=%u ~120Hz=%u\n",
                  p->source_stride[0],p->source_stride[1],p->source_stride[2],p->source_stride[4]);
    }
    uint64_t last = p->last_entry_ns;
    memset(p, 0, sizeof(*p));
    p->last_entry_ns = last;
}

static void on_frame_done(void *refcon, kern_return_t result, void **args, uint32_t numArgs) {
    (void)args;
    (void)numArgs;
    H6CallbackTicket *ticket=(H6CallbackTicket *)refcon;
    if(!ticket || !ticket->session || ticket->index>=H6_NUM_SLOTS)return;
    H6Session *session=ticket->session;
    H6Stream *st=session->stream;
    uint64_t entry_ns = trial_now_ns();
    pthread_mutex_lock(&st->lock);
    uint64_t locked_ns = trial_now_ns();
    if(session->ring_active) {
        meta_ring_return_locked(session,st->slots[ticket->index].sid,false,result,args,numArgs,entry_ns,locked_ns);
        return;
    }
    frame_done_locked(ticket,result,entry_ns,locked_ns,0,0,0.0,(HdrGains){0});
}

/* Both ordinary and verified batched image completions enter the same
 * ownership, preview-copy, pacing, enqueue and recycling pipeline with
 * the stream lock already held. No synthetic async notification. */
static void frame_done_locked(H6CallbackTicket *ticket,kern_return_t result,uint64_t entry_ns,uint64_t locked_ns,uint32_t metadata_frame,uint32_t metadata_exposure_us,double metadata_iso,HdrGains metadata_gains) {
    H6Session *session=ticket->session;
    H6Stream *st=session->stream;
    H6Device *dev=st->dev;
    bool pair_published=false, pair_error=false, pair_exposure_verified=false;
    H6BufferSlot *slot=&st->slots[ticket->index];
    if(session!=st->session || !slot->in_isp) {
        if(dev->late_callbacks++<32)
            h6log("[mode-switch-v1] ignored stale/duplicate callback old=%u current=%u slot=%u result=0x%08x\n",
                session->id,st->session?st->session->id:0,ticket->index,(unsigned)result);
        pthread_mutex_unlock(&st->lock);
        return;
    }
    slot->in_isp = 0;

    /* Drain is an ownership-only phase, entered only for a rear preview
     * with no pending still or bracket. Avoid converting/publishing a
     * soon-to-be-discarded frame or issuing autofocus commands. */
    if (st->draining) {
        h6log("[mode-switch-drain-v4] buffer-return session=%u slot=%u stage=%s rc=0x%08x remaining-mask=0x%02x\n",
              session->id,ticket->index,st->running?"draining":"stopped",(unsigned)result,switch_pending_mask_locked(st));
        pthread_mutex_unlock(&st->lock);
        return;
    }
    if (!st->running) {
        pthread_mutex_unlock(&st->lock);
        return;
    }

    H6Perf *perf = &st->perf;
    perf->callbacks++;
    trial_add_us(locked_ns - entry_ns, &perf->lock_sum_us, &perf->lock_max_us);
    if (perf->last_entry_ns && entry_ns >= perf->last_entry_ns) {
        uint64_t dt = entry_ns - perf->last_entry_ns;
        trial_add_us(dt, &perf->interval_sum_us, &perf->interval_max_us);
        perf->intervals++;
        if (dt > 50000000ULL) perf->long_intervals++;
    }
    perf->last_entry_ns = entry_ns;
    if (result != 0) perf->errors++;
    bool completed = !result && st->settle_frames && --st->settle_frames == 0;
    if (st->focus_frames && result == 0) {
        unsigned age = st->focus_frames++;
        if (age % 3 == 0) {
            struct { uint32_t reserved, opcode, channel; uint16_t dac, pad; }
                sample = {0, 0x0709, 0, 0, 0};
            pthread_mutex_lock(&dev->isp_lock);
            int err = isp_send_cmd(dev->conn, &sample, sizeof(sample), "FocusDAC");
            pthread_mutex_unlock(&dev->isp_lock);
            if (!err && sample.dac == st->focus_dac)
                st->focus_stable_samples++;
            else
                st->focus_stable_samples = 0;
            st->focus_dac = sample.dac;
            if ((age >= 15 && st->focus_stable_samples >= 2) || age >= 60) {
                h6log("[h6isp] AF end age=%u dac=%u stable=%u\n", age, sample.dac, st->focus_stable_samples);
                struct { uint32_t reserved, opcode, channel, value; } pos = {0, 0x0703, 0, 0};
                pthread_mutex_lock(&dev->isp_lock);
                int pos_err = isp_send_cmd(dev->conn, &pos, sizeof(pos), "FocusPosition");
                pthread_mutex_unlock(&dev->isp_lock);
                st->focus_position = pos_err ? -1 : (int)(pos.value & 255);
                h6log("[h6isp] AF completed position=%d frame=%u\n", st->focus_position, st->frame_count);
                st->focus_frames = 0;
                st->settle_frames = 10;
            }
        }
    }
    st->frame_count++;
    if (!access(NH_ARM,0) && st->nh_last_still_frame) {
        unsigned age=st->frame_count-st->nh_last_still_frame;
        if(age==1 || age==4 || age==15 || age==30 || age==60 || age==120)
            nh_log("[nativehdr-v2] queue-observation ch=%u age_frames=%u stillQ=%ld previewQ=%ld pending=%d",
                st->channel,age,(long)p_CMBufferQueueGetBufferCount(st->still_queue),
                (long)p_CMBufferQueueGetBufferCount(st->preview_queue),st->still_pending);
    }
    if (st->channel == 0 && (st->frame_count == 1 || st->frame_count == 60))
        nh_images("frame");
    if (st->still_count && st->frame_count % 30 == 0)
        h6log("[h6isp] after still frame=%u preview=%d\n", st->frame_count, (int)p_CMBufferQueueGetBufferCount(st->preview_queue));
    if (st->frame_count <= 5 || (st->frame_count % 100) == 0 || result != 0) {
        h6log("[h6isp] ch=%u frame #%u slot=%u sid=%u result=0x%08x qcnt=%ld stillPending=%d\n",
              st->channel, st->frame_count, slot->index, slot->sid, (uint32_t)result,
              (long)p_CMBufferQueueGetBufferCount(st->preview_queue), st->still_pending);
    }

    bool video_valid = result == 0 && slot->pb && st->active_fmt_desc;
    if(video_valid && st->channel==0 && (st->trial_yuv_photo||st->trial_yuv_video) && st->startup_good<4) {
        bool good=false;
        if(slot->surf && !p_IOSurfaceLock(slot->surf,1,NULL)) {
            const uint8_t *uv=p_IOSurfaceGetBaseAddressOfPlane(slot->surf,1);
            size_t stride=p_IOSurfaceGetBytesPerRowOfPlane(slot->surf,1);
            size_t rows=p_IOSurfaceGetHeightOfPlane(slot->surf,1);
            good=switch_uv_ready(uv,stride,rows,st->out_w,st->out_h);
            p_IOSurfaceUnlock(slot->surf,1,NULL);
        }
        if(good) {
            if(!st->startup_good)
                h6log("[mode-switch-v1] first-valid session=%u frame=%u ms=%u\n",session->id,st->frame_count,switch_ms(st->startup_ns));
            st->startup_good++;
        } else {
            st->startup_bad++;
            if(st->startup_bad<=8 || st->startup_bad%30==0)
                h6log("[mode-switch-v1] invalid startup chroma session=%u frame=%u count=%u\n",session->id,st->frame_count,st->startup_bad);
            video_valid=false;
        }
    }
    if(session->ring_active && (!metadata_frame || !metadata_exposure_us || !metadata_iso ||
       session->ring_fault)) video_valid=false;
    if(video_valid && st->trial_yuv_photo &&
       (st->frame_count==1 || st->frame_count==15 || st->frame_count==30 || st->frame_count%60==0))
        ae_compare_sample(st,slot,"preview");
    if(video_valid && st->trial_yuv_photo && st->frame_count%30==0)
        ae_readback_tick(st);
    if(video_valid && st->trial_yuv_photo && st->frame_count%30==0)
        metadata_pool_tick(st);
    if(!session->ring_active && !metadata_frame && video_valid && !session->metadata_tight &&
       (session->metadata_still_intent ||
        (session->metadata_duplex && session->metadata_attempts==1u &&
         !session->metadata_completed && !session->metadata_fault &&
         st->frame_count-session->metadata_last_submit_frame==1u) ||
        (session->metadata_dense && session->metadata_attempts<META_BURST_LIMIT &&
         !session->metadata_fault && st->frame_count-session->metadata_last_submit_frame>=META_DENSE_SPACING) ||
        (st->trial_yuv_photo && st->frame_count>=60 && st->frame_count%30==0)))
        metadata_receive_tick(st);
    /* A still trial only delays ordinary capture while one metadata DMA
     * request is outstanding, within a finite frame/time budget. */
    bool still_deferred=session->metadata_still_wait && meta_still_wait_active(st,trial_now_ns());
    bool matched_still=metadata_frame && metadata_exposure_us &&
        (session->ring_active || (session->metadata_still_trial && st->still_count==session->metadata_still_before)) && st->still_pending;
    /* A measured bracket may only select the SAME verified frame that
     * enters this worker. Never carry metadata forward to a later image. */
    bool bracket_ready = (!session->ring_active || session->ring_hdr) &&
        nb_frame(st,slot,entry_ns,video_valid && (!session->ring_active ||
            (metadata_frame && session->ring_last_fw==metadata_frame && metadata_exposure_us && metadata_iso>0.0)));
    if (video_valid && !session->ring_active && !st->native_bracket.active) hc_tick(st, slot, entry_ns);
    bool phase_due;
    if (st->trial_video_adaptive) {
        phase_due = video_valid && adaptive_due(&st->adaptive_pacer, entry_ns);
        if (video_valid) perf->source_stride[st->adaptive_pacer.stride]++;
    } else {
        phase_due = st->trial_video_phase ?
            video_pacer_due(entry_ns, st->trial_next_ns, st->trial_last_selected_ns, st->trial_period_ns) :
            (!st->trial_next_ns || entry_ns >= st->trial_next_ns);
    }
    bool pace_skip = video_valid && st->trial_pace && !st->still_pending && !bracket_ready && !phase_due;
    if (pace_skip) perf->paced++;
    /* If CoreMedia already has a full preview queue, do not spend a whole
     * 12 MP NV12 copy on an image that cannot be offered. Still requests
     * are independent and always try a verified frame. */
    bool ring_backpressure=session->ring_active && video_valid && !st->still_pending &&
        !bracket_ready && !pace_skip && p_CMBufferQueueGetBufferCount(st->preview_queue)>=5;
    if(ring_backpressure)++perf->queue_full;
    if (video_valid && !pace_skip && !ring_backpressure) {
        if (st->trial_pace && st->trial_period_ns) {
            if (st->trial_video_adaptive) {
                adaptive_selected(&st->adaptive_pacer, entry_ns);
            } else if (st->trial_video_phase) {
                st->trial_next_ns = video_pacer_next(entry_ns, st->trial_next_ns, st->trial_period_ns);
                st->trial_last_selected_ns = entry_ns;
            } else if (!st->trial_next_ns || entry_ns > st->trial_next_ns + st->trial_period_ns)
                st->trial_next_ns = entry_ns + st->trial_period_ns;
            else
                st->trial_next_ns += st->trial_period_ns;
        }
        H6BufferSlot *preview = slot;
        if (st->out_w == 4032 || st->trial_yuv_video) {
            if (!st->hdr_camera.mode && !st->native_bracket.active && st->out_w == 4032 && st->rear_target && st->ae_enabled && !st->ae_locked &&
                !st->still_pending && st->frame_count % 10 == 0 &&
                slot->surf && !p_IOSurfaceLock(slot->surf, 1, NULL)) {
                unsigned request = 0;
                if (st->channel == 0 && st->out_h == 3024 &&
                    st->trial_full_photo && st->trial_yuv_photo)
                    request = hdr_read_target();
                if (request || st->hdr_fixed_target) {
                    hdr_apply_target(st, slot, request);
                } else {
                    unsigned next = rear_bias(p_IOSurfaceGetBaseAddressOfPlane(slot->surf, 0),
                        p_IOSurfaceGetBytesPerRowOfPlane(slot->surf, 0), st->rear_target);
                    p_IOSurfaceUnlock(slot->surf, 1, NULL);
                    if (next != st->rear_target) {
                        uint32_t cmd[5] = {0, 0x0204, 0, next, 0};
                        pthread_mutex_lock(&dev->isp_lock);
                        int err = isp_send_cmd(dev->conn, cmd, sizeof(cmd), "HighlightBias");
                        pthread_mutex_unlock(&dev->isp_lock);
                        h6log("[h6isp] rear target %u -> %u err=%d\n", st->rear_target, next, err);
                        st->rear_target = err ? 0 : next;
                    }
                }
            }
            preview = NULL;
            for (unsigned n = 0; n < H6_NUM_SLOTS; n++) {
                H6BufferSlot *candidate = &st->slots[(st->frame_count + n) % H6_NUM_SLOTS];
                if (candidate->bgra_pb && candidate->bgra_surf &&
                    p_CFGetRetainCount(candidate->bgra_pb) == 1) {
                    preview = candidate;
                    break;
                }
            }
        }
        CVPixelBufferRef out_pb = preview ? slot->pb : NULL;
        if (preview && preview->bgra_pb && preview->bgra_surf) {
            uint64_t before = trial_now_ns();
            bool copied = true;
            if (st->trial_yuv_photo || st->trial_yuv_video) {
                if (st->hdr_camera.holding) {
                    copied = hc_copy_fused(st, preview->bgra_surf, rear_needs_rotate180());
                    if (!copied) hc_finish(st,"publish-copy-failed",0);
                }
                if (!st->hdr_camera.holding)
                    copied = trial_copy_nv12(slot->surf, preview->bgra_surf, st->out_w, st->out_h,
                                             rear_needs_rotate180());
            } else {
                convert_nv12_to_bgra(slot->surf, preview->bgra_surf, st->preview_w, st->preview_h,
                                     st->out_w, st->out_h, (st->channel == 0) ? rear_needs_rotate180() : 0, st->trial_fast);
            }
            trial_add_us(trial_now_ns() - before, &perf->convert_sum_us, &perf->convert_max_us);
            perf->conversions++;
            if (!copied) {perf->errors++;pair_error=true;}
            out_pb = copied ? preview->bgra_pb : NULL;
        }
        /* For paced video, timestamp at callback arrival, not after the
         * expensive conversion. This is NOT an exposure timestamp. */
        int64_t ns = (st->trial_pace || st->trial_full_photo || st->trial_yuv_video) ? (int64_t)entry_ns : p_FigHostTimeToNanoseconds(mach_absolute_time());
        CMSampleTimingInfo timing;
        timing.duration              = *p_kCMTimeInvalid;
        timing.presentationTimeStamp = p_CMTimeMake(ns, 1000000000);
        timing.decodeTimeStamp       = *p_kCMTimeInvalid;

        CFMutableDictionaryRef meta = build_frame_metadata(st);

        CFIndex qcnt = p_CMBufferQueueGetBufferCount(st->preview_queue);
        if (qcnt >= 0 && (uint32_t)qcnt > perf->queue_max) perf->queue_max = (uint32_t)qcnt;
        if (!out_pb) perf->no_buffer++;
        else if (qcnt >= 5) perf->queue_full++;
        if (out_pb && qcnt < 5) {
            CMSampleBufferRef sbuf = NULL;
            OSStatus err = preview_create_sample(st, session, preview, out_pb, &timing, &sbuf);
            if (err == 0 && sbuf) {
                bool attachment_ok=true, probe_verified=false;
                bool probe=!session->ring_active && !metadata_frame && meta_preview_probe(st);
                if(probe) {
                    CFMutableDictionaryRef probe_meta=build_frame_metadata(st);
                    ++session->metadata_probe_attempts;
                    probe_verified=meta_attach_exposure_kind(session,sbuf,probe_meta,st->frame_count,
                                                               META_PROBE_EXPOSURE_US,true,0.0);
                    if(probe_meta)p_CFRelease(probe_meta);
                    if(probe_verified)++session->metadata_probe_verified;
                    else {
                        meta_probe_end(session,"attachment-failure");
                        if(meta && p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary)
                            p_CMSetAttachment(sbuf,*p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary,
                                              meta,kCMAttachmentMode_ShouldPropagate);
                        else attachment_ok=false;
                    }
                } else if(metadata_frame && !session->metadata_still_trial) {
                    /* The matched preview and independently constructed
                     * still sample may each use this exact measurement.
                     * An actual HDR bracket frame is still a valid
                     * preview; only the custom fusion path is excluded. */
                    attachment_ok=(session->ring_active ? session->ring_last_fw==metadata_frame : st->frame_count==metadata_frame) && (session->ring_active || !st->still_pending) &&
                        !st->hdr_camera.mode && !st->hdr_camera.holding &&
                        (session->ring_hdr || (!bracket_ready && !st->native_bracket.active)) &&
                        meta_attach_exposure_kind(session,sbuf,meta,metadata_frame,metadata_exposure_us,false,
                                                  (session->ring_active || session->metadata_sustain || (session->metadata_rolling && !session->metadata_gain))?metadata_iso:0.0);
                    pair_exposure_verified=attachment_ok;
                    if(attachment_ok){++session->metadata_exposure_verified;if(session->ring_active)++session->ring_verified;}
                    else {
                        pair_error=true;
                        h6log("[metadata-receive-v2.6] exposure-refused session=%u sample=%u frame=%u; preview-not-enqueued\n",
                              session->id,meta_current_sample(session),metadata_frame);
                    }
                } else if (meta && p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary) {
                    p_CMSetAttachment(sbuf, *p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary,
                                      meta, kCMAttachmentMode_ShouldPropagate);
                }
                /* Do not enqueue an unverified altered attachment. Its
                 * image slot will still recycle through the normal path. */
                if(attachment_ok) {
                    OSStatus qerr = p_CMBufferQueueEnqueue(st->preview_queue, sbuf);
                    if (qerr == 0) {
                        perf->enqueued++;
                        if(metadata_frame)pair_published=true;
                        if(probe_verified)++session->metadata_probe_published;
                        if(!st->first_published) {
                            st->first_published=true;
                            if(switch_has_held_dma(dev)) {
                                /* The previous ring had zero pending callbacks.
                                 * Keep IDs alive through the new successful enqueue. */
                                switch_release_held_dma(dev);
                                h6log("[mode-switch-drain-v4] previous DMA ring retired on new preview\n");
                            }
                            h6log("[mode-switch-v1] first-published session=%u ch=%u frame=%u start_ms=%u switch_ms=%u rejected=%u\n",
                                  session->id,st->channel,st->frame_count,switch_ms(st->startup_ns),switch_ms(dev->last_stop_ns),st->startup_bad);
                        }
                        if (st->hdr_camera.holding) hc_published(st);
                        if (st->trial_video_diagnostics) {
                            uint64_t last = st->trial_last_delivery_ns;
                            if (last && entry_ns >= last) {
                                uint64_t ns = entry_ns - last;
                                uint64_t us = ns / 1000;
                                if (!perf->delivery_intervals || us < perf->delivery_min_us) perf->delivery_min_us = us;
                                if (us > perf->delivery_max_us) perf->delivery_max_us = us;
                                perf->delivery_intervals++;
                                if (ns < 25000000ULL) perf->delivery_short++;
                                if (ns > 42000000ULL) perf->delivery_long++;
                            }
                            st->trial_last_delivery_ns = entry_ns;
                        }
                    } else {perf->errors++;pair_error=true;if(probe)meta_probe_end(session,"enqueue-failure");}
                    if (st->frame_count <= 5 || qerr != 0) {
                        h6log("[h6isp] ch=%u preview enqueue frame #%u -> err=%d\n",
                              st->channel, st->frame_count, (int)qerr);
                    }
                } else perf->errors++;
                p_CFRelease(sbuf);
            } else {
                perf->errors++;pair_error=true;
                h6log("[h6isp] FAIL: CMSampleBufferCreateForImageBuffer preview err=%d\n", (int)err);
            }
        }

        /* A ready HDR frame is independent of preview availability.
         * Copy directly from the still-owned ISP slot into a fresh buffer. */
        if (bracket_ready) {
            st->still_pending = 0;
            bool measured=st->native_bracket.measured!=0;
            /* Never share the preview's (already mutated and possibly
             * published) metadata dictionary with the bracket still. */
            CFMutableDictionaryRef bracket_meta=measured?build_frame_metadata(st):meta;
            OSStatus rc=nb_deliver_isolated(st,slot,&timing,bracket_meta,session,
                metadata_frame,metadata_exposure_us,metadata_iso,metadata_gains);
            if(measured && bracket_meta)p_CFRelease(bracket_meta);
            if(!rc){++st->still_count;if(measured)++session->ring_hdr_stills;}
            nb_published(st,(int)rc);
        } else if (st->still_pending && out_pb && !still_deferred) {
            if(!session->ring_active){st->still_pending = 0;st->still_count++;}
            CMSampleBufferRef still_sbuf = NULL;
            CVPixelBufferRef photo_pb = NULL;
            CMVideoFormatDescriptionRef photo_desc = NULL;
            if (st->out_w == 4032 && !st->trial_full_photo) {
                CFMutableDictionaryRef attrs = dict_create();
                CFMutableDictionaryRef props = dict_create();
                p_CFDictionarySetValue(attrs, *p_kCVPixelBufferIOSurfacePropertiesKey, props);
                bool native = access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_native12", 0) == 0;
                uint32_t pw = native ? 4032 : 3264, ph = native ? 3024 : 2448;
                /* Native is opt-in. On failure, retry the established 8 MP path. */
                for (unsigned attempt = 0; attempt < (native ? 2u : 1u); attempt++) {
                    uint64_t before = trial_now_ns();
                    OSStatus alloc = p_CVPixelBufferCreate(NULL, pw, ph, 0x42475241, attrs, &photo_pb);
                    IOSurfaceRef target = photo_pb ? p_CVPixelBufferGetIOSurface(photo_pb) : NULL;
                    if (alloc == 0 && target) {
                        convert_nv12_to_bgra(slot->surf, target, pw, ph, 4032, 3024, rear_needs_rotate180(), false);
                        alloc = p_CMVideoFormatDescriptionCreateForImageBuffer(NULL, photo_pb, &photo_desc);
                    }
                    h6log("[camtrial] still request=%s actual=%ux%u ready=%d err=%d processing_us=%llu\n",
                          native ? "native12" : "standard8", pw, ph, photo_desc != NULL,
                          (int)alloc, (unsigned long long)((trial_now_ns() - before) / 1000));
                    if (alloc == 0 && photo_desc) break;
                    if (photo_desc) { p_CFRelease(photo_desc); photo_desc = NULL; }
                    if (photo_pb) { p_CFRelease(photo_pb); photo_pb = NULL; }
                    pw = 3264; ph = 2448;
                }
                p_CFRelease(props);
                p_CFRelease(attrs);
                if (!photo_desc) h6log("[camtrial] WARNING still falls back to preview buffer\n");
            }
            if(!access(NH_ARM,0)){
                CVPixelBufferRef actual=photo_desc ? photo_pb : out_pb;
                nh_log("[nativehdr-v2] still-sample ch=%u frame=%u dims=%lux%lu format=0x%08x pts=%lld/%d realExposureMetadata=0 metadataAttachmentAvailable=%d",
                       st->channel,st->frame_count,
                       (unsigned long)(p_CVPixelBufferGetWidth&&actual?p_CVPixelBufferGetWidth(actual):0),
                       (unsigned long)(p_CVPixelBufferGetHeight&&actual?p_CVPixelBufferGetHeight(actual):0),
                       p_CVPixelBufferGetPixelFormatType&&actual?p_CVPixelBufferGetPixelFormatType(actual):0,
                       (long long)timing.presentationTimeStamp.value,(int)timing.presentationTimeStamp.timescale,
                       !!(meta && p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary));
                unsigned budget=128;
                nh_dump_tree(meta,"still-metadata","Metadata",0,&budget,0);
            }
            bool uses_converted_photo=photo_desc!=NULL;
            OSStatus err = photo_desc ? p_CMSampleBufferCreateForImageBuffer(
                NULL, photo_pb, true, NULL, NULL, photo_desc, &timing, &still_sbuf) :
                preview_create_sample(st, session, preview, out_pb, &timing, &still_sbuf);
            if (photo_desc) p_CFRelease(photo_desc);
            if (photo_pb) p_CFRelease(photo_pb);
            if (err == 0 && still_sbuf) {
                bool real_still_exposure=false;
                if(matched_still && (session->ring_active ? session->ring_last_fw==metadata_frame : st->frame_count==metadata_frame) &&
                   !st->hdr_camera.mode && !st->hdr_camera.holding &&
                   !st->native_bracket.active && st->trial_full_photo && st->trial_yuv_photo &&
                   !uses_converted_photo) {
                    /* A separate still dictionary is never shared with the
                     * already-enqueued preview. On verification failure use
                     * the original baseline dictionary and deliver anyway. */
                    CFMutableDictionaryRef still_meta=build_frame_metadata(st);
                    real_still_exposure=meta_attach_exposure_kind(session,still_sbuf,still_meta,
                                                            metadata_frame,metadata_exposure_us,false,metadata_iso);
                    if(still_meta)p_CFRelease(still_meta);
                    if(real_still_exposure)++session->metadata_still_verified;
                    else {
                        session->metadata_fault=true;
                        h6log("[metadata-receive-v2.6] still-attachment-fallback session=%u frame=%u\n",
                              session->id,metadata_frame);
                    }
                }
                if (!session->ring_active && !real_still_exposure && meta && p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary) {
                    p_CMSetAttachment(still_sbuf, *p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary,
                                      meta, kCMAttachmentMode_ShouldPropagate);
                }
                bool observe = access(NH_ARM,0)==0;
                CFIndex before_count=observe?p_CMBufferQueueGetBufferCount(st->still_queue):-1;
                OSStatus qerr = (session->ring_active && !real_still_exposure) ? -1 : p_CMBufferQueueEnqueue(st->still_queue, still_sbuf);
                if(session->ring_active && !qerr){st->still_pending=0;++st->still_count;++session->ring_stills;}
                if(session->ring_active && qerr)h6log(RING_LOG " still-deferred session=%u frame=%u rc=%d\n",session->id,st->frame_count,(int)qerr);
                if(session->metadata_still_trial && st->still_count==session->metadata_still_before+1u) {
                    if(real_still_exposure && !qerr)++session->metadata_still_published;
                    if(qerr)session->metadata_fault=true;
                    h6log("[metadata-receive-v2.6] still-enqueue session=%u frame=%u fw_frame=%u measured_us=%u verified=%u rc=%d fallback=%u\n",
                          session->id,st->frame_count,metadata_frame,real_still_exposure?metadata_exposure_us:0,
                          real_still_exposure,(int)qerr,!real_still_exposure);
                }
                if(observe) {
                    st->nh_last_still_frame=st->frame_count;
                    nh_log("[nativehdr-v2] still-queue ch=%u frame=%u before=%ld after=%ld rc=%d",st->channel,
                        st->frame_count,(long)before_count,(long)p_CMBufferQueueGetBufferCount(st->still_queue),(int)qerr);
                }
                if(!qerr && st->trial_yuv_photo)ae_compare_sample(st,slot,"still");
                h6log("[h6isp] ch=%u STILL #%u enqueued on frame #%u -> err=%d\n",
                      st->channel, st->still_count, st->frame_count, (int)qerr);
                nh_log("still-enqueue ch=%u still=%u frame=%u rc=%d", st->channel,
                       st->still_count, st->frame_count, (int)qerr);
                p_CFRelease(still_sbuf);
            } else {
                h6log("[h6isp] FAIL: CMSampleBufferCreateForImageBuffer still err=%d\n", (int)err);
                nh_log("still-create failed rc=%d", (int)err);
            }
        }

        if (meta) p_CFRelease(meta);
    }

    if(session->ring_active) {
        if(pair_published)++session->ring_published;
        if(pace_skip)++session->ring_paced;
        if(st->frame_count%120u==0 || (metadata_frame && st->frame_count<=5)) {
            meta_ring_report(session,"progress");
            preview_format_report(st,session,"progress");
        }
    } else if(metadata_frame) {
        ++session->metadata_processed;
        if(pair_published)++session->metadata_published;
        if(pace_skip)++session->metadata_paced;
        if(pair_error || !video_valid || st->frame_count!=metadata_frame)session->metadata_fault=true;
        h6log("[metadata-receive-v2.6] pair-processed session=%u sample=%u sid=%u fw_frame=%u host_frame=%u published=%u paced=%u valid=%u error=%u exposure_verified=%u exposure_us=%u\n",
              session->id,meta_current_sample(session),slot->sid,metadata_frame,st->frame_count,pair_published,pace_skip,video_valid,pair_error,pair_exposure_verified,metadata_exposure_us);
    }
    /* Recycle any free slots back to the ISP */
    recycle_free_slots_locked(st);
    /* Conservative rolling-gap recovery: only after ALL submitted metadata
     * have returned, been validated, published, and recycled. Keep every
     * previous ticket/surface retained until the usual cold-close boundary.
     * Switch to the already-proven single-outstanding alternating scheduler,
     * never issue another overlap or recover from an actual fault. */
    if(session->metadata_rolling && !session->metadata_gain &&
       session->metadata_duplex_overlap && session->metadata_rolling_gap &&
       !session->metadata_fault && video_valid && session->metadata_completed &&
       session->metadata_peer_recycled && session->metadata_attempts<META_ROLLING_LIMIT &&
       session->metadata_pairs==session->metadata_attempts &&
       session->metadata_processed==session->metadata_attempts &&
       session->metadata_published==session->metadata_attempts &&
       session->metadata_exposure_verified==session->metadata_attempts) {
        h6log("[metadata-receive-v2.6] rolling-fallback session=%u drained=%u host_frame=%u outstanding=0 next=single spacing=2\n",
              session->id,session->metadata_attempts,st->frame_count);
        session->metadata_rolling=false;session->metadata_duplex=false;
        session->metadata_sustain=true;session->metadata_tight=true;
    }
    /* Tight mode alone can submit after the matched worker has finished
     * publishing and the previous image was successfully returned to ISP.
     * The completed metadata surface and ticket remain retained. */
    if(session->metadata_tight && video_valid && !session->metadata_fault &&
       session->metadata_attempts<meta_request_cap(session) && session->metadata_completed &&
       session->metadata_peer_recycled &&
       st->frame_count-session->metadata_last_submit_frame>=META_TIGHT_SPACING)
        metadata_receive_tick(st);
    /* Refill the two-deep rolling pipeline only after the previous exact
     * image has been published and recycled, with one older DMA pending.
     * No refill from a normal callback except the initial duplex overlap. */
    if(session->metadata_rolling && metadata_frame && video_valid &&
       !session->metadata_fault && !session->metadata_rolling_gap &&
       session->metadata_attempts<meta_request_cap(session) &&
       session->metadata_duplex_overlap && session->metadata_peer_recycled &&
       session->metadata_attempts==session->metadata_pairs+1u &&
       session->metadata_processed==session->metadata_pairs &&
       session->metadata_published==session->metadata_pairs &&
       session->metadata_exposure_verified==session->metadata_pairs &&
       st->frame_count-session->metadata_last_submit_frame==1u)
        metadata_receive_tick(st);
    trial_add_us(trial_now_ns() - entry_ns, &perf->callback_sum_us, &perf->callback_max_us);
    if (perf->callbacks >= 30) trial_report(st);
    CFMutableDictionaryRef info = completed ? build_frame_metadata(st) : NULL;
    pthread_mutex_unlock(&st->lock);
    if (completed && p_kFigCaptureStreamNotification_AFOperationCompleted)
        p_CMNotificationCenterPostNotification(p_FigCaptureDeviceGetNotificationCenter(),
            *p_kFigCaptureStreamNotification_AFOperationCompleted, st->self_ref, info);
    if (info) p_CFRelease(info);
}

/* -------------------------------------------------------------------------- */
/* Stream Start / Stop                                                        */
/* -------------------------------------------------------------------------- */
static OSStatus h6_stream_start(FigCaptureStreamRef streamRef) {
    H6Stream *st = (H6Stream *)p_CMBaseObjectGetDerivedStorage(streamRef);
    if (!st || !st->dev) return kFigBaseObjectError_InvalidParameter;
    H6Device *dev = st->dev;

    h6log("[h6isp] === StreamStart ch=%u fmtIdx=%d alt=%ux%u ===\n",
          st->channel, st->format_index, st->alt_w, st->alt_h);

    pthread_mutex_lock(&dev->transition_lock);
    pthread_mutex_lock(&st->lock);
    if (st->running) {
        pthread_mutex_unlock(&st->lock);
        pthread_mutex_unlock(&dev->transition_lock);
        h6log("[h6isp] StreamStart ch=%u already running\n", st->channel);
        return 0;
    }
    if(dev->transition_fault || dev->closing || dev->active_stream_count) {
        h6log("[mode-switch-v1] refusing start fault=%u closing=%u active=%d\n",
             dev->transition_fault,dev->closing,dev->active_stream_count);
        pthread_mutex_unlock(&st->lock);
        pthread_mutex_unlock(&dev->transition_lock);
        return -1;
    }
    st->startup_ns=trial_now_ns();
    st->draining=false;
    h6log("[mode-switch-v1] start-begin ch=%u fmt=%d since-stop-begin-ms=%u\n",
        st->channel,st->format_index,switch_ms(dev->last_stop_ns));

    int idx = st->format_index;
    if (idx < 0 || idx >= st->num_formats) idx = 0;
    H6FormatDesc *fmt = &st->formats[idx];

    uint32_t out_w = (st->alt_w > 0 && st->alt_h > 0) ? ((st->alt_w + 1u) & ~1u) : fmt->width;
    uint32_t out_h = (st->alt_w > 0 && st->alt_h > 0) ? ((st->alt_h + 1u) & ~1u) : fmt->height;
    bool full_requested = st->channel == 0 &&
        access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_fullstream", 0) == 0 &&
        (idx == 4 || (idx == 0 && out_w * 100u <= out_h * 155u));
    /* Cap rear 4:3 high-res still format (3264x2448) to 1024x768 (native FES output) so
     * 8x NV12+BGRA ring slots stay within 32-bit mediaserverd memory & avoid SIF overflow. */
    if (st->channel == 0 && out_w > 1920 && !full_requested) {
        h6log("[h6isp] clamping ch=0 out %ux%u -> 1024x768 (proven cfgIdx=5+FES)\n", out_w, out_h);
        out_w = 1024;
        out_h = 768;
    }
    uint32_t out_pf = st->color_range_set
                          ? (st->color_range_full ? PIXFMT_420F : PIXFMT_420V)
                          : fmt->pixfmt;

    st->rear_target = 0;
    /* No retained capture storage survives a stopped/restarted stream. */
    hc_release(&st->hdr_camera);
    memset(&st->hdr_camera,0,sizeof(st->hdr_camera));
    st->hdr_fixed_target = st->hdr_saved_target = st->hdr_change_frame = 0;
    st->hdr_failed = false;
    st->ae_locked = 0;
    st->preview_w = out_w;
    st->preview_h = out_h;
    bool photo = st->channel == 0 && (full_requested || (out_w == 640 && out_h == 480));
    int slots = photo ? 4 : H6_NUM_SLOTS;
    st->trial_full_photo = full_requested;
    st->trial_yuv_photo = full_requested &&
        access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_yuvphoto", 0) == 0;
    /* Opt-in rear 1080p NV12 consumer path. Preserve photo and front
     * camera behavior and use independent, retention-checked outputs. */
    st->trial_yuv_video = st->channel == 0 && !full_requested &&
        out_w == 1920 && out_h == 1080 &&
        access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_yuvvideo", 0) == 0;
    if (photo) {
        out_w = 4032;
        out_h = 3024;
    }
    /* Full frames are already produced by cfgIdx 7. In this opt-in
     * experiment, publish them to the continuous output instead of
     * downsampling to the 640x480 preview that Celestial captures from.
     * Limit independent BGRA allocations to three. */
    int bgra_slots = H6_NUM_SLOTS;
    if (full_requested) {
        st->preview_w = out_w;
        st->preview_h = out_h;
        out_pf = PIXFMT_420F;
        bgra_slots = st->trial_yuv_photo ? 8 : 3;
    }
    st->out_w      = out_w;
    st->out_h      = out_h;
    st->out_pixfmt = out_pf;
    st->focus_frames = 0;
    st->focus_position = -1;
    st->settle_frames = 0;
    st->frame_count = 0;
    st->nh_last_still_frame = 0;
    memset(&st->native_bracket,0,sizeof(st->native_bracket));
    memset(&st->perf, 0, sizeof(st->perf));
    bool video_shape = out_w * 100u > out_h * 155u;
    st->trial_fast = TRIAL_HAVE_NEON && (full_requested || (video_shape &&
                     access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_fast", 0) == 0));
    /* Keep the proven v4 pool and photo path; only change the delivery
     * budget. The native-rate trial removes the software gate, not the
     * ISP's exposure-dependent cadence. Limit the new options to NV12. */
    bool native_rate = st->trial_yuv_photo &&
        access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_photo_rate_native", 0) == 0;
    bool rate20 = st->trial_yuv_photo &&
        access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_photo_rate20", 0) == 0;
    st->trial_pace = (full_requested && !native_rate) || (video_shape &&
                     access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_pace", 0) == 0);
    uint32_t fps = full_requested ? (rate20 ? 20u : 15u) :
        ((st->max_fps > 0 && st->max_fps <= 30) ? (uint32_t)st->max_fps : 30u);
    st->trial_period_ns = (uint64_t)1000000000ULL / fps;
    st->trial_next_ns = 0;
    st->trial_last_selected_ns = 0;
    st->trial_last_delivery_ns = 0;
    /* Only the exact established rear NV12 1080p video path, never photo or front camera. */
    st->trial_video_diagnostics = st->channel == 0 && out_w == 1920 && out_h == 1080 &&
                                  !full_requested && st->trial_yuv_video && st->trial_pace && fps == 30;
    st->trial_video_phase = st->trial_video_diagnostics &&
        access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_video_legacy_pace", 0) != 0;
    st->trial_video_adaptive = st->trial_video_phase &&
        access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_video_pacing_v3_phase", 0) != 0;
    memset(&st->adaptive_pacer, 0, sizeof(st->adaptive_pacer));
    h6log("[videopace-v3] start mode=%s diagnostics=%u\n",
          st->trial_video_adaptive ? "adaptive" : st->trial_video_phase ? "phase" : "legacy",
          st->trial_video_diagnostics);
    h6log("[camtrial] video-v3 start ch=%u sensor=%ux%u preview=%ux%u requested_fps=%d..%d fast=%d pace=%d target=%u fullphoto=%d nv12slots=%d outputslots=%d yuvphoto=%d yuvvideo=%d\n",
          st->channel, out_w, out_h, st->preview_w, st->preview_h, st->min_fps, st->max_fps,
          st->trial_fast, st->trial_pace, native_rate ? 0u : fps, full_requested, slots, bgra_slots, st->trial_yuv_photo, st->trial_yuv_video);
    st->focus_window_changed = false;
    st->still_pending = 0;

    preview_format_clear(st);
    if (st->active_fmt_desc) {
        p_CFRelease(st->active_fmt_desc);
        st->active_fmt_desc = NULL;
    }

    /* Allocate CVPixelBuffer (IOSurface NV12) ring slots BEFORE SetOutputFormat so
     * we can read the exact CoreVideo/IOSurface plane strides and match them in 0x0b01. */
    CFMutableDictionaryRef pb_attrs = dict_create();
    CFMutableDictionaryRef io_props = dict_create();
    dict_set_i32(pb_attrs, *p_kCVPixelBufferWidthKey, (int32_t)out_w);
    dict_set_i32(pb_attrs, *p_kCVPixelBufferHeightKey, (int32_t)out_h);
    dict_set_i32(pb_attrs, *p_kCVPixelBufferPixelFormatTypeKey, (int32_t)out_pf);
    dict_set_i32(pb_attrs, *p_kCVPixelBufferBytesPerRowAlignmentKey, 64);
    p_CFDictionarySetValue(pb_attrs, *p_kCVPixelBufferIOSurfacePropertiesKey, io_props);

    uint32_t stride_y  = (out_w + 63u) & ~63u;
    uint32_t stride_uv = stride_y;

    for (int i = 0; i < slots; i++) {
        CVPixelBufferRef pb = NULL;
        OSStatus perr = p_CVPixelBufferCreate(NULL, out_w, out_h, out_pf, pb_attrs, &pb);
        if (perr != 0 || !pb) {
            h6log("[h6isp] FAIL: CVPixelBufferCreate[%d] %ux%u err=%d\n", i, out_w, out_h, (int)perr);
            p_CFRelease(io_props);
            p_CFRelease(pb_attrs);
            for (int j = 0; j < i; j++) {
                if (st->slots[j].pb) { p_CFRelease(st->slots[j].pb); st->slots[j].pb = NULL; }
                st->slots[j].surf = NULL;
                st->slots[j].sid  = 0;
            }
            pthread_mutex_unlock(&st->lock);
            pthread_mutex_unlock(&dev->transition_lock);
            return perr ? perr : kFigBaseObjectError_AllocationFailed;
        }
        /* Attach colorimetry */
        if (p_kCVImageBufferYCbCrMatrixKey) {
            CFStringRef *mat = (out_h >= 720 && p_kCVImageBufferYCbCrMatrix_ITU_R_709_2)
                                   ? p_kCVImageBufferYCbCrMatrix_ITU_R_709_2
                                   : p_kCVImageBufferYCbCrMatrix_ITU_R_601_4;
            if (mat && *mat)
                p_CVBufferSetAttachment(pb, *p_kCVImageBufferYCbCrMatrixKey, *mat, kCVAttachmentMode_ShouldPropagate);
        }
        if (p_kCVImageBufferColorPrimariesKey && p_kCVImageBufferColorPrimaries_ITU_R_709_2) {
            p_CVBufferSetAttachment(pb, *p_kCVImageBufferColorPrimariesKey,
                                    *p_kCVImageBufferColorPrimaries_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
        }
        if (p_kCVImageBufferTransferFunctionKey && p_kCVImageBufferTransferFunction_ITU_R_709_2) {
            p_CVBufferSetAttachment(pb, *p_kCVImageBufferTransferFunctionKey,
                                    *p_kCVImageBufferTransferFunction_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
        }

        IOSurfaceRef surf = p_CVPixelBufferGetIOSurface(pb);
        uint32_t sid = surf ? p_IOSurfaceGetID(surf) : 0;
        st->slots[i].stream    = st;
        st->slots[i].index     = (uint32_t)i;
        st->slots[i].pb        = pb;
        st->slots[i].surf      = surf;
        st->slots[i].sid       = sid;
        st->slots[i].bgra_pb   = NULL;
        st->slots[i].bgra_surf = NULL;
        st->slots[i].in_isp    = 0;

        if (i == 0 && surf) {
            size_t b0 = p_IOSurfaceGetBytesPerRowOfPlane(surf, 0);
            size_t b1 = p_IOSurfaceGetBytesPerRowOfPlane(surf, 1);
            if (b0 > 0) stride_y  = (uint32_t)b0;
            if (b1 > 0) stride_uv = (uint32_t)b1;
            h6log("[h6isp] ch=%u slot[0] sid=%u %ux%u pf=0x%08x p0=%ux%u(bpr=%u) p1=%ux%u(bpr=%u)\n",
                  st->channel, sid, out_w, out_h, out_pf,
                  (unsigned)p_IOSurfaceGetWidthOfPlane(surf, 0),
                  (unsigned)p_IOSurfaceGetHeightOfPlane(surf, 0), stride_y,
                  (unsigned)p_IOSurfaceGetWidthOfPlane(surf, 1),
                  (unsigned)p_IOSurfaceGetHeightOfPlane(surf, 1), stride_uv);
        }
    }
    for (int i = 0; i < bgra_slots; i++) {
        /* Allocate an independent BGRA preview buffer */
        CFMutableDictionaryRef bgra_attrs = dict_create();
        dict_set_i32(bgra_attrs, *p_kCVPixelBufferWidthKey, (int32_t)st->preview_w);
        dict_set_i32(bgra_attrs, *p_kCVPixelBufferHeightKey, (int32_t)st->preview_h);
        uint32_t consumer_pf = st->trial_yuv_photo ? PIXFMT_420F :
            (st->trial_yuv_video ? out_pf : 0x42475241u);
        dict_set_i32(bgra_attrs, *p_kCVPixelBufferPixelFormatTypeKey, (int32_t)consumer_pf);
        dict_set_i32(bgra_attrs, *p_kCVPixelBufferBytesPerRowAlignmentKey, 64);
        p_CFDictionarySetValue(bgra_attrs, *p_kCVPixelBufferIOSurfacePropertiesKey, io_props);
        CVPixelBufferRef bpb = NULL;
        if (p_CVPixelBufferCreate(NULL, st->preview_w, st->preview_h, consumer_pf, bgra_attrs, &bpb) == 0 && bpb) {
            st->slots[i].bgra_pb   = bpb;
            st->slots[i].bgra_surf = p_CVPixelBufferGetIOSurface(bpb);
            if (st->trial_yuv_photo || st->trial_yuv_video) {
                if (p_kCVImageBufferYCbCrMatrixKey && p_kCVImageBufferYCbCrMatrix_ITU_R_709_2 &&
                    *p_kCVImageBufferYCbCrMatrix_ITU_R_709_2)
                    p_CVBufferSetAttachment(bpb, *p_kCVImageBufferYCbCrMatrixKey,
                        *p_kCVImageBufferYCbCrMatrix_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
                if (p_kCVImageBufferColorPrimariesKey && p_kCVImageBufferColorPrimaries_ITU_R_709_2)
                    p_CVBufferSetAttachment(bpb, *p_kCVImageBufferColorPrimariesKey,
                        *p_kCVImageBufferColorPrimaries_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
                if (p_kCVImageBufferTransferFunctionKey && p_kCVImageBufferTransferFunction_ITU_R_709_2)
                    p_CVBufferSetAttachment(bpb, *p_kCVImageBufferTransferFunctionKey,
                        *p_kCVImageBufferTransferFunction_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
            }
        }
        p_CFRelease(bgra_attrs);

    }
    p_CFRelease(io_props);
    p_CFRelease(pb_attrs);

    if (full_requested || st->trial_yuv_video) {
        for (int i = 0; i < bgra_slots; i++) {
            if (!st->slots[i].bgra_pb || !st->slots[i].bgra_surf) {
                h6log("[camtrial] FAIL allocating independent output slot %d\n", i);
                goto fail_release_slots;
            }
        }
    }
    CVPixelBufferRef fd_pb = st->slots[0].bgra_pb ? st->slots[0].bgra_pb : st->slots[0].pb;
    OSStatus err = p_CMVideoFormatDescriptionCreateForImageBuffer(NULL, fd_pb, &st->active_fmt_desc);
    if (err != 0 || !st->active_fmt_desc) {
        h6log("[h6isp] FAIL: CMVideoFormatDescriptionCreateForImageBuffer err=%d\n", (int)err);
        goto fail_release_slots;
    }

    if(meta_ring_eligible(st) && !access(META_RING_ARM,0))
        preview_format_capture(st,fd_pb);
    if(!switch_new_session(st))goto fail_release_slots;
    h6log("[mode-switch-v1] buffers-allocated session=%u ms=%u\n",st->session->id,switch_ms(st->startup_ns));
    bool sensor_on=false;
    bool submitted=false, start_attempted=false;
    /* Hardware init under dev->isp_lock */
    pthread_mutex_lock(&dev->isp_lock);
    if(dev->held_sensor) {
        bool compatible=st->channel==dev->held_channel && st->channel==0 &&
            (st->trial_yuv_photo||st->trial_yuv_video) && !access(SWITCH_FAST_FLAG,0) &&
            trial_now_ns()<dev->hold_deadline_ns &&
            (!dev->held_meta_warm || (!access(META_WARM_ARM,0) && !access(META_RING_ARM,0)));
        if(!compatible && !switch_drop_hold_locked(dev,"incompatible-or-expired-start"))
            goto fail_close;
    }
    if (isp_ensure_powered_locked(dev) != 0) goto fail_close;
    /* ensure_powered cleared held_sensor if the driver auto-powered off. */
    sensor_on=dev->held_sensor;
    dev->held_sensor=false;
    dev->held_meta_warm=false;
    if(isp_ensure_setfile_locked(st)!=0)goto fail_close;
    h6log("[mode-switch-v1] ISP-ready session=%u ms=%u\n",st->session->id,switch_ms(st->startup_ns));

    /* Enable sensor power (sel 21), unless a verified same-channel hold
     * survived the ordinary powered-state query. */
    uint64_t s_in[4] = { st->channel, 1, 0, 0 };
    kern_return_t kr=0;
    if(!sensor_on) {
        kr=p_IOConnectCallScalarMethod(dev->conn,21,s_in,3,NULL,NULL);
        h6log("[h6isp] sel 21 (EnableSensorPower ch=%u on): kr=0x%08x\n",st->channel,(uint32_t)kr);
        if(kr!=0)goto fail_close;
        sensor_on=true;
    } else h6log("[mode-switch-drain-v4] reusing held rear sensor session=%u ms=%u\n",st->session->id,switch_ms(st->startup_ns));

    /* SetCameraConfig */
    H6ISPPreset preset;
    choose_isp_preset(st->channel, out_w, out_h, &preset);
    /* Mode is latched only at stream start. Limit the trial to the
     * established native NV12 rear 1080p path. Photo/HDR untouched. */
    bool native_video=wide_video_eligible(st->channel,out_w,out_h,
        st->trial_full_photo,st->trial_yuv_video,access(NVIDEO_FLAG,0)==0);
    bool wide_video = wide_video_eligible(st->channel,out_w,out_h,
        st->trial_full_photo,st->trial_yuv_video,access(VFOV_FLAG,0)==0);
    /* No ambiguous selection if files were manually edited. */
    if(native_video&&wide_video){
        h6log("[native-widescreen-v1] conflicting flags, using baseline\n");
        native_video=wide_video=false;
    }
    if(native_video)native_widescreen_apply(&preset);
    else if(wide_video)wide_video_apply(&preset);
    /* Same cfg3-only software pacing override previously tested, now
     * requiring the v4 fast-switch arm as well. Geometry, ownership,
     * queue protections, callback-arrival PTS and driver commands are
     * unchanged. The adaptive observer still records actual cadence. */
    bool switch_fast_armed=access(SWITCH_FAST_FLAG,0)==0 && access(SWITCH_DRAIN_FLAG,0)!=0;
    bool unpaced_armed=access(UNPACED_SWITCH_ARM,0)==0;
    if(unpaced_switch_gate(native_video && preset.cfg_idx==NVIDEO_CFG,
                           st->trial_video_diagnostics,unpaced_armed,switch_fast_armed))
        st->trial_pace=false;
    if(native_video)
        h6log("[unpaced-switch-v1] cfg=%u pace=%d diagnostic=%d arm=%d v4-fast=%d\n",
              preset.cfg_idx,st->trial_pace,st->trial_video_diagnostics,unpaced_armed,switch_fast_armed);
    const char *video_geometry=native_video?"native60":wide_video?"wide":"baseline";
    if(st->channel==0 && out_w==1920 && out_h==1080 && st->trial_yuv_video) {
        h6log("[video-fov-v1] mode=%s cfg=%u crop=%u,%u %ux%u output=%ux%u pf=0x%08x requested_fps=%d..%d\n",
            video_geometry,preset.cfg_idx,preset.sc_crop_x,preset.sc_crop_y,
            preset.sc_crop_w,preset.sc_crop_h,out_w,out_h,out_pf,st->min_fps,st->max_fps);
        nh_log("[video-fov-v1] mode=%s cfg=%u crop=%u,%u %ux%u output=%ux%u pf=0x%08x requested_fps=%d..%d",
            video_geometry,preset.cfg_idx,preset.sc_crop_x,preset.sc_crop_y,
            preset.sc_crop_w,preset.sc_crop_h,out_w,out_h,out_pf,st->min_fps,st->max_fps);
    }
    h6log("[h6isp] ch=%u preset: cfgIdx=%u fes=%d scCrop=%ux%u out=%ux%u stride=%u/%u cr=%u\n",
          st->channel, preset.cfg_idx, preset.use_fes, preset.sc_crop_w, preset.sc_crop_h,
          out_w, out_h, stride_y, stride_uv, (out_pf == PIXFMT_420F) ? 1u : 0u);

    {
        struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch, cfgIdx; }
            c107 = {0, 0x0107, 0, st->channel, preset.cfg_idx};
        if (isp_send_cmd(dev->conn, &c107, sizeof(c107), "SelectSensorCfg") != 0) goto fail_sensor_off;

        if (preset.use_fes) {
            struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch, w, h; }
                c901 = {0, 0x0901, 0, st->channel, preset.fes_out_w, preset.fes_out_h};
            if (isp_send_cmd(dev->conn, &c901, sizeof(c901), "SetFESOutSize") != 0) goto fail_sensor_off;

            struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch, x, y, w, h; }
                c900 = {0, 0x0900, 0, st->channel, preset.fes_crop_x, preset.fes_crop_y, preset.fes_crop_w, preset.fes_crop_h};
            if (isp_send_cmd(dev->conn, &c900, sizeof(c900), "SetFESCrop") != 0) goto fail_sensor_off;
        }

        struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch, x, y, w, h; }
            c801 = {0, 0x0801, 0, st->channel, preset.sc_crop_x, preset.sc_crop_y, preset.sc_crop_w, preset.sc_crop_h};
        if (isp_send_cmd(dev->conn, &c801, sizeof(c801), "SetScalerCrop") != 0) goto fail_sensor_off;

        /* Mode 7: zero gives full-range NV12 for our BGRA conversion. */
        uint32_t cr_flag = photo ? 0u : (out_pf == PIXFMT_420F) ? 1u : 0u;
        struct __attribute__((packed)) {
            uint32_t r; uint16_t op, pad; uint32_t ch, w, h, colorRange, outFmt, s0, s1, r2, arg7;
        } cb01 = {0, 0x0b01, 0, st->channel, out_w, out_h, cr_flag, 0, stride_y, stride_uv, 0, 0};
        if (isp_send_cmd(dev->conn, &cb01, sizeof(cb01), "SetOutputFormat") != 0) goto fail_sensor_off;

        struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch, en; }
            c10e = {0, 0x010e, 0, st->channel, 1};
        if (isp_send_cmd(dev->conn, &c10e, sizeof(c10e), "EnableOutput") != 0) goto fail_sensor_off;

        struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch; }
            c10f = {0, 0x010f, 0, st->channel};
        if (isp_send_cmd(dev->conn, &c10f, sizeof(c10f), "CommitConfig") != 0) goto fail_sensor_off;
    }

    /* Query pool_id via sel 31 (ISP_GetSensorConfigInfo) */
    {
        uint8_t cfg_info[0x74];
        memset(cfg_info, 0, sizeof(cfg_info));
        size_t cfg_info_len = sizeof(cfg_info);
        s_in[0] = st->channel;
        s_in[1] = preset.cfg_idx;
        kr = p_IOConnectCallMethod(dev->conn, 31, s_in, 2, NULL, 0,
                                   NULL, NULL, cfg_info, &cfg_info_len);
        st->pool_id = 0;
        if (kr == 0 && cfg_info_len >= 0x14) {
            memcpy(&st->pool_id, cfg_info + 0x10, 4);
        }
        h6log("[h6isp] sel 31 (GetSensorConfigInfo ch=%u cfg=%u): kr=0x%08x poolID=%u\n",
              st->channel, preset.cfg_idx, (uint32_t)kr, st->pool_id);
        if(st->channel==0 && out_w==1920 && out_h==1080 && st->trial_yuv_video) {
            size_t n=cfg_info_len<sizeof(cfg_info)?cfg_info_len:sizeof(cfg_info);
            char hex[2*sizeof(cfg_info)+1];
            const char digits[]="0123456789abcdef";
            if(kr!=0)n=0;
            for(size_t i=0;i<n;i++){hex[2*i]=digits[cfg_info[i]>>4];hex[2*i+1]=digits[cfg_info[i]&15];}
            hex[2*n]=0;
            h6log("[video-fov-v1] config-info mode=%s cfg=%u rc=0x%08x size=%u pool=%u hex=%s\n",
                video_geometry,preset.cfg_idx,(unsigned)kr,(unsigned)n,st->pool_id,hex);
            /* For the experimental mode do not send buffers to an unknown pool. */
            if((native_video||wide_video) && (kr!=0 || cfg_info_len<0x14))goto fail_sensor_off;
            if(native_video){
                bool ok=native_widescreen_reply_ok(cfg_info,n);
                h6log("[native-widescreen-v1] selected cfg=3 catalog identity=%s actual pool=%u\n",ok?"match":"mismatch",st->pool_id);
                nh_log("[native-widescreen-v1] selected cfg=3 catalog identity=%s actual pool=%u",ok?"match":"mismatch",st->pool_id);
                if(!ok)goto fail_sensor_off;
            }
            /* Opt-in, baseline only, after the normal cfg 4 commit.
             * The same established selector 31 is used for metadata
             * reads; unlike SelectSensorCfg it does not change geometry.
             * Use independent request/reply storage: never change poolID. */
            if(!native_video && !wide_video && preset.cfg_idx==4 && !kr && access(VCATA_FLAG,0)==0) {
                h6log("[video-sensor-catalog-v1] begin cfg=0..7 selected=4 read-only selector=31\n");
                for(unsigned ci=0;ci<VCATA_COUNT;ci++) {
                    uint8_t raw[VCATA_BYTES];memset(raw,0,sizeof(raw));
                    size_t rawlen=sizeof(raw);
                    uint64_t query[2]={st->channel,ci};
                    kern_return_t cr=p_IOConnectCallMethod(dev->conn,31,query,2,NULL,0,
                        NULL,NULL,raw,&rawlen);
                    size_t len=cr==0?(rawlen<sizeof(raw)?rawlen:sizeof(raw)):0;
                    char rh[2*VCATA_BYTES+1];
                    for(size_t j=0;j<len;j++){rh[2*j]=digits[raw[j]>>4];rh[2*j+1]=digits[raw[j]&15];}
                    rh[2*len]=0;
                    h6log("[video-sensor-catalog-v1] cfg=%u rc=0x%08x size=%u pair0=%ux%u pair1=%ux%u word0c=%u hex=%s\n",
                        ci,(unsigned)cr,(unsigned)len,vcata_u16(raw,len,0),vcata_u16(raw,len,2),
                        vcata_u16(raw,len,4),vcata_u16(raw,len,6),vcata_u16(raw,len,12),rh);
                    nh_log("[video-sensor-catalog-v1] cfg=%u rc=0x%08x size=%u pair0=%ux%u pair1=%ux%u word0c=%u hex=%s",
                        ci,(unsigned)cr,(unsigned)len,vcata_u16(raw,len,0),vcata_u16(raw,len,2),
                        vcata_u16(raw,len,4),vcata_u16(raw,len,6),vcata_u16(raw,len,12),rh);
                }
                h6log("[video-sensor-catalog-v1] end; selected configuration remains 4\n");
            }
        }
    }

    /* Submit all 8 buffers via async sel 5 */
    {
        struct H6ISPSendBufferArgs bufs[H6_NUM_SLOTS];
        memset(bufs, 0, sizeof(bufs));
        for (int i = 0; i < slots; i++) {
            bufs[i].callback  = (uint64_t)(uintptr_t)on_frame_done;
            bufs[i].refcon    = (uint64_t)(uintptr_t)&st->session->tickets[i];
            bufs[i].surfaceID = st->slots[i].sid;
            bufs[i].width     = out_w;
            bufs[i].height    = out_h;
            bufs[i].format    = 0;
            bufs[i].channel   = st->pool_id;
            bufs[i].pad       = 0;
            st->slots[i].in_isp = 1;
        }
        uint64_t async_ref[8];
        memset(async_ref, 0, sizeof(async_ref));
        submitted=true; /* timeout can mean partial acceptance */
        h6log("[mode-switch-v1] submit-begin session=%u pool=%u count=%d ms=%u\n",
            st->session->id,st->pool_id,slots,switch_ms(st->startup_ns));
        kr = p_IOConnectCallAsyncMethod(dev->conn, 5, dev->wake_port, async_ref, 8,
                                        NULL, 0, bufs, slots * sizeof(bufs[0]),
                                        NULL, NULL, NULL, NULL);
        h6log("[h6isp] sel 5 (SendBuffers x%d ch=%u pool=%u): kr=0x%08x\n",
              slots, st->channel, st->pool_id, (uint32_t)kr);
        if (kr != 0) goto fail_sensor_off;
        h6log("[mode-switch-v1] submit-ok session=%u ms=%u\n",st->session->id,switch_ms(st->startup_ns));
    }

    if(!meta_ring_start(st))goto fail_sensor_off;

    /* Mark running BEFORE StartCamera so early callbacks are accepted */
    st->running = 1;
    dev->active_stream_count++;

    /* StartCamera (0x0100) + EnableAE (0x0200) + EnableAWB (0x0300) + Rear DisableCAF (0x840f) */
    {
        struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch; }
            c100 = {0, 0x0100, 0, st->channel};
        start_attempted=true;
        kr = isp_send_cmd(dev->conn, &c100, sizeof(c100), "StartCamera");
        if (kr != 0) {
            st->running = 0;
            dev->active_stream_count--;
            goto fail_sensor_off;
        }

        if (st->ae_enabled) {
            struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch; }
                c200 = {0, 0x0200, 0, st->channel};
            kern_return_t ae_rc=isp_send_cmd(dev->conn, &c200, sizeof(c200), "EnableAE");
            if (st->channel == 0 && out_w == 4032 && out_h == 3024) {
                bool compare=access(AE_COMPARE_ARM,0)==0;
                bool native_requested=access(AE_NATIVE_ARM,0)==0;
                bool hdr_off=access(NB_ARM,0)!=0;
                bool eligible=st->trial_full_photo && st->trial_yuv_photo && out_pf==PIXFMT_420F;
                bool native=ae_compare_native_gate(eligible,compare,native_requested,hdr_off);
                /* Native arm intentionally issues NO RearExposureBias
                 * command. A zero rear_target also suppresses the existing
                 * per-frame adaptive target overrides. The HDR capability
                 * must be off during A/B testing. */
                kern_return_t bias_rc=0;
                if(!native) {
                    uint32_t bias[5] = {0, 0x0204, 0, 158, 0};
                    bias_rc=isp_send_cmd(dev->conn, bias, sizeof(bias), "RearExposureBias");
                    if(!bias_rc)st->rear_target = bias[3];
                }
                if(compare)h6log("[ae-compare-v1] mode=%s session=%u native_requested=%u hdr_off=%u eligible=%u EnableAE_rc=0x%08x bias_sent=%u bias_rc=0x%08x target=%u real_exposure_metadata=0\n",
                    native?"native":"baseline",st->session?st->session->id:0,native_requested,hdr_off,eligible,(unsigned)ae_rc,!native,(unsigned)bias_rc,st->rear_target);
            }
        }
        if (st->awb_enabled) {
            struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch; }
                c300 = {0, 0x0300, 0, st->channel};
            isp_send_cmd(dev->conn, &c300, sizeof(c300), "EnableAWB");
        }
        if (st->channel == 0) {
            struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch; uint8_t en, mode; uint16_t pad2; }
                c840f = {0, 0x840f, 0, 0, 0, 0, 0};
            isp_send_cmd(dev->conn, &c840f, sizeof(c840f), "DisableCAF");
        }
    }

    if(wide_video)h6log("[video-fov-v1] wide start accepted, awaiting frames\n");
    if(native_video)h6log("[native-widescreen-v1] start accepted, awaiting frames\n");
    h6log("[mode-switch-v1] start-ok session=%u ms=%u\n",st->session->id,switch_ms(st->startup_ns));
    pthread_mutex_unlock(&dev->isp_lock);
    pthread_mutex_unlock(&st->lock);
    pthread_mutex_unlock(&dev->transition_lock);

    /* Post kFigCaptureStreamNotification_StreamStarted */
    if (p_kFigCaptureStreamNotification_StreamStarted) {
        p_CMNotificationCenterPostNotification(
            p_FigCaptureDeviceGetNotificationCenter(),
            *p_kFigCaptureStreamNotification_StreamStarted,
            st->self_ref,
            NULL);
        h6log("[h6isp] posted StreamStarted for ch=%u\n", st->channel);
    }
    return 0;

fail_sensor_off:
    if(wide_video)h6log("[video-fov-v1] wide start failed; disarm trial before retrying\n");
    if(native_video)h6log("[native-widescreen-v1] start failed; disarm trial before retrying\n");
fail_close:
    /* On ambiguous submission failure, keep every surface retained until the
     * full user-client close completes. No immediate retry on a wedged ISP. */
    st->running=0;
    H6Session *failed_session=st->session;
    st->session=NULL;
    if(failed_session && failed_session->ring_active)
        (void)__sync_bool_compare_and_swap(&dev->ring_callback_session,failed_session,NULL);
    pthread_mutex_unlock(&st->lock);
    h6log("[mode-switch-v1] start-failed submitted=%u sensor_on=%u ms=%u\n",
          submitted,sensor_on,switch_ms(st->startup_ns));
    if(start_attempted) {
        struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch; }
            c101={0,0x0101,0,st->channel};
        (void)isp_send_cmd_ex(dev->conn,&c101,sizeof(c101),3,"FailedStartStopCamera");
    }
    if(sensor_on) {
        uint64_t off_in[3] = { st->channel, 0, 0 };
        kern_return_t off=p_IOConnectCallScalarMethod(dev->conn, 21, off_in, 3, NULL, NULL);
        h6log("[mode-switch-v1] failed-start SensorPower off kr=0x%08x\n",(unsigned)off);
    }
    bool closed=dev->held_sensor?switch_drop_hold_locked(dev,"start-failed"):switch_close_locked(dev);
    pthread_mutex_unlock(&dev->isp_lock);
    pthread_mutex_lock(&st->lock);
    if(!closed) {
        h6log("[mode-switch-v1] close failed; retaining DMA targets; restart mediaserverd before reuse\n");
        pthread_mutex_unlock(&st->lock);
        pthread_mutex_unlock(&dev->transition_lock);
        return -1;
    }
    meta_ring_release(failed_session);
fail_release_slots:
    st->session=NULL;
    preview_format_clear(st);
    if (st->active_fmt_desc) { p_CFRelease(st->active_fmt_desc); st->active_fmt_desc = NULL; }
    for (int i = 0; i < H6_NUM_SLOTS; i++) {
        if (st->slots[i].bgra_pb) { p_CFRelease(st->slots[i].bgra_pb); st->slots[i].bgra_pb = NULL; }
        st->slots[i].bgra_surf = NULL;
        if (st->slots[i].pb) { p_CFRelease(st->slots[i].pb); st->slots[i].pb = NULL; }
        st->slots[i].surf   = NULL;
        st->slots[i].sid    = 0;
        st->slots[i].in_isp = 0;
    }
    pthread_mutex_unlock(&st->lock);
    pthread_mutex_unlock(&dev->transition_lock);
    return -1;
}

static OSStatus h6_stream_stop(FigCaptureStreamRef streamRef) {
    H6Stream *st = (H6Stream *)p_CMBaseObjectGetDerivedStorage(streamRef);
    if (!st || !st->dev) return kFigBaseObjectError_InvalidParameter;
    H6Device *dev = st->dev;

    h6log("[h6isp] === StreamStop ch=%u (frames=%u stills=%u) ===\n",
          st->channel, st->frame_count, st->still_count);

    pthread_mutex_lock(&dev->transition_lock);
    pthread_mutex_lock(&st->lock);
    if (!st->running) {
        pthread_mutex_unlock(&st->lock);
        pthread_mutex_unlock(&dev->transition_lock);
        return 0;
    }
    dev->last_stop_ns=trial_now_ns();
    unsigned id=st->session?st->session->id:0;
    H6Session *stopping_session=st->session;
    bool ring=stopping_session && stopping_session->ring_active;
    bool ring_armed=!access(META_RING_ARM,0);
    bool meta_warm=ring_armed && !access(META_WARM_ARM,0);
    unsigned pending=switch_pending_locked(st);
    bool fast=!access(SWITCH_FAST_FLAG,0) && access(SWITCH_DRAIN_FLAG,0)!=0;
    bool drain=(fast||!access(SWITCH_DRAIN_FLAG,0)) && st->channel==0 &&
        (st->trial_yuv_photo||st->trial_yuv_video) && !st->still_pending &&
        !st->hdr_camera.mode && !st->native_bracket.active && !dev->closing &&
        (!dev->rl_thread_started||pthread_self()!=dev->rl_thread);
    h6log("[mode-switch-v1] stop-begin session=%u ch=%u pending=%u\n",id,st->channel,pending);
    trial_report(st);
    if (st->hdr_camera.mode) hc_finish(st,"stream-stopped",0);
    if (st->native_bracket.active) nb_end(st,"stream-stopped",0);
    if (st->channel==0) unlink(HDR_ELIGIBLE);
    st->still_pending=0;
    bool drain_ready=false;
    unsigned pre_stop=pending;
    if(drain) {
        /* Let existing buffers complete, but don't starve the running
         * sensor deliberately: request StopCamera at one outstanding,
         * or the finite deadline. No wait for an intentionally empty ring.
         * At the deadline retain v3's <=2 eligibility, always requiring
         * confirmed zero after StopCamera. No new driver commands. */
        st->draining=true;
        uint64_t t=trial_now_ns();
        while((pre_stop=switch_pending_locked(st))>SWITCH_DRAIN_TARGET &&
              switch_ms(t)<SWITCH_DRAIN_LIMIT_MS) {
            pthread_mutex_unlock(&st->lock);
            usleep(2000);
            pthread_mutex_lock(&st->lock);
        }
        drain_ready=pre_stop<=SWITCH_DRAIN_SAFE_MAX;
        h6log("[mode-switch-drain-v4] pre-stop session=%u mode=%s before=%u remaining=%u ready=%u ms=%u target=%u mask=0x%02x\n",
            id,st->trial_yuv_photo?"photo":"video",pending,pre_stop,drain_ready,switch_ms(t),SWITCH_DRAIN_TARGET,switch_pending_mask_locked(st));
    }
    st->running=0;
    st->still_pending=0;
    /* Keep drain-observation active through the stop and DMA boundary. */
    st->draining=drain;
    pthread_mutex_unlock(&st->lock);

    pthread_mutex_lock(&dev->isp_lock);
    kern_return_t stop_rc=-1, off_rc=-1;
    if(dev->isp_opened && dev->conn){
        struct __attribute__((packed)) { uint32_t r; uint16_t op,pad; uint32_t ch; }
            c101={0,0x0101,0,st->channel};
        stop_rc=isp_send_cmd_ex(dev->conn,&c101,sizeof(c101),3,"StopCamera");
        h6log("[mode-switch-v1] stop-command session=%u ms=%u\n",id,switch_ms(dev->last_stop_ns));
    }
    if(dev->active_stream_count>0)dev->active_stream_count--;
    pthread_mutex_unlock(&dev->isp_lock);

    /* Observe actual callbacks before switching off the sensor. While
     * stopped, callbacks only clear ownership, and never resubmit. */
    pthread_mutex_lock(&st->lock);
    unsigned after_stop=switch_pending_locked(st);
    if(drain && stop_rc==0 && drain_ready &&
        (after_stop || (meta_warm && ring && meta_ring_pending(stopping_session)))) {
        uint64_t t=trial_now_ns();
        while(((after_stop=switch_pending_locked(st)) ||
              (meta_warm && ring && meta_ring_pending(stopping_session))) &&
              switch_ms(t)<SWITCH_POST_STOP_LIMIT_MS) {
            pthread_mutex_unlock(&st->lock);
            usleep(2000);
            pthread_mutex_lock(&st->lock);
        }
    }
    h6log("[mode-switch-drain-v4] after-stop session=%u mode=%s pending=%u confirmed=%u stop_rc=0x%08x ms=%u mask=0x%02x\n",
        id,st->trial_yuv_photo?"photo":st->trial_yuv_video?"video":"other",after_stop,after_stop==0,(unsigned)stop_rc,switch_ms(dev->last_stop_ns),switch_pending_mask_locked(st));
    if(st->session && st->session->metadata_probe_started)meta_probe_end(st->session,"stream-stop");
    bool metadata_submitted=st->session && st->session->metadata_submitted;
    bool metadata_completed=st->session && st->session->metadata_completed;
    unsigned metadata_attempts=st->session?st->session->metadata_attempts:0;
    unsigned metadata_pairs=st->session?st->session->metadata_pairs:0;
    unsigned metadata_processed=st->session?st->session->metadata_processed:0;
    unsigned metadata_published=st->session?st->session->metadata_published:0;
    unsigned metadata_paced=st->session?st->session->metadata_paced:0;
    unsigned metadata_exposure_verified=st->session?st->session->metadata_exposure_verified:0;
    bool metadata_still_trial=st->session && st->session->metadata_still_trial;
    bool metadata_dense=st->session && st->session->metadata_dense;
    bool metadata_tight=st->session && st->session->metadata_tight;
    bool metadata_sustain=st->session && st->session->metadata_sustain;
    bool metadata_duplex=st->session && st->session->metadata_duplex;
    bool metadata_overlap=st->session && st->session->metadata_duplex_overlap;
    bool metadata_rolling=st->session && st->session->metadata_rolling;
    bool metadata_rolling_gap=st->session && st->session->metadata_rolling_gap;
    unsigned metadata_rolling_last_frame=st->session?st->session->metadata_rolling_last_frame:0;
    unsigned metadata_still_verified=st->session?st->session->metadata_still_verified:0;
    unsigned metadata_still_published=st->session?st->session->metadata_still_published:0;
    bool metadata_fault=st->session && st->session->metadata_fault;
    bool metadata_recycled=st->session && st->session->metadata_peer_recycled;
    bool ring_drained=ring && meta_ring_can_hold(stopping_session);
    unsigned ring_pending=ring?meta_ring_pending(stopping_session):0;
    pthread_mutex_unlock(&st->lock);

    pthread_mutex_lock(&dev->isp_lock);
    bool hold=switch_can_hold(fast&&drain,drain_ready,stop_rc,after_stop,dev->isp_powered,dev->active_stream_count)
        && !switch_has_held_dma(dev) && !metadata_submitted &&
        ((!ring_armed && !ring) || (meta_warm && (!ring || ring_drained)));
    if(ring_armed)h6log("[metadata-warm-switch-v1] decision session=%u armed=%u ring=%u image_pending=%u metadata_pending=%u fault=%u drained=%u submitted=%u returned=%u hold=%u\n",
        id,meta_warm,ring,after_stop,ring_pending,ring?stopping_session->ring_fault:0,ring_drained,
        ring?stopping_session->ring_submitted:0,ring?stopping_session->ring_returned:0,hold);
    if(metadata_submitted)
        h6log("[metadata-receive-v2.6] cold-close session=%u completed=%u attempts=%u pairs=%u processed=%u published=%u paced=%u exposure_verified=%u dense=%u tight=%u sustain=%u duplex=%u overlap=%u rolling=%u gap=%u last_frame=%u still_trial=%u still_verified=%u still_published=%u last_recycled=%u fault=%u\n",id,metadata_completed,metadata_attempts,metadata_pairs,metadata_processed,metadata_published,metadata_paced,metadata_exposure_verified,metadata_dense,metadata_tight,metadata_sustain,metadata_duplex,metadata_overlap,metadata_rolling,metadata_rolling_gap,metadata_rolling_last_frame,metadata_still_trial,metadata_still_verified,metadata_still_published,metadata_recycled,metadata_fault);
    bool closed=true;
    if(hold) {
        dev->held_sensor=true;
        dev->held_meta_warm=meta_warm;
        dev->held_channel=st->channel;
        dev->hold_deadline_ns=trial_now_ns()+SWITCH_HOLD_NS;
        h6log("[mode-switch-drain-v4] held-client session=%u pending=0 expiry-ms=750\n",id);
    } else {
        if(dev->isp_opened && dev->conn) {
            uint64_t off_in[3]={st->channel,0,0};
            off_rc=p_IOConnectCallScalarMethod(dev->conn,21,off_in,3,NULL,NULL);
            h6log("[h6isp] sel 21 (EnableSensorPower ch=%u off): kr=0x%08x\n",st->channel,(uint32_t)off_rc);
        }
        closed=switch_close_locked(dev);
        if(drain)h6log("[mode-switch-drain-v4] cold-fallback session=%u requested-fast=%u ready=%u pending=%u\n",id,fast,drain_ready,after_stop);
    }
    pthread_mutex_unlock(&dev->isp_lock);

    pthread_mutex_lock(&st->lock);
    unsigned remaining=switch_pending_locked(st);
    st->draining=false;
    st->session=NULL; /* delayed callbacks cannot affect the next start */
    if(ring){
        meta_ring_report(stopping_session,"stop");
        preview_format_report(st,stopping_session,"stop");
        /* No callback from this retired generation can be mistaken for a
         * new ring. The ticket/session memory remains alive until join. */
        (void)__sync_bool_compare_and_swap(&dev->ring_callback_session,stopping_session,NULL);
        if(hold) {
            /* Move references, never their contents or IDs. The first
             * successful new preview or confirmed close retires them. */
            for(unsigned i=0;i<META_RING_DEPTH;i++){
                dev->held_metadata[i]=stopping_session->ring[i].surface;
                stopping_session->ring[i].surface=NULL;
            }
            h6log("[metadata-warm-switch-v1] retained-metadata session=%u count=%u\n",id,META_RING_DEPTH);
        } else if(closed)meta_ring_release(stopping_session);
    }
    h6log("[mode-switch-v1] stop-boundary session=%u pending_before=%u pending_after=%u stop_rc=0x%08x off_rc=0x%08x close_ok=%u held=%u ms=%u\n",
        id,pending,remaining,(unsigned)stop_rc,(unsigned)off_rc,closed,hold,switch_ms(dev->last_stop_ns));
    if(!closed) {
        h6log("[mode-switch-v1] close failed; retaining DMA targets; restart mediaserverd before reuse\n");
        pthread_mutex_unlock(&st->lock);
        pthread_mutex_unlock(&dev->transition_lock);
        return -1;
    }
    preview_format_clear(st);
    if(st->active_fmt_desc){p_CFRelease(st->active_fmt_desc);st->active_fmt_desc=NULL;}

    if (st->preview_queue) p_CMBufferQueueReset(st->preview_queue);
    if (st->still_queue)   p_CMBufferQueueReset(st->still_queue);
    for (int i = 0; i < H6_NUM_SLOTS; i++) {
        if (st->slots[i].pb) {
            if(hold)dev->held_dma[i]=st->slots[i].pb;
            else p_CFRelease(st->slots[i].pb);
            st->slots[i].pb = NULL;
        }
        if (st->slots[i].bgra_pb) {
            p_CFRelease(st->slots[i].bgra_pb);
            st->slots[i].bgra_pb = NULL;
        }
        st->slots[i].surf      = NULL;
        st->slots[i].bgra_surf = NULL;
        st->slots[i].sid       = 0;
        st->slots[i].in_isp    = 0;
    }
    h6log("[mode-switch-v1] stop-ok session=%u ms=%u\n",id,switch_ms(dev->last_stop_ns));
    pthread_mutex_unlock(&st->lock);
    pthread_mutex_unlock(&dev->transition_lock);

    if (p_kFigCaptureStreamNotification_StreamStopped) {
        p_CMNotificationCenterPostNotification(
            p_FigCaptureDeviceGetNotificationCenter(),
            *p_kFigCaptureStreamNotification_StreamStopped,
            st->self_ref,
            NULL);
        h6log("[h6isp] posted StreamStopped for ch=%u\n", st->channel);
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Stream Properties & Lifecycle                                              */
/* -------------------------------------------------------------------------- */
static OSStatus h6_stream_copy_property(CMBaseObjectRef obj, CFStringRef key,
                                        CFAllocatorRef alloc, void *valueOut) {
    (void)alloc;
    if (valueOut) *(CFTypeRef *)valueOut = NULL;
    H6Stream *st = (H6Stream *)p_CMBaseObjectGetDerivedStorage(obj);
    if (!st || !key || !valueOut) return kFigBaseObjectError_InvalidParameter;

    char kname[128];
    cfstr_to_cstr(key, kname, sizeof(kname));

    if (key_eq(key, p_kFigCaptureStreamProperty_PortType)) {
        CFStringRef pt = (st->channel == 0) ? *p_kFigCapturePortType_Camera
                                            : *p_kFigCapturePortType_FrontFacingCamera;
        *(CFTypeRef *)valueOut = p_CFRetain(pt);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %s\n", st->channel, kname,
              (st->channel == 0) ? "Back" : "Front");
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_SupportedFormatsArray)) {
        *(CFTypeRef *)valueOut = p_CFRetain(st->supported_formats_array);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %d formats\n", st->channel, kname, st->num_formats);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_FormatIndex)) {
        *(CFTypeRef *)valueOut = p_CFNumberCreate(NULL, kCFNumberSInt32Type, &st->format_index);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %d\n", st->channel, kname, st->format_index);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_FormatDescription)) {
        int idx = (st->format_index >= 0 && st->format_index < st->num_formats) ? st->format_index : 0;
        CMVideoFormatDescriptionRef fd = st->active_fmt_desc ? st->active_fmt_desc : st->formats[idx].fmt_desc;
        *(CFTypeRef *)valueOut = p_CFRetain(fd);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> idx=%d\n", st->channel, kname, idx);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_BufferQueue)) {
        *(CFTypeRef *)valueOut = p_CFRetain(st->preview_queue);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %p\n", st->channel, kname, st->preview_queue);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_StillImageBufferQueue)) {
        *(CFTypeRef *)valueOut = p_CFRetain(st->still_queue);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %p\n", st->channel, kname, st->still_queue);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_AlternateOutputSize)) {
        CFMutableDictionaryRef d = dict_create();
        int idx = (st->format_index >= 0 && st->format_index < st->num_formats) ? st->format_index : 0;
        int32_t w = (int32_t)(st->alt_w ? st->alt_w : st->formats[idx].width);
        int32_t h = (int32_t)(st->alt_h ? st->alt_h : st->formats[idx].height);
        if (p_kFigCaptureStreamPropertyValue_OutputWidth)  dict_set_i32(d, *p_kFigCaptureStreamPropertyValue_OutputWidth, w);
        if (p_kFigCaptureStreamPropertyValue_OutputHeight) dict_set_i32(d, *p_kFigCaptureStreamPropertyValue_OutputHeight, h);
        *(CFTypeRef *)valueOut = d;
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %dx%d\n", st->channel, kname, w, h);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_AlternateOutputSizeLimits)) {
        CFMutableDictionaryRef d = dict_create();
        if (p_kFigCaptureStreamPropertyValue_OutputWidthMinimum)  dict_set_i32(d, *p_kFigCaptureStreamPropertyValue_OutputWidthMinimum, 160);
        if (p_kFigCaptureStreamPropertyValue_OutputWidthMaximum)  dict_set_i32(d, *p_kFigCaptureStreamPropertyValue_OutputWidthMaximum, 1920);
        if (p_kFigCaptureStreamPropertyValue_OutputHeightMinimum) dict_set_i32(d, *p_kFigCaptureStreamPropertyValue_OutputHeightMinimum, 120);
        if (p_kFigCaptureStreamPropertyValue_OutputHeightMaximum) dict_set_i32(d, *p_kFigCaptureStreamPropertyValue_OutputHeightMaximum, 1080);
        *(CFTypeRef *)valueOut = d;
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> 320..1920 x 240..1080\n", st->channel, kname);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_ModuleInfo)) {
        /* Report N41 sensor IDs so stock MediaToolbox.framework/N41/CameraSetup.plist matches */
        CFMutableDictionaryRef d = dict_create();
        int32_t sid = (st->channel == 0) ? 0x0149 : 0x9760;
        if (p_kFigCapturePropertyValue_SensorID)
            dict_set_i32(d, *p_kFigCapturePropertyValue_SensorID, sid);
        if (p_kFigCapturePropertyValue_ModuleIntegratorInfo)
            dict_set_i32(d, *p_kFigCapturePropertyValue_ModuleIntegratorInfo, 5);
        *(CFTypeRef *)valueOut = d;
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> SensorID=0x%04x\n", st->channel, kname, sid);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_ColorRange)) {
        CFStringRef *cr = st->color_range_full ? p_kFigCapturePropertyValue_ColorRangeFull
                                               : p_kFigCapturePropertyValue_ColorRangeSDVideo;
        if (cr && *cr) {
            *(CFTypeRef *)valueOut = p_CFRetain(*cr);
            h6log("[h6isp] Stream[%u] CopyProperty(%s) -> full=%d\n", st->channel, kname, st->color_range_full);
            return 0;
        }
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_MinimumFrameRate)) {
        *(CFTypeRef *)valueOut = p_CFNumberCreate(NULL, kCFNumberSInt32Type, &st->min_fps);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %d\n", st->channel, kname, st->min_fps);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_MaximumFrameRate)) {
        *(CFTypeRef *)valueOut = p_CFNumberCreate(NULL, kCFNumberSInt32Type, &st->max_fps);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %d\n", st->channel, kname, st->max_fps);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_AEEnabled)) {
        *(CFTypeRef *)valueOut = p_CFRetain(st->ae_enabled ? *p_kCFBooleanTrue : *p_kCFBooleanFalse);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %d\n", st->channel, kname, st->ae_enabled);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_AWBEnabled)) {
        *(CFTypeRef *)valueOut = p_CFRetain(st->awb_enabled ? *p_kCFBooleanTrue : *p_kCFBooleanFalse);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> %d\n", st->channel, kname, st->awb_enabled);
        return 0;
    }
    extern int strcmp(const char *, const char *);
    if (strcmp(kname, "ColorPrimaries") == 0 && p_kCVImageBufferColorPrimaries_ITU_R_709_2 && *p_kCVImageBufferColorPrimaries_ITU_R_709_2) {
        *(CFTypeRef *)valueOut = p_CFRetain(*p_kCVImageBufferColorPrimaries_ITU_R_709_2);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> ITU_R_709_2\n", st->channel, kname);
        return 0;
    }
    if (strcmp(kname, "TransferFunction") == 0 && p_kCVImageBufferTransferFunction_ITU_R_709_2 && *p_kCVImageBufferTransferFunction_ITU_R_709_2) {
        *(CFTypeRef *)valueOut = p_CFRetain(*p_kCVImageBufferTransferFunction_ITU_R_709_2);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> ITU_R_709_2\n", st->channel, kname);
        return 0;
    }
    if (strcmp(kname, "YCbCrMatrix") == 0 && p_kCVImageBufferYCbCrMatrix_ITU_R_601_4 && *p_kCVImageBufferYCbCrMatrix_ITU_R_601_4) {
        int idx = (st->format_index >= 0 && st->format_index < st->num_formats) ? st->format_index : 0;
        CFStringRef *mat = (st->formats[idx].height >= 720 && p_kCVImageBufferYCbCrMatrix_ITU_R_709_2 && *p_kCVImageBufferYCbCrMatrix_ITU_R_709_2)
                               ? p_kCVImageBufferYCbCrMatrix_ITU_R_709_2
                               : p_kCVImageBufferYCbCrMatrix_ITU_R_601_4;
        *(CFTypeRef *)valueOut = p_CFRetain(*mat);
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> matrix\n", st->channel, kname);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureProperty_SupportedPropertiesDictionary)) {
        CFMutableDictionaryRef d = dict_create();
        add_supported_prop(d, p_kFigCaptureStreamProperty_PortType, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_String);
        add_supported_prop(d, p_kFigCaptureStreamProperty_SupportedFormatsArray, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_Collection);
        add_supported_prop(d, p_kFigCaptureStreamProperty_FormatIndex, p_kFigCapturePropertyReadWriteStatus_ReadWrite, p_kFigCapturePropertyType_Number);
        add_supported_prop(d, p_kFigCaptureStreamProperty_FormatDescription, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_FormatDescription);
        add_supported_prop(d, p_kFigCaptureStreamProperty_BufferQueue, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_BufferQueue);
        add_supported_prop(d, p_kFigCaptureStreamProperty_StillImageBufferQueue, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_BufferQueue);
        add_supported_prop(d, p_kFigCaptureStreamProperty_StillImageCaptureNow, p_kFigCapturePropertyReadWriteStatus_WriteOnly, p_kFigCapturePropertyType_Collection);
        add_supported_prop(d, p_kFigCaptureStreamProperty_AlternateOutputSize, p_kFigCapturePropertyReadWriteStatus_ReadWrite, p_kFigCapturePropertyType_Collection);
        add_supported_prop(d, p_kFigCaptureStreamProperty_AlternateOutputSizeLimits, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_Collection);
        add_supported_prop(d, p_kFigCaptureStreamProperty_ModuleInfo, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_Collection);
        add_supported_prop(d, p_kFigCaptureStreamProperty_ColorRange, p_kFigCapturePropertyReadWriteStatus_ReadWrite, p_kFigCapturePropertyType_String);
        add_supported_prop(d, p_kFigCaptureStreamProperty_MinimumFrameRate, p_kFigCapturePropertyReadWriteStatus_ReadWrite, p_kFigCapturePropertyType_Number);
        add_supported_prop(d, p_kFigCaptureStreamProperty_MaximumFrameRate, p_kFigCapturePropertyReadWriteStatus_ReadWrite, p_kFigCapturePropertyType_Number);
        add_supported_prop(d, p_kFigCaptureStreamProperty_AEEnabled, p_kFigCapturePropertyReadWriteStatus_ReadWrite, p_kFigCapturePropertyType_Boolean);
        add_supported_prop(d, p_kFigCaptureStreamProperty_AWBEnabled, p_kFigCapturePropertyReadWriteStatus_ReadWrite, p_kFigCapturePropertyType_Boolean);
        add_supported_prop(d, p_kFigCaptureStreamProperty_AutoFocusNow, p_kFigCapturePropertyReadWriteStatus_WriteOnly, p_kFigCapturePropertyType_Boolean);
        *(CFTypeRef *)valueOut = d;
        h6log("[h6isp] Stream[%u] CopyProperty(%s) -> dict\n", st->channel, kname);
        return 0;
    }

    h6log("[h6isp] Stream[%u] CopyProperty(%s) -> NOT FOUND (-12784)\n", st->channel, kname);
    return kFigBaseObjectError_PropertyNotFound;
}

static void stream_send_3a_cmd(H6Stream *st, uint16_t opcode, const char *name) {
    H6Device *dev = st->dev;
    if (!dev) return;
    pthread_mutex_lock(&dev->isp_lock);
    if (dev->isp_opened && dev->conn && st->running) {
        struct __attribute__((packed)) { uint32_t r; uint16_t op, pad; uint32_t ch; }
            cmd = {0, opcode, 0, st->channel};
        isp_send_cmd(dev->conn, &cmd, sizeof(cmd), name);
    }
    pthread_mutex_unlock(&dev->isp_lock);
}

static OSStatus h6_stream_set_property(CMBaseObjectRef obj, CFStringRef key, CFTypeRef value) {
    H6Stream *st = (H6Stream *)p_CMBaseObjectGetDerivedStorage(obj);
    if (!st || !key) return kFigBaseObjectError_InvalidParameter;

    char kname[128];
    cfstr_to_cstr(key, kname, sizeof(kname));

    if (key_eq(key, p_kFigCaptureStreamProperty_FormatIndex)) {
        int32_t idx = 0;
        if (cf_to_i32(value, &idx) && idx >= 0 && idx < st->num_formats) {
            st->format_index = idx;
            st->alt_w = 0;
            st->alt_h = 0;
            h6log("[h6isp] Stream[%u] SetProperty(%s) = %d (%ux%u)\n",
                  st->channel, kname, idx, st->formats[idx].width, st->formats[idx].height);
            return 0;
        }
        h6log("[h6isp] Stream[%u] SetProperty(%s) invalid idx=%d\n", st->channel, kname, idx);
        return kFigBaseObjectError_InvalidParameter;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_AlternateOutputSize)) {
        if (!value) {
            st->alt_w = 0;
            st->alt_h = 0;
            h6log("[h6isp] Stream[%u] SetProperty(%s) = NULL (cleared)\n", st->channel, kname);
            return 0;
        }
        if (p_CFGetTypeID(value) == p_CFDictionaryGetTypeID()) {
            CFDictionaryRef d = (CFDictionaryRef)value;
            int32_t w = 0, h = 0;
            if (p_kFigCaptureStreamPropertyValue_OutputWidth) {
                CFTypeRef vw = p_CFDictionaryGetValue(d, *p_kFigCaptureStreamPropertyValue_OutputWidth);
                cf_to_i32(vw, &w);
            }
            if (p_kFigCaptureStreamPropertyValue_OutputHeight) {
                CFTypeRef vh = p_CFDictionaryGetValue(d, *p_kFigCaptureStreamPropertyValue_OutputHeight);
                cf_to_i32(vh, &h);
            }
            if (w > 0 && h > 0) {
                st->alt_w = (uint32_t)w;
                st->alt_h = (uint32_t)h;
            }
            h6log("[h6isp] Stream[%u] SetProperty(%s) = %ux%u\n", st->channel, kname, st->alt_w, st->alt_h);
        }
        return 0;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_StillImageCaptureNow)) {
        pthread_mutex_lock(&st->lock);
        OSStatus native_rc=0;
        H6Session *capture_session=st->session;
        int bracket_request=nb_parse_request(value);
        bool measured_hdr=capture_session && capture_session->ring_active && capture_session->ring_hdr;
        /* The requirement persists with the HDR capability, while the
         * actual DMA arm is volatile. A reboot must not silently deliver
         * placeholder HDR metadata instead of the calibrated path. */
        bool require_measured=!access(META_HDR_REQUIRE,0);
        if(bracket_request!=0 && (require_measured || (capture_session && capture_session->ring_active)) &&
           (!measured_hdr || access(META_HDR_ARM,0)!=0 || access(NB_ARM,0)!=0 ||
            capture_session->ring_fault || !st->first_published || bracket_request!=1)) {
            h6log(RING_LOG " hdr-request-rejected session=%u reason=not-verified-hdr-session\n",capture_session?capture_session->id:0);
            pthread_mutex_unlock(&st->lock);
            return kFigBaseObjectError_InvalidParameter;
        }
        if(bracket_request==1 && measured_hdr && !nb_role_symbols()) {
            h6log("[native-hdr-roles-v1] request-rejected native-role-symbols-unavailable\n");
            pthread_mutex_unlock(&st->lock);
            return kFigBaseObjectError_InvalidParameter;
        }
        if(bracket_request==1 && measured_hdr && !nb_gain_symbols()) {
            h6log("[native-hdr-gains-v1] request-rejected native-gain-symbols-unavailable\n");
            pthread_mutex_unlock(&st->lock);
            return kFigBaseObjectError_InvalidParameter;
        }
        if(nb_request(st,value,&native_rc)) {
            if(!native_rc && measured_hdr && bracket_request==1) {
                st->native_bracket.measured=1;
                h6log("[metadata-hdr-v1] begin session=%u seq=%u exact-frame-metadata=1\n",capture_session->id,st->native_bracket.serial);
            }
            pthread_mutex_unlock(&st->lock);
            return native_rc;
        }
        if(!(st->session && st->session->ring_active) && ((st->session && (st->session->metadata_still_intent || st->session->metadata_still_wait)) ||
           access(META_STILL_ARM,0)==0))
            meta_note_still_request(st,nb_parse_request(value)==0);
        st->still_pending = 1;
        pthread_mutex_unlock(&st->lock);
        h6log("[h6isp] Stream[%u] SetProperty(%s) -> stillPending=1\n", st->channel, kname);
        return 0;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_ColorRange)) {
        st->color_range_set = 1;
        if (value && p_kFigCapturePropertyValue_ColorRangeFull &&
            p_CFEqual(value, *p_kFigCapturePropertyValue_ColorRangeFull)) {
            st->color_range_full = 1;
        } else {
            st->color_range_full = 0;
        }
        h6log("[h6isp] Stream[%u] SetProperty(%s) -> full=%d\n", st->channel, kname, st->color_range_full);
        return 0;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_MinimumFrameRate)) {
        int32_t v = 1;
        cf_to_i32(value, &v);
        st->min_fps = v;
        h6log("[h6isp] Stream[%u] SetProperty(%s) = %d\n", st->channel, kname, v);
        return 0;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_MaximumFrameRate)) {
        int32_t v = 30;
        cf_to_i32(value, &v);
        st->max_fps = v;
        h6log("[h6isp] Stream[%u] SetProperty(%s) = %d\n", st->channel, kname, v);
        return 0;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_AEEnabled)) {
        int32_t en = 1;
        cf_to_i32(value, &en);
        st->ae_enabled = en ? 1 : 0;
        stream_send_3a_cmd(st, en ? 0x0200 : 0x0201, en ? "EnableAE" : "DisableAE");
        h6log("[h6isp] Stream[%u] SetProperty(%s) = %d\n", st->channel, kname, st->ae_enabled);
        return 0;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_AWBEnabled)) {
        int32_t en = 1;
        cf_to_i32(value, &en);
        st->awb_enabled = en ? 1 : 0;
        stream_send_3a_cmd(st, en ? 0x0300 : 0x0301, en ? "EnableAWB" : "DisableAWB");
        h6log("[h6isp] Stream[%u] SetProperty(%s) = %d\n", st->channel, kname, st->awb_enabled);
        return 0;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_LockAENow)) {
        st->ae_locked = 1;
        stream_send_3a_cmd(st, 0x0201, "LockAE");
        h6log("[h6isp] Stream[%u] SetProperty(%s)\n", st->channel, kname);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_UnlockAENow)) {
        st->ae_locked = 0;
        stream_send_3a_cmd(st, 0x0200, "UnlockAE");
        h6log("[h6isp] Stream[%u] SetProperty(%s)\n", st->channel, kname);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_LockAWBNow)) {
        stream_send_3a_cmd(st, 0x0301, "LockAWB");
        h6log("[h6isp] Stream[%u] SetProperty(%s)\n", st->channel, kname);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureStreamProperty_UnlockAWBNow)) {
        stream_send_3a_cmd(st, 0x0300, "UnlockAWB");
        h6log("[h6isp] Stream[%u] SetProperty(%s)\n", st->channel, kname);
        return 0;
    }

    extern int strcmp(const char *, const char *);
    if (st->channel == 0 && st->dev && strcmp(kname, "AFWindowParams") == 0) {
        pthread_mutex_lock(&st->lock);
        st->focus_window_changed = true;
        pthread_mutex_unlock(&st->lock);
        return 0;
    }

    if (key_eq(key, p_kFigCaptureStreamProperty_AutoFocusNow)) {
        if (st->channel == 0 && st->dev) {
            pthread_mutex_lock(&st->lock);
            int err = 0;
            if (st->running) {
                /* Merge automatic requests while the lens is moving.
                 * A new focus window can interrupt an active sweep. */
                if ((!st->focus_frames && !st->settle_frames) || st->focus_window_changed) {
                    h6log("[h6isp] AF request frame=%u window=%d\n",
                          st->frame_count, st->focus_window_changed);
                    err = start_sweep(st);
                }
                st->focus_window_changed = false;
            }
            pthread_mutex_unlock(&st->lock);
            return err;
        }
        if (p_kFigCaptureStreamNotification_AFOperationCompleted) {
            p_CMNotificationCenterPostNotification(
                p_FigCaptureDeviceGetNotificationCenter(),
                *p_kFigCaptureStreamNotification_AFOperationCompleted,
                st->self_ref,
                NULL);
        }
        h6log("[h6isp] Stream[%u] SetProperty(%s) -> posted AFCompleted\n", st->channel, kname);
        return 0;
    }

    /* Accept all other tuning/histogram/TNR/FD knobs with noErr so Celestial never aborts setup */
    nh_log("stream ignored ch=%u key=%s (original noErr)",st->channel,kname);
    h6log("[h6isp] Stream[%u] SetProperty(%s) -> ignored (noErr)\n", st->channel, kname);
    return 0;
}

static OSStatus h6_stream_invalidate(CMBaseObjectRef obj) {
    H6Stream *st = (H6Stream *)p_CMBaseObjectGetDerivedStorage(obj);
    if (!st) return 0;
    h6log("[h6isp] Stream[%u] Invalidate\n", st->channel);
    if (st->running) h6_stream_stop(obj);
    return 0;
}

static void h6_stream_finalize(CMBaseObjectRef obj) {
    H6Stream *st = (H6Stream *)p_CMBaseObjectGetDerivedStorage(obj);
    if (!st) return;
    h6log("[h6isp] Stream[%u] Finalize\n", st->channel);
    if (st->running) h6_stream_stop(obj);
    hc_release(&st->hdr_camera);
    preview_format_clear(st);
    if (st->active_fmt_desc) { p_CFRelease(st->active_fmt_desc); st->active_fmt_desc = NULL; }
    if (st->preview_queue)   { p_CFRelease(st->preview_queue);   st->preview_queue = NULL; }
    if (st->still_queue)     { p_CFRelease(st->still_queue);     st->still_queue = NULL; }
    if (st->supported_formats_array) { p_CFRelease(st->supported_formats_array); st->supported_formats_array = NULL; }
    for (int i = 0; i < st->num_formats; i++) {
        if (st->formats[i].fmt_desc) { p_CFRelease(st->formats[i].fmt_desc); st->formats[i].fmt_desc = NULL; }
        if (st->formats[i].dict)     { p_CFRelease(st->formats[i].dict);     st->formats[i].dict = NULL; }
    }
    pthread_mutex_destroy(&st->lock);
}

static OSStatus nh_stream_copy(CMBaseObjectRef obj, CFStringRef key, CFAllocatorRef a, void *out) {
    OSStatus rc = h6_stream_copy_property(obj,key,a,out);
    nh_property("stream","copy",obj,key,rc,rc == 0 && out ? *(CFTypeRef *)out : NULL);
    return rc;
}
static OSStatus nh_stream_set(CMBaseObjectRef obj, CFStringRef key, CFTypeRef val) {
    nh_property("stream","set-enter",obj,key,0,val);
    if(!access(NH_ARM,0) && key_eq(key,p_kFigCaptureStreamProperty_StillImageCaptureNow)) {
        unsigned budget=128;
        nh_log("[nativehdr-v2] capture-request begin object=%p",obj);
        nh_dump_tree(val,"capture-request","StillImageCaptureNow",0,&budget,1);
        nh_log("[nativehdr-v2] capture-request end nodes=%u",128-budget);
        nh_images("still-request");
    }
    OSStatus rc = h6_stream_set_property(obj,key,val);
    nh_property("stream","set-return",obj,key,rc,NULL);
    return rc;
}
static OSStatus nh_start(FigCaptureStreamRef ref) {
    nh_log("stream-start-enter object=%p",ref);
    nh_images("start-enter");
    OSStatus rc = h6_stream_start(ref);
    nh_log("stream-start-return object=%p rc=%d",ref,(int)rc);
    nh_images("start-return");
    return rc;
}
static OSStatus nh_stop(FigCaptureStreamRef ref) {
    nh_log("stream-stop-enter object=%p",ref);
    nh_images("stop-enter");
    OSStatus rc = h6_stream_stop(ref);
    nh_log("stream-stop-return object=%p rc=%d",ref,(int)rc);
    return rc;
}

static const CMBaseClass kH6StreamBaseClass = {
    1,                          /* version */
    sizeof(H6Stream),           /* derivedStorageSize */
    NULL,                       /* init */
    h6_stream_finalize,         /* finalize */
    NULL,                       /* equal (was mistakenly invalidate!) */
    NULL,                       /* copyFormattingDescription */
    nh_stream_copy,             /* copyProperty */
    nh_stream_set,              /* setProperty */
    NULL                        /* reserved */
};

static const FigCaptureStreamVTable kH6StreamDerivedVTable = {
    1,                          /* version = 1 (verified @ 0x39967c24 in iOS 6 H4ISP) */
    nh_start,                   /* Start */
    nh_stop,                    /* Stop */
    NULL                        /* reserved */
};

static const CMBaseVTable kH6StreamVTable = {
    0,                          /* version */
    &kH6StreamBaseClass,
    &kH6StreamDerivedVTable
};

static int init_stream_formats(H6Stream *st, uint32_t channel) {
    typedef struct { uint32_t w, h, pf; int32_t min_fps, max_fps; } FmtSpec;
    static const FmtSpec kBackFormats[5] = {
        {  640,  480, PIXFMT_420V,  1, 30 },
        {  960,  540, PIXFMT_420V,  1, 30 },
        { 1280,  720, PIXFMT_420V,  1, 30 },
        { 1920, 1080, PIXFMT_420V,  1, 30 },
        { 3264, 2448, PIXFMT_420F, 15, 20 }, /* AVCaptureSessionPresetPhoto */
    };
    static const FmtSpec kFrontFormats[5] = {
        {  640,  480, PIXFMT_420V,  1, 30 },
        {  352,  288, PIXFMT_420V,  1, 30 },
        {  960,  540, PIXFMT_420V,  1, 30 },
        { 1280,  720, PIXFMT_420V,  1, 30 },
        { 1280,  960, PIXFMT_420F, 15, 30 }, /* AVCaptureSessionPresetPhoto */
    };
    const FmtSpec *specs = (channel == 0) ? kBackFormats : kFrontFormats;
    st->num_formats = 5;

    CFMutableArrayRef arr = p_CFArrayCreateMutable(NULL, 5, p_kCFTypeArrayCallBacks);
    if (!arr) return -1;

    bool native = channel == 0 && access("/Library/SkeuSECameraRecovery-v1/flags/skeuse_camera_nativecfg", 0) == 0;
    for (int i = 0; i < 5; i++) {
        FmtSpec spec = specs[i];
        if (native && i == 4) { spec.w = 4032; spec.h = 3024; }
        CMVideoFormatDescriptionRef fdesc = NULL;
        OSStatus err = p_CMVideoFormatDescriptionCreate(
            NULL, spec.pf, (int32_t)spec.w, (int32_t)spec.h, NULL, &fdesc);
        if (err != 0 || !fdesc) {
            h6log("[h6isp] FAIL: CMVideoFormatDescriptionCreate ch=%u [%d] err=%d\n", channel, i, (int)err);
            p_CFRelease(arr);
            return -1;
        }
        CFMutableDictionaryRef d = dict_create();
        p_CFDictionarySetValue(d, *p_kFigSupportedFormat_FormatDescription, fdesc);
        dict_set_i32(d, *p_kFigSupportedFormat_VideoMinFrameRate, spec.min_fps);
        dict_set_i32(d, *p_kFigSupportedFormat_VideoMaxFrameRate, spec.max_fps);
        if (p_kFigSupportedFormat_VideoIsBinned)
            p_CFDictionarySetValue(d, *p_kFigSupportedFormat_VideoIsBinned, *p_kCFBooleanFalse);
        if (p_kFigSupportedFormat_VideoScaleFactor)
            dict_set_f32(d, *p_kFigSupportedFormat_VideoScaleFactor, 1.0f);

        st->formats[i].width    = spec.w;
        st->formats[i].height   = spec.h;
        st->formats[i].pixfmt   = spec.pf;
        st->formats[i].min_fps  = spec.min_fps;
        st->formats[i].max_fps  = spec.max_fps;
        st->formats[i].fmt_desc = fdesc;
        st->formats[i].dict     = d;

        p_CFArrayAppendValue(arr, d);
    }

    st->supported_formats_array = arr;
    return 0;
}

static OSStatus create_h6_stream(CFAllocatorRef alloc, H6Device *dev, uint32_t channel,
                                 FigCaptureStreamRef *outStream) {
    FigCaptureStreamRef sref = NULL;
    OSStatus err = p_CMDerivedObjectCreate(alloc, &kH6StreamVTable,
                                           p_FigCaptureStreamGetClassID(), &sref);
    if (err != 0 || !sref) {
        h6log("[h6isp] FAIL: CMDerivedObjectCreate(Stream ch=%u) err=%d\n", channel, (int)err);
        return err ? err : kFigBaseObjectError_AllocationFailed;
    }

    H6Stream *st = (H6Stream *)p_CMBaseObjectGetDerivedStorage(sref);
    memset(st, 0, sizeof(*st));
    st->dev         = dev;
    st->self_ref    = sref;
    st->channel     = channel;
    st->format_index = 0;
    st->min_fps     = 15;
    st->max_fps     = 30;
    st->ae_enabled  = 1;
    st->awb_enabled = 1;
    pthread_mutex_init(&st->lock, NULL);

    if (init_stream_formats(st, channel) != 0) {
        p_CFRelease(sref);
        return kFigBaseObjectError_AllocationFailed;
    }

    const void *qcb = p_CMBufferQueueGetCallbacksForUnsortedSampleBuffers();
    err = p_CMBufferQueueCreate(alloc, 6, qcb, &st->preview_queue);
    if (err != 0 || !st->preview_queue) {
        h6log("[h6isp] FAIL: CMBufferQueueCreate(preview ch=%u) err=%d\n", channel, (int)err);
        p_CFRelease(sref);
        return err ? err : kFigBaseObjectError_AllocationFailed;
    }
    err = p_CMBufferQueueCreate(alloc, 4, qcb, &st->still_queue);
    if (err != 0 || !st->still_queue) {
        h6log("[h6isp] FAIL: CMBufferQueueCreate(still ch=%u) err=%d\n", channel, (int)err);
        p_CFRelease(sref);
        return err ? err : kFigBaseObjectError_AllocationFailed;
    }

    *outStream = sref;
    h6log("[h6isp] created Stream ch=%u (%p) previewQ=%p stillQ=%p\n",
          channel, sref, st->preview_queue, st->still_queue);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Device Properties & Lifecycle                                              */
/* -------------------------------------------------------------------------- */
static OSStatus h6_device_copy_property(CMBaseObjectRef obj, CFStringRef key,
                                        CFAllocatorRef alloc, void *valueOut) {
    (void)alloc;
    if (valueOut) *(CFTypeRef *)valueOut = NULL;
    H6Device *dev = (H6Device *)p_CMBaseObjectGetDerivedStorage(obj);
    if (!dev || !key || !valueOut) return kFigBaseObjectError_InvalidParameter;

    char kname[128];
    cfstr_to_cstr(key, kname, sizeof(kname));

    if (key_eq(key, p_kFigCaptureDeviceProperty_StreamArray)) {
        *(CFTypeRef *)valueOut = p_CFRetain(dev->stream_array);
        h6log("[h6isp] Device CopyProperty(%s) -> 2 streams\n", kname);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureDeviceProperty_Clock)) {
        *(CFTypeRef *)valueOut = p_CFRetain(p_CMClockGetHostTimeClock());
        h6log("[h6isp] Device CopyProperty(%s) -> HostTimeClock\n", kname);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureDeviceProperty_FirmwareVersion)) {
        CFMutableDictionaryRef d = dict_create();
        if (p_kFigCaptureStreamPropertyValue_FirmwareName)
            dict_set_cstr(d, *p_kFigCaptureStreamPropertyValue_FirmwareName, "Poseidon-H8");
        if (p_kFigCaptureStreamPropertyValue_MetadataVersion)
            dict_set_i32(d, *p_kFigCaptureStreamPropertyValue_MetadataVersion, 1);
        *(CFTypeRef *)valueOut = d;
        h6log("[h6isp] Device CopyProperty(%s) -> Poseidon-H8\n", kname);
        return 0;
    }
    if (key_eq(key, p_kFigCaptureProperty_SupportedPropertiesDictionary)) {
        CFMutableDictionaryRef d = dict_create();
        add_supported_prop(d, p_kFigCaptureDeviceProperty_StreamArray, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_Collection);
        add_supported_prop(d, p_kFigCaptureDeviceProperty_Clock, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_Clock);
        add_supported_prop(d, p_kFigCaptureDeviceProperty_FirmwareVersion, p_kFigCapturePropertyReadWriteStatus_ReadOnly, p_kFigCapturePropertyType_Collection);
        *(CFTypeRef *)valueOut = d;
        h6log("[h6isp] Device CopyProperty(%s) -> dict\n", kname);
        return 0;
    }

    h6log("[h6isp] Device CopyProperty(%s) -> NOT FOUND (-12784)\n", kname);
    return kFigBaseObjectError_PropertyNotFound;
}

static OSStatus h6_device_set_property(CMBaseObjectRef obj, CFStringRef key, CFTypeRef value) {
    (void)obj;
    (void)value;
    char kname[128];
    cfstr_to_cstr(key, kname, sizeof(kname));
    nh_log("device ignored key=%s (original noErr)",kname);
    h6log("[h6isp] Device SetProperty(%s) -> ignored (noErr)\n", kname);
    return 0;
}

static void h6_device_shutdown_isp(H6Device *dev) {
    if (!dev) return;
    pthread_mutex_lock(&dev->transition_lock);
    dev->closing=true;
    pthread_mutex_lock(&dev->isp_lock);
    if(dev->held_sensor)(void)switch_drop_hold_locked(dev,"device-finalize");
    else if(dev->conn)(void)switch_close_locked(dev);
    pthread_mutex_unlock(&dev->isp_lock);
    pthread_mutex_unlock(&dev->transition_lock);

    if (dev->rl_thread_started) {
        dev->rl_stop = 1;
        if (dev->rl) p_CFRunLoopStop(dev->rl);
        if(pthread_join(dev->rl_thread, NULL)!=0) {
            h6log("[mode-switch-v1] runloop join failed; retaining callback identities\n");
            return;
        }
        dev->rl_thread_started = 0;
    }
    /* Runloop has exited; no further callbacks can dereference tickets. */
    while(dev->sessions) {
        H6Session *s=dev->sessions;
        dev->sessions=s->next;
        /* No release until the notification runloop is joined and the
         * user client is confirmed closed. Quarantine on ambiguous close. */
        if(!dev->conn && !dev->transition_fault)
            for(unsigned i=0;i<META_SUSTAIN_LIMIT;i++)
                if(s->metadata_tickets[i].surface)
                    p_CFRelease(s->metadata_tickets[i].surface);
        if(!dev->conn && !dev->transition_fault)meta_ring_release(s);
        free(s);
    }
}

static OSStatus h6_device_invalidate(CMBaseObjectRef obj) {
    H6Device *dev = (H6Device *)p_CMBaseObjectGetDerivedStorage(obj);
    if (!dev) return 0;
    h6log("[h6isp] Device Invalidate\n");
    for (int i = 0; i < H6_NUM_STREAMS; i++) {
        if (dev->streams[i]) h6_stream_stop(dev->streams[i]);
    }
    h6_device_shutdown_isp(dev);
    return 0;
}

static void h6_device_finalize(CMBaseObjectRef obj) {
    H6Device *dev = (H6Device *)p_CMBaseObjectGetDerivedStorage(obj);
    if (!dev) return;
    h6log("[h6isp] Device Finalize\n");
    for (int i = 0; i < H6_NUM_STREAMS; i++) {
        if (dev->streams[i]) h6_stream_stop(dev->streams[i]);
    }
    h6_device_shutdown_isp(dev);
    if (dev->stream_array) { p_CFRelease(dev->stream_array); dev->stream_array = NULL; }
    for (int i = 0; i < H6_NUM_STREAMS; i++) {
        if (dev->streams[i]) { p_CFRelease(dev->streams[i]); dev->streams[i] = NULL; }
    }
    pthread_mutex_destroy(&dev->isp_lock);
    pthread_mutex_destroy(&dev->transition_lock);
}

static OSStatus nh_device_copy(CMBaseObjectRef obj, CFStringRef key, CFAllocatorRef a, void *out) {
    OSStatus rc = h6_device_copy_property(obj,key,a,out);
    nh_property("device","copy",obj,key,rc,rc == 0 && out ? *(CFTypeRef *)out : NULL);
    return rc;
}
static OSStatus nh_device_set(CMBaseObjectRef obj, CFStringRef key, CFTypeRef val) {
    nh_property("device","set-enter",obj,key,0,val);
    OSStatus rc = h6_device_set_property(obj,key,val);
    nh_property("device","set-return",obj,key,rc,NULL);
    return rc;
}

static const CMBaseClass kH6DeviceBaseClass = {
    1,                          /* version */
    sizeof(H6Device),           /* derivedStorageSize */
    NULL,                       /* init */
    h6_device_finalize,         /* finalize */
    NULL,                       /* equal (was mistakenly invalidate!) */
    NULL,                       /* copyFormattingDescription */
    nh_device_copy,             /* copyProperty */
    nh_device_set,              /* setProperty */
    NULL                        /* reserved */
};

static const uint32_t kH6EmptyDerived = 0;

static const CMBaseVTable kH6DeviceVTable = {
    0,                          /* version */
    &kH6DeviceBaseClass,
    &kH6EmptyDerived
};

/* -------------------------------------------------------------------------- */
/* Exported Entry Point: H6ISPCaptureDeviceCreate                             */
/* -------------------------------------------------------------------------- */
__attribute__((visibility("default")))
OSStatus H6ISPCaptureDeviceCreate(CFAllocatorRef allocator,
                                  CFDictionaryRef options,
                                  FigCaptureDeviceRef *outDevice) {
    (void)options;
    h6log_init();
    h6log("[h6isp] ============================================================\n");
    h6log("[h6isp] H6ISPCaptureDeviceCreate(alloc=%p, outDevice=%p)\n", allocator, outDevice);

    if (!outDevice) return kFigBaseObjectError_InvalidParameter;
    *outDevice = NULL;

    if (resolve_all_symbols() != 0) {
        return -1;
    }

    FigCaptureDeviceRef devRef = NULL;
    OSStatus err = p_CMDerivedObjectCreate(allocator, &kH6DeviceVTable,
                                           p_FigCaptureDeviceGetClassID(), &devRef);
    if (err != 0 || !devRef) {
        h6log("[h6isp] FAIL: CMDerivedObjectCreate(Device) err=%d\n", (int)err);
        return err ? err : kFigBaseObjectError_AllocationFailed;
    }

    H6Device *dev = (H6Device *)p_CMBaseObjectGetDerivedStorage(devRef);
    memset(dev, 0, sizeof(*dev));
    pthread_mutex_init(&dev->isp_lock, NULL);
    pthread_mutex_init(&dev->transition_lock, NULL);

    CFMutableArrayRef arr = p_CFArrayCreateMutable(allocator, H6_NUM_STREAMS, p_kCFTypeArrayCallBacks);
    if (!arr) {
        p_CFRelease(devRef);
        return kFigBaseObjectError_AllocationFailed;
    }

    for (uint32_t ch = 0; ch < H6_NUM_STREAMS; ch++) {
        err = create_h6_stream(allocator, dev, ch, &dev->streams[ch]);
        if (err != 0) {
            p_CFRelease(arr);
            p_CFRelease(devRef);
            return err;
        }
        p_CFArrayAppendValue(arr, dev->streams[ch]);
    }
    dev->stream_array = arr;

    *outDevice = devRef;
    h6log("[mode-switch-drain-v4] loaded mode=%s\n",!access(SWITCH_FAST_FLAG,0)?"fast":!access(SWITCH_DRAIN_FLAG,0)?"drain":"cold");
    h6log("[h6isp] H6ISPCaptureDeviceCreate OK -> dev=%p (back=%p, front=%p)\n",
          devRef, dev->streams[0], dev->streams[1]);
    return 0;
}

/* Compiler runtime support for the 32-bit standalone link. */
uint64_t __udivdi3(uint64_t n, uint64_t d) {
    uint64_t q = 0, r = 0;
    if (!d) return 0;
    for (unsigned i = 0; i < 64; i++) {
        bool carry = (r >> 63) != 0;
        r = (r << 1) | (n >> 63);
        n <<= 1;
        q <<= 1;
        if (carry || r >= d) { r -= d; q |= 1; }
    }
    return q;
}
