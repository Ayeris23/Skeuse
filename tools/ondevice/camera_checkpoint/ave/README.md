# SkeuSE Hardware Video Trial v1

**Experimental, AI-assisted source trial for N69AP/N69uAP on the existing
SkeuSE iOS 6.1.4 environment with the inspected iOS 10 arm64 runtime.** Not a
general iOS encoder or a finished upstream patch. GPL-2.0-or-later; the
original encoder ABI code is adapted from SkeuSE, copyright KiwiOnGit.

## Build and test

Close Camera before installing. On the Mac with USB SSH forwarding active:

    ./build.sh
    python3 video.py install

This builds a 32-bit H264H2 encoder plugin, a 64-bit local VideoToolbox daemon,
and a 32-bit preflight client. The installer verifies the device, backs up its
currently installed encoder exactly, starts a new mobile-owned launchd job,
and **requires three successful hardware-compressed 1080p test samples** through
the same bridge before replacing the plugin. It then restarts Camera and
mediaserverd. No change to H6ISP, photo resolution, photo pacing, HDR,
capture plist, video-mode flags, kernels, or caches.

After install:
1. Open Camera, switch to Video, and observe the idle viewfinder.
2. Record a short 5–10 second clip with motion, then play it back.
3. Capture a normal photo again to check for regression.
4. On the Mac run:

       python3 video.py logs

If recording fails, submit the logs before restoring. Restore at any time:

    python3 video.py restore

The original exact encoder is restored; the new launchd job is unloaded and
its files archived. The trial persists across reboot until explicitly restored.
The installer refuses an existing trial directory rather than overwriting a
backup. If the install itself fails, it attempts rollback and retains logs.

If preflight passes but you see no bridge logs when recording, the plugin may
not be used by the active iOS 6 framework configuration. Do not assume success
from the preflight alone. If launchd cannot start the native arm64 helper on
your particular build, the old encoder remains installed.

## Design and limitations

- 32-bit plugin requests NV12 (420v). It accepts existing video-range NV12,
  full-range NV12 (converted), or BGRA (converted to video-range BT.709).
  BGRA conversion costs CPU time; the existing video-YUV flag is deliberately
  untouched for the first comparison.
- Each session creates one explicitly described, globally shareable staging
  surface. It copies the current frame, pads to a multiple of 16 in height/width,
  and aligns plane strides to 64 bytes.
- The mobile-only local socket sends the surface ID and validated plane
  descriptors once, then frame commands and compressed access units. No raw
  frames are sent over the socket. The arm64 daemon validates the specific
  native wrapper and repairs only its own local IOSurface descriptor.
- For 1920x1080, AVE encodes 1920x1088. The actual hardware-produced SPS crop is
  rewritten, and the actual SPS/PPS become the iOS 6 format description.
  The samples remain genuine H.264 with 4-byte NAL lengths; no re-encode.
- The daemon requests hardware-only encoding, 30 fps expectation, no frame
  reordering, and 12 Mbit/s nominal bitrate for 1080p. The output sample
  preserves original camera timestamps and durations. There is no silent
  switch to I_PCM if hardware fails.
- This is a synchronous one-buffer bridge, not an optimized pipeline. It
  intentionally drains each frame before reusing the buffer. Synthetic v11
  results establish encoder capacity, not Camera preview/capture frame rate.
  Audio synchronization, actual camera timestamps, Apple muxer compatibility,
  runtime stability, repeated recordings and mode switching still need real
  device testing.

Host checks: C syntax (Linux), Python and shell syntax, and actual libx264
Baseline and High profile 1920x1088 samples rewritten to 1920x1080 and decoded
with FFmpeg. The Apple SDK build / new daemon and Camera integration have not
been run in this environment. See tests/check_crop.py for the host crop test.
