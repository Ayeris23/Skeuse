# SkeuSE camera checkpoint — 2026-12-27

**Target:** iPhone SE (N69AP/N69uAP, iPhone8,4), SkeuSE iOS 6.1.4
(10B350) with the existing A9/AppleH6CamIn runtime. AI-assisted,
GPL-2.0-or-later. Human review and real-device verification are required
before upstream submission (see repository AI_POLICY.md).

This is an additive source checkpoint, not a new ISP implementation. The
capture code is the exact Metadata Continuous v1.6 source previously built
and tested by Tyler; the encoder is Hardware Video Trial v1. Both contain
source, build scripts and prior guarded installers. No proprietary Apple
binaries, caches, firmware, private images, or device snapshots are in this
repository package.

## Add to your existing Git checkout

Extract the archive **at the repository root**. It adds only
`tools/ondevice/camera_checkpoint/` and does not overwrite
`tools/ondevice/h6isp_mediacapture.c`, the existing encoder, GPU
compatibility sources, or rootfs preparation scripts.

    git status --short
    git add tools/ondevice/camera_checkpoint
    git diff --cached --stat
    git diff --cached
    git commit -m "Checkpoint SE camera and hardware video compatibility" -m "Assisted-by: ChatGPT"

Review before committing. Do not commit device backups, build outputs, or
private diagnostic files. There is no automated Git push. This checkpoint
does not yet replace the legacy default clean-rootfs build path: its
recovery-based installer expects the existing tested device transaction.
A clean install/rootfs migration needs separate verification, particularly
initial creation of the 12 MP capture config and recovery flag tree and
deployment of the compatible arm64 AVE daemon/runtime. Do not simply copy
the newer capture C file over the older standalone file without its headers,
build support, recovery configuration, and encoder integration.

## Make the currently installed v1.6 device state persistent

Use the same Mac USB SSH forward (root@127.0.0.1 port 2222). Close Camera,
finish any recording, and keep a known boot/SSH recovery route available.
**No rebuild or reinstallation is needed on the current v1.6 phone.**
The existing exact plugin, plist variants, 12 MP flags and AVE daemon already
live outside /private/var/tmp. The new `capture/persist.py` adds one
guarded launchd job restoring the selected volatile arms on startup.

### Recommended normal photo/video checkpoint

Current tested status had HDR capability on. Since HDR fusion is still
corrupt, turn it off before saving the everyday baseline. This keeps the HDR
implementation and exact role-attachment code intact in the capture plugin:

    cd tools/ondevice/camera_checkpoint/capture
    python3 recovery.py hdr-off
    python3 receive.py warm
    python3 persist.py enable
    python3 persist.py status

The warm command requires the previously verified v4 fast-switch arm still
present. Enable refuses missing required arms rather than silently guessed
settings. It saves the existing native AE, exact-frame ring, guarded warm
switch and v4 fast arms; existing wide mode and other recovery flags already
persist separately. It snapshots unpaced video **only if already enabled**.
It will reject conflicting earlier experiments. The device and firmware
checks are for this exact known configuration, not arbitrary iOS builds.

### Optional: retain the exact experimental HDR state

If preserving the presently HDR-enabled setup is more useful for GPU
investigation than a usable everyday camera, close Camera and, **instead of**
the normal sequence above, run:

    cd tools/ondevice/camera_checkpoint/capture
    python3 persist.py enable --experimental-hdr
    python3 persist.py status

If currently in normal mode, use `python3 receive.py hdr` first. Only
intentionally use this checkpoint for diagnostic captures; HDR is recognized
by iOS but its fused image is visibly wrong. This option is not the default.

### Validate on hardware

The launchd helper is new and has only been tested offline. Confirm after a
normal reboot (not a deliberately induced panic):

    python3 persist.py status
    python3 receive.py status

Check the boot log for "Camera checkpoint restored", confirm native AE,
ring, warm and fast arms, and (if it was saved) unpaced switching. Check the
AVE job is running; take a normal photo, switch Photo/Video several times,
record 10 s, play back the clip, then switch back to Photo. In the HDR
checkpoint only, verify a four-frame sequence with Keep Normal Photo.
Do not repeatedly provoke hard locks. A reboot by itself does not prove
stability. If the boot log shows a guard failure or never appears, do not
assume the arms were restored; use status and troubleshoot over SSH.

### Disable before changing any camera configuration or binary

    python3 persist.py disable

This disables the launchd startup helper and archives its local snapshots;
it does not remove the current runtime arms or roll back the camera code.
Use the existing `recovery.py` and `receive.py` controls for those
operations. For example, after disabling persistence:

    python3 recovery.py hdr-off
    python3 receive.py off

If a hard lock recurs, leave Camera closed after reboot; disable persistence
as soon as SSH is available. The boot helper has no KeepAlive loop, never
starts Camera, never restarts mediaserverd, never replaces any system file
and only restores previously saved allowlisted arms when the exact handset,
OS, active and recovery plugins, plist, Poseidon firmware, AVE plugin,
encoder launchd plist and persistent mode flag state still match. If these
checks fail, no arms are restored. Boot failure does not alter existing
system backups. For emergency SSH access, remove only the enable marker:

    rm -f /Library/SkeuSECameraRecovery-v1/persistent-camera-v1/enabled

Then run `persist.py disable` when convenient. This preserves the legacy
volatile controls for the next GPU-focused experiment. If you set HDR off/on
or otherwise change config while persistence is enabled, the saved
configuration check deliberately refuses to restore next boot. Disable and
re-save only after verifying the new target state.

## Source / build

- `capture/`: exact Metadata Continuous v1.6 sources, inherited tools and
  tests, plus new `persist.py` and `tests/test_persist.py`.
  `./build.sh` builds with the Mac iPhoneOS SDK for armv7s.
  The historical v1.6 `receive.py install` expects the exact v1.5 trial
  transaction and validated firmware. It is not required for the current
  phone; do not run it again on v1.6.
- `ave/`: source of existing H264H2 encoder bridge and native arm64 AVE
  helper, with independent `./build.sh` and `video.py` installer/rollback.
  The existing AVE launchd service is already persistent. Do not reinstall on
  the current phone.
- `HANDOFF-GPU.md`: verified status and unresolved problem for the next chat.

Source provenance: Metadata Continuous v1.6 ZIP SHA-256
`432283713f6fad601c8c285e3995517f0e2df724afe27429a2848b333bf4aacd`;
`capture/src/h6isp_mediacapture.c` SHA-256
`f61c94d1baac2079715ed2e0dd425aae4b6dde139bb0bb1131234f79e3ddd486`.
No change to camera runtime source from that ZIP.

## Validation in this checkpoint

- Prior phone testing: real 4032×3024 photo capture, wide 1080p H.264
  recording using hardware AVE, fast switching, actual exposure/ISO data,
  genuine HDR asset recognition. Fused HDR has a known visual defect.
- New persistence tests: nine POSIX shell transaction/boot mock tests pass,
  including normal and experimental HDR boot, mismatch refusal, symlink
  rejection, optional unpaced preservation, disabled marker and rollback of
  persistence setup. Tests use a temporary local directory, not a phone.
- Inherited Python suite: 19 of 20 discovered tests pass, including the
  new nine. The pre-existing `test_ae_compare_install.TestAECompare.
  test_inherited_code_unchanged` checksum fails (old AE-era source hashes
  do not describe later metadata changes); it is not rewritten or hidden.
- Host C tests: HDR roles, independent still isolation, native bracket flow,
  mode-switch and continuous metadata mock tests pass. No Apple SDK rebuild
  or real-device reboot verification for the new persistence helper here.

Run new tests from `capture/`:

    python3 -m unittest discover -s tests -p test_persist.py -v

Review and validate on your SE before merging into the main build path.
