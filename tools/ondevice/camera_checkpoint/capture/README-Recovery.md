# SkeuSE Camera Recovery v1

AI-assisted GPL-2.0-or-later source-only recovery for N69AP/N69uAP,
iOS 6.1.4 (10B350). Review and validate on device before upstreaming.

## Why recover

On Dec 26, the experimental unpaced cfg 3 cadence trial was followed by
a whole-device black screen/hard lock on switching to Photo. After a
reboot, the new plugin was still installed, but /private/var/tmp had
lost the experiment flags, ISP logs and the entire temporary camera
rollback chain. The Panics directory was empty. No specific kernel
panic/cause has been established.

This restores the source from the prior *Native Widescreen Video Trial
v1*, not the unpaced cadence trial. No per-frame buffered trace or new
stream-stop diagnostics are included. The only C changes are paths for
persistent feature settings and logs, plus an installation marker.
Sensor modes, original paced video path, NV12 copies and native HDR
still isolation are the same as the earlier code. No Apple binaries,
firmware or capture plist shipped here.

## Recovery design

- Device and OS identity verified before the new plugin is installed.
- The actual on-device H6ISP plugin, AVCaptureSession plist and
  SystemVersion plist are captured byte-for-byte to a private local
  subdirectory recovery-backups/ on the Mac, then checkpointed under
  /Library/SkeuSECameraRecovery-v1/backup/ on-device. The device files
  must still match the Mac snapshot before replacing either.
- The live 12 MP capture plist must match the exact known geometry for
  rear Capture, Sensor, Preview and advertised format. A different
  configuration causes refusal, not blind replacement. Only the two
  previously changed HDR booleans are toggled. Front camera, video
  presets and other values are retained; the actual original bytes are
  separately saved. No need for the lost temporary backup chain.
- Installed plugin and both HDR plist variants are retained in
  /Library/SkeuSECameraRecovery-v1; mode commands refuse external edits.
  Ordinary install failures after file replacement attempt byte-exact
  rollback, never overwrite an existing recovery directory or backup.
- Flags are root-owned, readable by media services, and persistent under
  /Library/SkeuSECameraRecovery-v1/flags. The manual custom HDR request
  and volatile capture state remain temporary and are never armed by
  this package. Previous trial scripts must not be used.
- ISP/HDR log files are precreated mobile-owned under the persistent
  logs directory. h6log retains the original temporary fallback if the
  persistent log cannot be opened. No per-frame log flush at stream
  stop. HDR property tracing is optional and off by default; persistent
  logs can accumulate and should be monitored/fetched periodically.
- The existing AVE hardware encoder install resides independently
  under /Library/SkeuSEAVETrial-v1. Recovery checks its marker, files,
  socket and launchctl state; it does not modify it. If the bridge is
  absent or not running, don't attempt recording until diagnosed.

## Step 1 — recover the stable baseline

Close Camera. No active recording/call. On the Mac, extract this folder:

    ./build.sh && python3 recovery.py install

The install deliberately starts with native 12 MP NV12 photo (the
previously working full-resolution native rate), paced 1080p NV12 video
(cfg 4), HDR disabled **in the configuration as well as the bracket
flag**, and widescreen disabled. It restores the seven base flags, not
the unpaced experiment. The existing encoder plugin, daemon, and
launch plist are untouched. The backup is the actual post-crash state,
not the missing factory/prior stable backup.

    python3 recovery.py status

Check Recovery plugin installed, persistent transaction complete,
Capture plist HDR off, all seven base flags on, AVE bridge plugin
present, existing socket and running launchctl service. If any
indicator is unexpected, do not open Camera; send the output.

Once status looks correct test only ordinary Photo (12 MP)
and then short paced video in good light. Stop recording and switch
to Photo to check the previously problematic transition. Fetch:

    python3 recovery.py fetch

Do not proceed if another lockup occurs. A persistent log is retained
even after reboot, subject to the normal filesystem buffering of the
last writes. Do not repeatedly reproduce a system-wide crash.

## Step 2 — restore HDR independently

After normal Photo/Video and switching are stable, close Camera:

    python3 recovery.py hdr-on

This enables both the rear photo HDR plist fields and the native
bracket flag. Test normal and HDR shots, then inspect logs. Use
`hdr-off` to disable both. Native HDR is still experimental:
uncalibrated exposure, tagging issues, and possible image-quality
problems have not been fixed by recovery. No custom fusion is enabled.

## Step 3 — restore the wider, paced video mode

After HDR is stable, close Camera:

    python3 recovery.py wide

This selects the previously verified cfg 3 centered 4032x2268 crop,
1080p output, **original adaptive pacing**. It does not select cfg 7
or enable the crashed unpaced trial. Use `narrow` to return to cfg 4.
Widescreen's residual stutter is not fixed yet.

Optional `trace-on` / `trace-off` toggles detailed native HDR property
logging without changing HDR, wide geometry or pacing. Fetch includes
the tail of both persistent files plus AVE status and logs; logs are
not deleted by fetch.

## Recovery and rollback

The normal safe operating fallback is HDR off plus narrow video,
without replacing the recovered stable code:

    python3 recovery.py hdr-off
    python3 recovery.py narrow

If necessary, `python3 recovery.py restore` restores **the exact
post-crash pre-recovery bytes** of the camera plugin and capture plist,
and archives persistent state rather than deleting it. This is not a
factory or known-good rollback; the pre-recovery plugin is the crashed
experiment, so the recovered code and disabled options are preferred.
It refuses unrecognized changes. A failed/interrupted install retains
its files; don't delete backups or force the next install. Contact the
developer with the error; the Mac snapshot is another recovery path.
A hard power loss during the two-file transaction is not atomic; the
persistent snapshots and local checkpoint are what make recovery
possible.

USB SSH defaults to 127.0.0.1:2222. For Wi-Fi:
--host DEVICE_IP --port 22. The script intentionally uses a separate
read-only snapshot and guarded install SSH connection; expect two
password prompts if key authentication is not configured.

## Verification

Host source syntax, inherited C tests for geometry, pacing, HDR,
still isolation and other prior features, and recovery-specific
configuration/identity checks, mocked device transaction, rollback,
external-edit refusal, interrupted install rollback and persistent
mode switches after simulated deletion of /private/var/tmp.
Real Apple SDK linking and iPhone behavior are not verified here.
