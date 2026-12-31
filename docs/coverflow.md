# CoverFlow compatibility (V18)

Native-first artwork recovery for Music~iphone on iOS 6.1.4. Derived from the device-tested CoverFlowTrace V18, with diagnostic modes, file logging, method inventories, display timing, and JPEG recompression removed. Assisted by ChatGPT; review and verify on device before committing.

- Preserve native IOSurface/CGImage handoffs. Recover only a failed, exact-source baseline 4:4:4 JPEG request (format 0x1000feed), using ImageIO and the original bytes. Keep the V18 32-entry / estimated 32 MiB LRU and worker prewarm behavior.
- Preserve the native placeholder converter first. For the exact four stock `.s551` resources and verified L555 descriptor, decode the confirmed Morton layout with V18's transposed axes, retaining packed RGB555 and 1024-byte stride. Keep the native alternate decoder as a fallback. No changes to resources or renderer.
- Keep the crash guard, tracking all four placeholder slots per layer. Scope the converter to the exact NSData read by a stock getter, with exact method ABI checks. The diagnostic helper disassembly/address verification is replaced by these runtime checks. Unknown layouts are not software-decoded.
- Existing `music` enhancement preference and `/private/var/tmp/skeuse_no_music` disable the module on the next Music launch.

## Build and test

Remove the standalone trace with `python3 trace.py uninstall` from V18/V19 before deploying. Do not stack both implementations. From the repository root:

```sh
mkdir -p deploy/se_hardware/usr/lib
tools/build_compat.sh
```

Back up the currently installed compatibility dylib before pushing. The existing `tools/push_compat.sh push` uploads with SHA-256 verification and restarts accountsd/backboardd (brief black screen). Relaunch Music after deployment. Test previously missing covers, switching Now Playing, rapid scrolling, and stock placeholders. Compare against the iPhone 5; transient mirrored covers during fast animation are native behavior.

For rollback restore the backed-up full compatibility library using the existing deployment workflow and restart affected processes. The off-switch only disables this Music module, not other compatibility modules.

## Verification

Host Clang syntax check with warnings treated as errors, armv7s Mach-O object generation using minimal substitute headers (not an Apple SDK build), shell syntax check, and a synthetic Morton test covering all 262,144 pixel coordinates passed. V18 was tested on the device; this consolidated source has not been linked against the real SDK or tested on hardware. No binary is included. Base: supplied Skeuse_v3.2 snapshot; check the patch against your current checkout before applying.
