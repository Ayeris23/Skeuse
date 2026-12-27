# GPU/HDR compatibility handoff

## Goal
Preserve Apple's iOS 6 Camera/Photos HDR workflow on the A9-based first
generation iPhone SE. Use native sensor/ISP and original Apple HDR
processing, not a substitute fusion algorithm or artificial EXIF tag.

## Verified device baseline
- N69uAP, iPhone8,4, iOS 6.1.4 (10B350). Actual plugin is armv7s
  `/System/Library/MediaCapture/H6ISP.mediacapture`. Latest log shows 235664
  bytes and completed metadata-continuous-v1.6 recovery transaction.
- Normal images have native 4032×3024 still geometry. Full-stream rear
  photo, YUV photo and native photo rate enabled; measured frame-specific
  ISO/exposure uses the four reusable 16 KiB pool-1 DMA metadata buffers.
  Never substitute previous/stale exposure metadata; retain ownership,
  generation/cookie, guard and drain validations.
- Native widescreen uses cfg3, reported 4096×2304 readout trimmed to centered
  4032×2268 and 1920×1080 delivery. Existing AVE H.264 bridge uses native
  arm64 hardware encode and original timing. User previously tested clean
  unpaced video after v4 switch fix, with no reproducible panic in that test.
  Earlier hard locks lacked panic reports; do not call them proven solved.
- v1.6's last device log has two four-frame measured bracket sequences,
  all eight roles verified:
  reference PreBracketingFrame=1, index absent; exposures 1–3 have
  PreBracketingFrame=0 and BracketedCaptureSequenceNumber=1,2,3.
  Both actual runtime symbols were found. The sequences completed with
  four enqueued, zero failures, exposure target restored successfully,
  in 2595 ms and 2707 ms respectively.
- Example measured first v1.6 bracket (exposure × ISO), relative to reference:
  16665 us × 31.560 (reference); 33331 us × 57.016 (+1.85 EV);
  16665 us × 31.560 (0 EV); 8326 us × 35.528 (-0.83 EV). Targets
  are nominal +2/0/-2 EV, not yet calibrated. Second example reference
  33331 us × 34.410; bright ×57.680 at the same exposure, mid ×33.905,
  dark 8326 us × 41.688.
- Earlier v1.5 pair: two CustomRendered=4 JPEGs. In v1.6 the SE now
  produces a recognized HDR original (CustomRendered=4) and a processed
  HDR image (CustomRendered=3), matching stock iOS convention. User
  confirmed Photos identifies HDR and Keep Normal Photo yields both.
  The processed result is severely corrupted (pink/green and a horizontal
  doubled scene). The original is not similarly corrupted. Correct role
  metadata is a significant milestone, not proof of correct fusion.
  Do not manually tag the output or retune exposure to try to hide this.

## GPU boundary to investigate next
The stock HDR executable is not a standalone file on this hybrid rootfs.
It is embedded in the two dyld shared caches. On the user's Mac:
`~/Desktop/SkeuSE-Dyld/` (or wherever the two extracted caches were saved):

| Cache | Image VM address | Cache file offset | FigSampleBufferProcessorCreateForHDR |
|---|---:|---:|---:|
| armv7s | 0x3818a000 | 0x0818a000 | 0x3818b868 |
| arm64 | 0x19a626000 | 0x1a626000 | 0x19a627158 |

The path in both caches is `/System/Library/VideoProcessors/HDR.videoprocessor`.
The supplied diagnostic ZIP contains extracted image information. Both
images are valid Mach-O headers at these offsets; use the armv7s image for
the iOS 6 mediaserverd path first, and compare arm64 only as reference.
Do not assume modern Xcode includes dyld_shared_cache_util (user's Xcode
does not). Prior manual cache-table extraction worked.

Private Objective-C selector in the processor:
`texImageIOSurface:target:internalFormat:width:height:format:type:plane:invert:`.
There are separate Y / interleaved chroma shader inputs and bilateral/tone
processing. The existing repo's `tools/skeuse_gl_rowbytes.c`,
`tools/skeuse_iosurface_align.c` and `tools/skeuse_eagl_queue.c` are the
relevant compatibility surfaces to inspect. Ordinary GL upload rowbytes fixes
may not cover direct IOSurface plane binds; this is a **hypothesis**,
not a verified root cause. Plane layout, row stride, UV ordering or shader
format interpretation could also be involved. The stock iOS 6 capture config
uses full-range 420f; changing it blindly may break normal photo and metadata
compatibility.

Recommended order:
1. Start with read-only inspection of private selector callsites in the
   actual armv7s HDR processor; identify expected internalFormat/format/type,
   width/height, plane index, invert, return values and call context.
2. Compare those expectations with the v1.6 still IOSurface descriptors:
   actual base offsets/row bytes, plane sizes, pixel format & color range.
   Verify exact bytes and format description before/after publication.
3. Instrument only the GPU/IOSurface binding boundary in the relevant media
   process, with bounded logging and a disable switch; do not change stream
   callbacks, ownership, pacing, or HDR metadata in the first test.
4. Compare stock iPhone 5 native HDR with SE HDR normal+processed JPEGs.
   Determine whether plane binding or later rendering causes the duplicated
   output. Apply only the minimal compat patch when evidence supports it.
5. Validate normal photo, valid HDR JPEG pair, zoom, repeated sensor mode
   switching and video under the patched GPU path. Then tune actual
   EV targets/noise and processing quality.

## Evidence retained privately (not for Git)
- Source archive: SkeuSE-Metadata-Continuous-v1.6.zip.
- Device log: metadata-continuous-v1.6-20261227-164700-515837.log.
- Original JPEG comparisons: Archive(7).zip.
- Extracted HDR processor diagnostics: SkeuSE-HDR-Binaries.zip.
- Earlier HDR processor diagnostic: skeuse-hdr-processor-20261227-165415.zip.
Keep these in the private project/Library or local Mac. Never commit
proprietary Apple binaries, caches, firmware or personal test shots.
