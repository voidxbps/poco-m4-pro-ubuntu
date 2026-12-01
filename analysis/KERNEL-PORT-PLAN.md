# Mainline kernel / Panfrost port for fleur (mt6781) — status

Started 2026-12-01 after backing up Wi‑Fi (`WIFI-BACKUP.md`).

## Why this path
The vendor 4.14 + `mali_kbase` + PanVK 26 stack has no working GPU→scanout
zero-copy path (see `GPU-RESEARCH.md`): `VK_KHR_display` has 0 displays,
dma-buf import/export crashes or returns `OUT_OF_HOST_MEMORY`, and Mesa 21
EGL/GBM export segfaults. The mediated compositor peaks at ~3.3 fps.

A real 60 Hz hardware-composited desktop therefore needs upstream DRM/KMS
(Panfrost) on a newer kernel.

## What exists
- Mainline tree cloned on device: `/data/kernel-port/linux-mainline`
  (Linux 7.4-rc5 shallow clone, 2.0 GB).
- Panfrost driver is present: `drivers/gpu/drm/panfrost/`.
- Mainline has **no mt6781 device tree** (checked `arch/arm64/boot/dts/mediatek`).
  Closest reference is `mt6779.dtsi` (288 lines) plus `mt6893-pinfunc.h`.

## Measured size of the port
- Vendor DT: `arch/arm64/boot/dts/mediatek/mt6781.dts` — 5077 lines,
  `fleur.dts` — 499 lines.
- Unique `mediatek,*` compatible strings in those files: **388**.
- Mainline kernel source contains ~1375 MediaTek compat strings; roughly
  **385 of the 388 vendor strings are not supported** in mainline.

That means the port is not a matter of enabling a config option: clocks,
pinctrl, power domains, display/DSI, UFS/eMMC, PMIC and touch bindings all
need mainline drivers or new DTS bindings.

## Staged plan (no boot attempts until stage 4)
1. **Inventory** (done): vendor DTS compat strings vs mainline support.
2. **Minimal boot DT**: port only CPU/timer/GIC/UART/clock/pinctrl + PMIC,
   enough to boot to a shell with serial/ADB. Validate with `dtc` and QEMU
   where possible.
3. **Storage + display**: eMMC/UFS and DSI panel, then `panfrost` GPU node
   with CPU/GPU clocks and regulators. Goal: `/dev/dri/card0` on Panfrost.
4. **Userspace**: Mesa Panfrost EGL/GBM + Weston/KWin DRM backend; verify
   `glxinfo`/`eglinfo` report Panfrost (not Zink) and measure fps.
5. **Only then** flash a boot slot, keeping slot `b` (OrangeFox) and the
   Wi‑Fi backup intact for rollback.

## Stage 2 result (2026-12-01)
- `mt6781.dtsi` and `fleur-mainline.dts` compile into `fleur-mainline.dtb`
  (3145 bytes) with the mainline `dtc`.
- `make ARCH=arm64 -j4 Image.gz` succeeded: 16 MB `Image.gz` at
  `arch/arm64/boot/Image.gz`. Host build deps installed: `bc`, `libssl-dev`.
- Android boot image built at `/data/kernel-port/fleur-mainline-boot.img`
  (16 MB, header v4, valid `ANDROID!` magic) with an empty ramdisk.
- Backups taken before any flash:
  - `/data/backups/boot_a_original.img` (64 MiB, md5 `30a911ea908432e8dcdf5307a07570f7`)
  - `/data/backups/boot_b_original.img` (8 MiB, md5 `ab16d64fecf53de45ced5dc7c970f2ec`)
  - `/data/backups/recovery_b.img` (8 MiB, same md5 as boot_b)
- Recovery path under verification: `fastboot` is available on the host and
  both boot slots are 64 MiB, so the 16 MB test image can be flashed and
  rolled back with `fastboot flash boot_a <backup>`.

**Important limitation:** this stage-2 boot image has no initramfs and no
UFS root, so it cannot boot Ubuntu — it is only for validating early kernel
startup. There is no serial console on this device, so a blind flash gives
no diagnostics; stage 3 (UFS + DSI + Panfrost) must be compiled and validated
before flashing.

## Stage 3 progress (2026-12-01)
- Added UFS node (`stage3-ufs.dtsi`) using `mediatek,mt8183-ufshci` compatibility
  with vendor register base `0x11270000` and SPI 289; PHY at `0x11fa0000`.
- Added `mfgcfg` + `gpu@13000000` Panfrost node with `arm,mali-valhall-jm`
  compatibility and vendor interrupts 274–278; enabled
  `COMMON_CLK_MT6779_MFGCFG` and `MT6779_MMSYS` in `.config`.
- `fleur-mainline.dtb` compiles cleanly (3844 bytes) with UFS and GPU nodes.
- `Image.gz` rebuilt after config changes; `make modules` still running.

Still missing before a boot attempt: DSI/panel node and initramfs with a real
rootfs (Ubuntu currently lives in a loop file on `/data`, not directly on a
UFS partition).

## Risks / expectations
- This is a multi-day-to-week kernel port, not a single-session change.
- Wi‑Fi will not work on the mainline kernel until the vendor modules are
  replaced; the backup makes that reversible.
- Booting an unvalidated kernel can leave the device unbootable; slot `b`
  recovery must be verified before any flash.


## Stage 3 build state (continued)
- `make modules` completed; `panfrost.ko` built and installed into the
  running Ubuntu rootfs at `/lib/modules/7.4.0-rc5-dirty/` (rootfs has 1.9 GB
  free). All mainline modules are now available to the new kernel.
- Recovered the existing Ubuntu initramfs from `boot_a` (34 MB gzipped,
  82 MB unpacked). It contains `gentoo-init.sh` which mounts the Ubuntu loop
  image `/data/gentoo.img` and `switch_root`s to `/sbin/init`. The initramfs
  can be reused with the new kernel because its binaries are static.
- Built a candidate boot image `/data/kernel-port/fleur-mainline-v4.img`
  (49.5 MB): header v4, new `Image.gz`, recovered ramdisk, `fleur-mainline.dtb`.
- Both boot slots backed up again:
  - `boot_a_original.img` 64 MiB, md5 `30a911ea908432e8dcdf5307a07570f7`
  - `boot_b_original.img` 64 MiB, md5 `670f9e4d52ddb53748f9a99db10c75fc`

Not flashed yet. Remaining risk: the device has no serial console, so a failed
boot gives no logs. Slot `b` recovery must be verified first.
