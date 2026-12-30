# Native H.264 playback (SE, iOS 6.1.4)

## Verified baseline

iPhone SE iPhone8,4 / N69uAP, iOS 6.1.4 (10B350), native iOS 10.2.1
ARM64 runtime and kernel. The former H.264 VideoToolbox plugin decodes using
FFmpeg on the CPU. On this device the old QuickTime playback lagged/desynchronized
while audio continued. The v1 hardware trial and v1.1 improvement instead request
the native ARM64 hardware-only H.264 decoder and deliver its output to the
original 32-bit media stack. This is a compatibility bridge, not a replacement
media player or encoder.

Device results (2026-12-30):

| Fixture | v1 throughput | v1.1 throughput | v1 copy ms | v1.1 copy ms |
|---|---:|---:|---:|---:|
| 1280×720 H.264 30 fps | 157.44 | 174.97 | 1.455 | 1.290 |
| 1920×1080 H.264 30 fps | 90.66 | 97.20 | 2.948 | 2.722 |

Each preflight copied 240/240 frames, validated all presentation timestamps and
matched four Y+UV samples. The v1 wrapper logged 240
IOSurfaceClientCopyValue warnings at each resolution; v1.1 logged none.
In live v1.1 playback, 3,494 emitted frames used direct IOSurface copying, with
zero fallbacks, zero copy errors and zero reported decoder errors. This included
720p, 1080p and portrait resolutions. Fifteen requests did not emit a frame in a
frequently flushed session (the reason is not separately established). Playback
was reported to behave as expected from iOS. These are frame transfer/processing
benchmarks, not screen presentation measurements or proof of every codec/profile.
Hardware-only decode was requested and accepted; the independent UsingHardware
property query was unavailable in the earlier probe.

This source integration retains the tested protocol, decoder vtable, hardware
selection, locking, and direct-copy algorithm. It changes the executable and
runtime paths, launchd label, and reduces routine logs. The newly named persistent
job, cold boot, and fresh-image integration need on-device validation. No Apple
firmware or compiled proprietary artifacts are included; developers use their
own local native runtime.

## Layout

- `tools/ondevice/h264hw/daemon64.c`: native VideoToolbox, local FigServer and
  session/lease server.
- `tools/ondevice/h264hw/plugin32.c`: legacy avc1 decoder vtable, adapted from
  `tools/ondevice/h264sw_videodecoder.c` (KiwiOnGit).
- `client.h`, `wire.h`: shared protocol and compatibility code;
  preflight and host test source are alongside them.
- `tools/build_h264hw_decoder.sh`: builds an ARM64 executable with a
  `/usr/lib/dyld64` loader and an ARMv7s plugin, plus a preflight helper.
  Outputs: ignored directory `tools/ondevice/out/h264hw/`.
- `deploy/h264hw/com.skeuse.videod.plist`: mobile user's boot-loaded job.
- `tools/stage_h264hw_decoder.sh`: offline iOS 6 staged-root helper;
  called by `tools/prepare_se_rootfs.sh` when the bridge has been built.
- `tools/build_flash_image.py`: preserves mobile ownership/mode of the special
  runtime directory when building flash archives.
- `tools/deploy_h264hw.py`: guarded live migration / recovery.

Persistent installed files:

```
/usr/libexec/skeuse_videod
/System/Library/LaunchDaemons/com.skeuse.videod.plist
/System/Library/VideoDecoders/H264H2.videodecoder
/Library/SkeuSEVideo/H264H2.videodecoder
/Library/SkeuSEVideo/original.videodecoder
/Library/SkeuSEVideo/run/decoder.sock
/Library/SkeuSEVideo/run/{daemon.log,daemon.err,plugin.log}
```

The run directory is 0700, mobile (501:501); the rest is root-owned.
The daemon uses RunAtLoad/KeepAlive. Global IOSurfaces are used because the old
runtime cannot access non-global native surfaces. The local socket is 0600 and
accepts root/mobile peers; global surface discoverability is a known constraint.
One decoded-frame copy into the legacy pool deliberately avoids lifetime races.
The old wrapper is retained as a per-session fallback if direct copying fails
(no retry on an unlock error). This is not an automatic software decode fallback.
Repeated successful flush logs are omitted and frame counters are reported every
600 calls and at session teardown. Logs append; monitor or archive/truncate them
during routine long-term maintenance.

## Build for a new SE iOS 6.1.4 rootfs

On a Mac with Xcode:

```sh
tools/build_h264hw_decoder.sh
# Existing rootfs build after extracting local Apple runtime and normal inputs:
tools/prepare_se_rootfs.sh /path/to/se-staging-rootfs
```

The offline rootfs script stages the service only if the ignored h264hw output
directory exists and the service/plugin were built. It checks iOS 6.1.4/10B350
and the ARM64 loader and shared cache are present. Before replacing the
decoder it preserves the preceding decoder as original.videodecoder, without
shipping that backup in Git. If you previously built the existing FFmpeg
software decoder using `tools/build_h264sw_decoder.sh`, that is the software
recovery path; if only the stock decoder was staged, the backup is stock and
may not decode on A9. The iOS 7 rootfs script, camera encoder, installer
repository, and kernel paths remain unchanged. Build a fresh tar/overlay from
the updated staging tree to incorporate the files into images; do not reuse an
older release overlay.

## Upgrade the live, already working v1/v1.1 trial

Do not restore or remove the working trial first. Stop active video playback
and recording. Ensure USB SSH is working. Use the two exact synthetic SKV files
from the v1.1 refinement package (included alongside the integration patch).
No fixture is tracked in the repo. The preflight verifies their SHA-256 hashes
and the expected pixel samples recorded above.

```sh
python3 tools/deploy_h264hw.py preflight --fixtures /path/to/fixtures
```

This builds and stages the permanent daemon/job, launches it independently,
and confirms the two known fixtures in direct mode at >=30 fps with exact
timestamps/sample checksums and zero IOSurfaceClientCopyValue warnings. The
existing system decoder and v1 trial daemon remain untouched. On a failed
preflight it unloads the new service and retains diagnostics. Do not install
unless both tests pass. The generated log is in ignored `work/video/`.

```sh
python3 tools/deploy_h264hw.py install
python3 tools/deploy_h264hw.py status
```

Install requires the live decoder still match the same preflight backup and
verifies hashes of both compiled components and the job. It atomically replaces
the plugin, restarts mediaserverd, then retires the previous trial's launchd job
while preserving its directory, old binaries and exact plist. Only the permanent
job should now be loaded. The original decoder and exact previously running
trial plugin are preserved under `/Library/SkeuSEVideo/`. Launchd should restart
the new service on subsequent boots; confirm this on the phone before marking
the persistent integration complete. Test Photos, web video, seeks, pause/resume
and portrait video as before, then:

```sh
python3 tools/deploy_h264hw.py logs
```

For cold-boot testing, use your normal tethered SkeuSE boot procedure (not a
blind reboot). After boot check status, play a clip, check logs and verify the
previous trial label is absent. The service has no dependence on the Mac or SSH
during playback.

## Recovery

If migration has trouble:

```sh
python3 tools/deploy_h264hw.py rollback
```

For a migrated phone this restores the exact previous trial plugin and, if
applicable, its previous launchd job before switching back; it then stops the
persistent decoder service. The original software decoder backup is untouched.
To return all the way to the software path, restore the previous trial first,
then use its existing rollback scripts (v1.1 `refine.py rollback`, then v1
`trial.py restore`). For a clean staged rootfs without a predecessor trial,
rollback restores the saved original decoder. The controller refuses to
overwrite an unrecognized live decoder revision. The staged files remain for
diagnostics. Re-enabling an offline-rootfs-installed bridge after rollback
requires restaging the rootfs or reviewing migration state, not blindly
overwriting the backup.

## Limits and tests

H.264 (avc1, 8-bit NV12) only: no HEVC, AV1, VP9, protected/FairPlay content
changes, or new camera encoding. Format recognition and power/thermal behavior
for long playback need additional testing; no universal compatibility claim.
The native service currently serializes decode requests, waits for completion,
and retains native output buffers until explicit ACK. A future codec backend
can use the bridge without changing native QuickTime UI.

The source package includes host validation for contiguous/padded planes and
invalid layout/lock cleanup. Run on a development host:

```sh
cc -std=gnu11 -O1 -fsanitize=address,undefined tools/ondevice/h264hw/tests/test_direct.c -ldl -o /tmp/sk-h264-test
ASAN_OPTIONS=detect_leaks=0 /tmp/sk-h264-test
python3 tools/ondevice/h264hw/tests/test_packaging.py
```

On Darwin the `-ldl` flag can be omitted. Host tests cannot verify Apple's
private ABI or launchd on the phone. AI-assisted integration; human verification
required under AI_POLICY.md before upstream submission.
