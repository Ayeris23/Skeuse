# SkeuSE Unpaced Switch Trial v1

AI-assisted GPL-2.0-or-later source-only experiment for N69AP/N69uAP
iOS 6.1.4 / 10B350. No proprietary binaries, firmware, device logs,
capture plist or checkpoints included. Verify on hardware before upstream.

## Purpose

The earlier unpaced/cadence attempts occasionally hard-locked the phone
during or around Camera mode switching. The absence of a panic report
means the precise kernel failure remains unconfirmed. v4 mode switching
has now completed 26/26 transitions with no cold-reset fallbacks, no
unconfirmed buffers at stop and no invalid initial preview frames.
This test isolates the earlier software pacing override on that baseline.

The entire H6Stream layout, current-generation completion callback,
v4 stop/drain and hold eligibility are byte-identical to v4 (host hash
tests). Only after selecting actual native rear cfg3, with established
1080p rear NV12 30 fps diagnostic eligibility, v4 fast armed and the
new separate volatile flag armed, clear trial_pace. No sensor rate or
exposure change; no new driver selectors, callback trace ring, output
queue limits, PTS changes, HDR or geometry changes. Adaptive observation
continues for diagnostics; valid frames are no longer deliberately
omitted by the software pacing gate, but queue pressure and no-buffer
conditions can still cause omissions. The sensor may deliver more
than 30 fps in bright light; the 30 fps diagnostics eligibility is a
requested path, not proof of hardware arrival cadence.

## Install and arm

Close Camera, stop any recording, and keep important data backed up.
The exact verified v4 plugin must be installed with v4 fast already armed.
If the phone was rebooted, first run v4's own fast command from the v4
folder before installing this package. Do not mix experimental trials.

From this new folder:

    ./build.sh && python3 unpaced.py install
    python3 unpaced.py on

Install saves byte-exact previous plugin both on the Mac and in a new
persistent transaction directory, and leaves all v4 persistent/volatile
settings unchanged. Pacing remains adaptive until explicitly armed.
On refuses if v4 fast is off or another experiment is armed. The
new arm expires on reboot, as does the v4 fast arm.

## Controlled trial

1. Open rear Photo, switch to Video at 1x and wait briefly. Before
   recording, switch back to Photo once. This tests the transition
   without encoder load.
2. Only if completely normal, return to Video, record a 5-10 second
   clip with a modest pan, stop recording, then return to Photo once.
3. Close Camera and fetch:

       python3 unpaced.py fetch

   Send the log and original MOV if available.

The startup marker must show [unpaced-switch-v1] cfg=3 pace=0
diagnostic=1 arm=1 v4-fast=1. Review v4 buffer-return, pending=0,
held-client, and first-published records. Check the real callback and
delivered-frame intervals, queue/full/no-buffer/errors and encoder
logs. If frames arrive substantially faster than 30 fps or the UI
misbehaves, stop testing and restore pacing.

Do not deliberately repeat a hard lock. A pass does not prove the
prior intermittent issue has vanished; it weakens the hypothesis of a
deterministic unpaced mode-switch failure. If a freeze occurs, reboot,
leave Camera closed, fetch logs before more captures and disarm:

    python3 unpaced.py fetch
    python3 unpaced.py off

Or restore the exact v4 plugin:

    python3 unpaced.py restore

Off removes only the new cadence arm and retains any current v4 arm.
Restore preserves earlier transaction backups and persistent flags.
After a hard lock, leave v4 fast disarmed until logs have been reviewed.

## Verification

Host optimized compilation (two inherited unused-function warnings);
four-condition gate truth table; v4 actual mock stop/hold/callback
lifecycle suite; hash checks for stream layout and stop/callback/hold
logic; POSIX shell transaction tests for exact baseline, conflicting
flags, reboot, off/restore, interrupted replacement, and unchanged
recovery config and encoder. Seven Python tests passed. Actual Apple
SDK link and phone behavior remain unverified.
