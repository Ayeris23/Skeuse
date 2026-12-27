# SkeuSE continuous camera metadata v1.6 — native HDR role metadata

## Why this trial

The v1.5 log completed all three four-frame HDR sequences, including verified
frame-specific exposure times and ISO. The original JPEG comparison established
that both SE outputs (IMG_0187 and IMG_0188) were marked CustomRendered=4,
whereas the known-good iPhone 5 and 6S pairs each contained an original
(CustomRendered=4) and HDR result (CustomRendered=3). The SE second JPEG
matches the bright constituent (1/30 s ISO 50), not a correctly identified
HDR result. Apple’s original A9 H6ISP binary exposes explicit per-frame
PreBracketingFrame and BracketedCaptureSequenceNumber metadata keys. Neither
was present in the v1.5 bridge. In the stock binary, the pre-bracketing field
is numeric and the bracket sequence is firmware index + 1.

This trial resolves Apple's actual runtime CFString symbols (no guessed
literal keys). On measured HDR only, the independent still dictionary gets
the following role values, before the existing measured exposure/ISO
attachment. Both are read back from the actual sample before enqueue.

| Step | Role | PreBracketingFrame | BracketedCaptureSequenceNumber |
| --- | --- | --- | --- |
| 0 | reference | 1 | absent |
| 1 | +2 EV requested | 0 | 1 |
| 2 | 0 EV requested | 0 | 2 |
| 3 | -2 EV requested | 0 | 3 |

The absence of an index on the reference and 1-based index on bracket
inputs follow the A9 binary’s conditional index emission. The exact
iOS 6 consumer contract is not independently proven; this is a focused,
reversible compatibility trial. Missing runtime symbols reject the measured
HDR request before exposure changes. A failed role attachment/readback does
not advance the bracket, and the existing bounded retry path is unchanged.
Nothing sets the final JPEG CustomRendered field or creates a fake HDR asset.
Only Apple's downstream pipeline can produce and identify the final HDR.

Keep the established ring ownership, preview, video, warm switching,
12MP still allocation and format description, native HDR request,
AE targets, settling timings, and measured exposure/ISO unchanged.
Underexposure in v1.5 was less than requested; defer exposure calibration
until the genuine fusion handoff is working.

## Installation

In the existing v1.5 directory, close Camera and run:

    python3 recovery.py hdr-off
    python3 receive.py off

Ensure HDR capability is off. In the v1.6 directory:

    ./build.sh
    python3 receive.py install
    python3 receive.py hdr

This verifies the installed prior build and firmware, uses the existing
guarded HDR capture plist and arms continuous measured metadata and validated
warm switching. The existing v4 fast-switch flag must be enabled.

Open Camera in rear Photo. Enable Keep Normal Photo in Settings if desired.
Take a stationary high-contrast scene first with HDR off, then with HDR on,
and give the native still queue time to finish. After successful captures,
try zoomed HDR and Photo/Video switching. Stop if the viewfinder or shutter locks up; do not force repeated captures. Do not combine this trial with
other HDR or AE experiments.

    python3 receive.py fetch

Send the log and preferably a ZIP of the original HDR and normal JPEG pair,
so Dimensions, EXIF, exposure and ISO can be compared without the conversion
performed by chat image uploads. The log contains [metadata-hdr-v1] four
per-frame publication records (frame, exposure_us, iso_milli, target and
requested_ev), luma selection statistics, actual completion status, and
all existing metadata/preview/switch counters. The new [native-hdr-roles-v1] lines identify availability of the two symbols and verify reference/sequence values. A verified role is not proof of downstream fusion; inspect the original JPEG pair.

To return to normal measured Photo, including warm switch:

    python3 recovery.py hdr-off
    python3 receive.py warm

If Camera freezes, close it; reboot only if needed. All experimental DMA
arms are volatile. HDR capability and the measured requirement are
persistent, so disable HDR before restoring/rearming. If the phone rebooted,
the existing v4 fast-switch arm may also need reinstatement. To restore the
exact v1.5 plugin after disabling HDR:

    python3 receive.py off
    python3 receive.py restore

## Receiver ownership

- Preserve the four reusable 16 KiB metadata buffers, 64 KiB nominal total.
- Each submission carries a unique nonzero 32-bit token (cookie) for the
  entire lifetime of the device object. A pthread thread-specific key binds
  the IOKit notification thread to its existing device. This lets the
  receiver match the current token without allocating/dereferencing
  per-frame callback objects. Old tokens are ignored even after refill,
  drain, or a new session. Session/ticket lifetime remains tied to runloop
  join. The device refuses token wraparound.
- A known standalone metadata return, including an untouched metadata
  payload, is ownership-only. Check the returned IDs and firmware DMA guard,
  mark the returned surface available, and requeue without attaching its
  data anywhere. A known multi-ID batch with unclear pairing similarly
  returns ownership only. Only an exact one-image/one-metadata completion
  can propagate calibrated ISO and exposure. Missing or malformed metadata
  skips the associated image; a current metadata token permits recycling
  without making a data claim. An image-only-origin pair with invalid
  freshness remains a hard fault. Never use a prior frame's measurements.
- A proven current metadata cookie allows a malformed/nonmonotonic payload
  to be discarded rather than freezing the viewfinder. Guard corruption,
  callback envelope/ownership violations, and ambiguous submissions remain
  hard faults: no speculative DMA reuse.
- Preserve independent host and firmware counters. Continue on forward
  gaps. The source metadata is copied/decoded synchronously before
  resubmission, then handed to the same existing image worker.
- Avoid copying an entire 12 MP preview when the downstream queue is
  already full, except for a pending independent still request.
- Stop remains ownership-only. With the explicit warm arm, a fully returned
  image and metadata ring can be retained until a new preview or confirmed
  cold close. Otherwise the existing cold client close is mandatory. Preview and capture keep their
  independent metadata dictionaries and no placeholder capture is silently
  substituted while ring is active.

## Validation

Host-side tests execute the actual HDR role helper against typed mock objects
and the isolated still helper against mock queues/attachments. Tests cover
all four role values, missing symbols, aliasing keys, invalid indices,
pre-existing keys, allocation failure, wrong mode/type/sequence, rejection
before publication, ownership cleanup and installer/rollback. The real
C source passes host syntax checks. Apple armv7s linkage and target
behavior have not been tested in this environment; the Mac build and actual
iOS 6 device are needed. The existing measured bracket, metadata ring,
mode switching, and firmware behavior are not changed.

One inherited AE-era checksum test fails identically in unmodified v1.5:
it fingerprints structures from before the later camera metadata work.
It is retained unchanged. The additional test_hdr_roles_scope.py fingerprints
the actual v1.5 stream type, frame callback, stop, and switch ownership
sections, proving they are unchanged by this trial.
