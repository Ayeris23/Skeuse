# SkeuSE native HDR checkpoint v1

AI-assisted, GPL-2.0-or-later. Source-only upgrade for the exact existing
N69/N69uAP, iOS 6.1.4 (10B350), Poseidon, continuous camera v1.6 checkpoint.
No Apple binary, firmware, photo, or device log is distributed here.

## Changes

* Capture: after the existing exact-frame metadata ring has validated the
  image/metadata ownership, firmware sequence, exposure, and ISO, pass the
  gain words by value. On measured native HDR only, add AGC, sensorDGain,
  and ispDGain as CFNumber integers to the fresh still dictionary; verify
  the actual propagated CoreMedia attachment before queueing. Missing,
  duplicated, invalid, or mismatched gain metadata refuses the still.
* Source evidence: the supplied stock A9 H6ISP's
  GenerateAndAttachCoreMediaMetaDataDictionary reads unsigned 16-bit gain
  words from the AE section at +4, +8, +6 respectively (loads at image
  offsets 0x4cabc, 0x4cae8, 0x4cb14 in the supplied arm64 binary).
  These are the native Q8 values, not estimates from ISO. The trial proxy
  and its hardcoded ISO 23 / range 273 constants are not carried over.
* GPU: the established armv7s HDR repurpose path wants RG8-like packed
  luma at half logical width. The new companion uses a standalone 2C08
  IOSurface, prefilled from the luma plane, renders with the original
  shader, then synchronizes and copies the complete luma rows back.
  It does not touch chroma, normal bindings, tone curves, noise modelling,
  or the existing global libSkeuSECompat. It validates HDR UUID, caller
  and method offsets, method encodings, geometry, texture attachment,
  viewport, and current GL context. Failed copy-back returns an error.
  The temporary trace's import-slot metadata substitutions and GPU
  readback diagnostics are removed. Lazy image notification schedules
  hooks on a serial dispatch queue; a bounded poll allows startup warmup.
* Installation: only the H6ISP plugin, its recovery mirror and the
  mediaserverd launch plist change. The plist retains all prior fields
  and existing injection order; only the dedicated compatibility dylib
  is appended. Preserve prior v1.6 snapshots, firmware and AVE encoder.
  Persistent install survives reboot. The separate existing boot-arm
  checkpoint can then preserve the measured HDR mode after validation.
  The companion and original plist snapshots live at
  /Library/SkeuSEHDRNative-v1.

## Mac / phone instructions

Merge the ZIP into the root of the existing SkeuSE repository. The file
paths in the ZIP are repo-relative. Do not replace the old capture
directory wholesale; the ZIP is an overlay. Keep the phone connected
and SSH forwarding active. The tools default to root@127.0.0.1:2222.

If GainTrial-v2 is still loaded, first restore it using its existing
trace.py restore in the hdr_gpu/live_gain_v2 trial directory.
If a different temporary HDR trial is active, restore that one instead.
Do not leave a temporary HDR job or another GPU hook active.

From the repository root:

    cd tools/ondevice/camera_checkpoint/capture
    python3 persist.py status
    # If persistence was enabled, disable it before changing binaries:
    python3 persist.py disable
    ./build.sh
    (cd ../hdr_gpu/native && ./build.sh)
    python3 hdr_native.py install
    python3 receive.py hdr
    python3 hdr_native.py status

receive.py hdr requires the previous working v4 fast/warm switch and
measured metadata setup. Do not substitute recovery.py hdr-on; that
selects the legacy unmeasured mode instead. If the existing checkpoint
is missing or changed, install refuses; send the exact error instead of
bypassing a guard. hdr_native.py creates a local backup of the old
plugin and original media plist in capture/checkpoints/ as well as
retaining exact device backups.

Open Camera, take a normal shot and an HDR shot with Keep Normal Photo.
Try a contrast-rich scene, then several HDR shots. Check the saved
full-resolution originals, not just thumbnails. Close and reopen Camera
and test video and mode switching. Then run:

    python3 hdr_native.py collect

Expect four per-still lines with verified=1, distinct firmware frame
IDs, and three native Q8 gain values. The real 4032×3024 HDR output must
report FIX_RENDER_END ... copyback=1 bytes=12192768 for each of the two
packed output passes. Warmup 128×128 passes are not proof of correct
photo output. If installation logs show REFUSED or if actual photos
remain bad, collect before making more changes.

Only after this on-device verification:

    python3 persist.py enable --native-hdr
    python3 persist.py status

Reboot, verify status and take another HDR photo. If the existing
persistence prerequisites (native AE, fast switch and encoder checkpoint)
are missing, leave persistence disabled and report the failure. The
GPU companion and replacement plugin remain installed independently
of persistence.

## Rollback

Close Camera. If the boot checkpoint was enabled, disable it first:

    python3 persist.py disable
    python3 hdr_native.py restore
    python3 recovery.py hdr-off

The restore command rejects modified/unrecognized files and archives
the native directory after restoring the original media launch plist and
both prior plugin copies. It restores the prior buggy HDR behavior
unless HDR is turned off. If upload failed before a complete snapshot
was made, do not manually remove anything without checking status;
the prior active files were not changed during staging.

## Host verification

The real 32-bit iOS build and phone verification require the user's Mac
and phone. Linux host tests passed: exact gain mapping and attachment
verification (including missing/invalid and duplicate keys), isolated
still cleanup, continuous metadata receiver, packed-copy and UUID guards,
scope fingerprint, installer commit/restore/rollback, persistence.
An old AE compare test fails its inherited-code fingerprint even on the
unaltered v1.6 archive; no change was made to that earlier test.

The successful on-device v2 trial used an ISO-derived gain proxy; the
native values and the persistent deployment have not yet been tested
on the phone. Treat this as the first consolidated candidate, not a
verified release. No image processing or calibration adjustments have
been made.
