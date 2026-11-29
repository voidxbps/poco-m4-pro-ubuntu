# Ubuntu 20.04 on POCO M4 Pro (`fleur`) — Analysis & Study

**Date:** 2026-11-28
**Device:** connected over ADB, serial `FMIZIRT4YP5TTORG`, currently **OrangeFox recovery**
**Reference:** <https://github.com/voidxbps/poco-m4-pro-gentoo>
**Method:** read-only inspection of the connected phone plus the reference repository and UBports/Halium docs. No partitions, slots, or files on the phone were modified; the 12 GB rootfs image was mounted **read-only** and detached afterwards.

---

## 1. Scope: which device, and which "Ubuntu 20.04"

Two phones are sold as "POCO M4 Pro", and only one matches the reference repo:

| Variant | Codename | SoC | Relevant here? |
|---|---|---|---|
| POCO M4 Pro **4G** / Redmi Note 11S | **`fleur`** | MediaTek Helio G96 / MT6781 | ✅ The connected device and the Gentoo repo target this one |
| POCO M4 Pro **5G** | `evergreen` / `evergo` | MediaTek Dimensity 810 | ❌ Different SoC; repo does not apply |

Confirmed on the device:

```
getprop ro.product.device  = fleur
getprop ro.product.model   = Redmi Note 11S/Poco M4 Pro
getprop ro.build.display.id= fox_fleur-eng 99.87.36 SP2A.220405.004 ... test-keys
getprop ro.boot.slot_suffix= _b
```

Also note: "Ubuntu 20.04" here is **native Ubuntu Focal (systemd) running on the phone**, *not* Ubuntu Touch. Evidence: `/etc/os-release` says `Ubuntu 20.04.5 LTS (Focal Fossa)`, PID 1 is `/lib/systemd/systemd`, and the UI is a framebuffer TTY — not Lomiri/Halium. There is no official Ubuntu Touch port for `fleur` on devices.ubuntu-touch.io; an experimental Halium 11 build exists only for the 5G `evergreen`. Porting Ubuntu Touch would be a separate, much larger project (Halium + libhybris + vendor blobs + device tree).

---

## 2. The reference Gentoo design (what is being reused)

The Gentoo repo boots the phone **natively** — no Android at runtime — by keeping the stock vendor kernel and replacing only the boot ramdisk:

1. **Boot image:** MediaTek header-v0, 64 MB, 2048-byte pages. Only `boot_a`/`boot_b` are changed; `vbmeta`, `dtbo`, `vendor_boot`, GPT stay stock. Kernel is the stock 4.14.186 vendor kernel; DTB is stock MT6781.
2. **Stage 1 `/init`:** minimal static ELF. Creates `/dev/block/sdc59` (major 259, minor 43), mounts f2fs `/data`, logs markers, execs a shell script.
3. **Stage 2 (`gentoo-init.sh`):** mounts `/proc` and `/sys`, attaches `/data/gentoo.img` (12 GB sparse ext4) to loop0 via a raw-syscall helper, mounts it on `/newroot`, `mount --move /data /newroot/data`, `switch_root` to `/sbin/init`.
4. **Userspace:** real OpenRC; rootfs is a Gentoo arm64 stage3 plus TWRP's `/system` runtime (static `adbd`, `linker64`, libs) copied in.
5. **ADB:** USB gadget assembled from configfs + functionfs, UDC `musb-hdrc` bound **after** adbd opens the function — key ordering requirement. Key file `/data/misc/adb/adb_keys` must end with a newline.
6. **Display:** no GPU accel (Mali/TEEI sources missing), so `gentty` draws text into the DRM scanout buffer with raw ioctls (1080×2400 XRGB8888, Terminus 8×16 font), streams `/dev/kmsg`, and forks `/bin/login` on a pty.
7. **Control:** `/var/tmp/reboot-bootloader` triggers `reboot(RESTART2, "bootloader")` via a tiny static helper.

Known reference limitations: no GPU, Wi-Fi, Bluetooth, camera, fingerprint, modem or audio userspace; EOL 4.14 kernel. The experimental 6.18 LTS path is blocked (no mainline MT6781 drivers, no USB after boot).

---

## 3. What is actually on the device

### 3.1 Artifacts in `/data`

| File | Size | Role |
|---|---:|---|
| `gentoo.img` | 12 GiB sparse (347 MB allocated) | ext4 rootfs image, loop-mounted by the initramfs — now holds **Ubuntu**, not Gentoo |
| `ubuntu-fleur-boot.img` | 67,108,864 B (64 MiB) | native boot image (kernel + modified ramdisk) |
| `ubuntu-fleur-rootfs.tar.gz` | 56,085,482 B | Ubuntu 20.04.5 rootfs tarball (~148 MB unpacked, 7,369 entries) incl. TWRP `system/lib64` |
| `fleur-init` | 712,848 B | static aarch64 ELF, custom PID-1 shim (execs systemd) |
| `debug-init.sh`, `fleur-usb*.sh`, `fleur-adbd.sh`, `fleur-early-adbd.sh` | small | iterative ADB/USB debugging scripts |
| `drmterm-status` | 13 KB | DRM/TTY bring-up log |
| `kernel-init-ran`, `g2test.log` | small | boot/debug markers |

### 3.2 Boot image analysis

Unpacked with the repo's own `tools/unpack_boot.py`:

```
header_version=0  page=2048
kernel: size=11380162  addr=0x40080000   (gzip; 31,989,760 B uncompressed)
ramdisk: size=36068701 addr=0x47c80000   (gzip cpio; 3,392 files)
dt: size=2          (legacy MTK trailer, not a real DTB in this slot)
cmdline (effective): bootopt=64S3,32N2,64N2 twrpfastboot=1 buildvariant=eng
```

* The **kernel is byte-size-identical to the Gentoo `phase15-boot.img`** (11,380,162 B) and identifies as
  `Linux version 4.14.186-perf-g53519c057ebf ... clang 11.0.1 ... #1 SMP PREEMPT Thu Mar 2 16:37:51 CST 2023`.
  So the Ubuntu port deliberately reuses the only kernel with full MT6781 support.
* The ramdisk is the TWRP-derived ramdisk from the reference image, with a **modified stage-2 `gentoo-init.sh`**. It still contains reference helpers (`loopattach`, `busybox-gentoo`, `/system/bin/sh`). `/init` in the boot image is the reference stage-1 ELF; `fleur-init` on `/data` is a *newer* standalone PID-1 shim used during debugging (`FLEUR-INIT: exec systemd`).
* The modified `gentoo-init.sh` adds the crucial Ubuntu-specific step: mount `/dev` as tmpfs and create static device nodes null/zero/console/tty/ptmx/kmsg/random/urandom, `loop-control`, `loop0..7`, `sdc59`, `dri/card0`, plus devpts — *before* `switch_root`. Reason recorded in the script: **systemd 245 treats a failed devtmpfs mount as fatal and this vendor kernel has no working devtmpfs.**
* md5 of `ubuntu-fleur-boot.img` = `a48c0969a87353f20c6ac6ac02a5c384`. **Neither `boot_a` (f89c8729…) nor `boot_b` (670f9e4d…) currently contains this image** — the phone is in OrangeFox now, so the Ubuntu image is staged on `/data`, not flashed.

### 3.3 Rootfs analysis

`/etc/os-release`: `NAME="Ubuntu"`, `VERSION="20.04.5 LTS (Focal Fossa)"`, `VERSION_CODENAME=focal`, with `systemd` 245, `getty`, `networkd`, `resolved`, `timesyncd`, `logind`, dbus. TWRP libs/binaries live under `/system` (copied in exactly as in the Gentoo port) so `adbd` and `busybox-gentoo` work.

Enabled systemd units (`multi-user.target.wants`):

```
fleur-adbd.service  fleur-control.service  fleur-usb.service
ondemand.service    remote-fs.target       systemd-resolved.service
```

Direct mapping from the reference:

| Gentoo reference | Ubuntu port on device |
|---|---|
| `boot/phase15-boot.img` | `ubuntu-fleur-boot.img` (same kernel, Ubuntu ramdisk) |
| `initramfs/mkinit2.c` + `gentoo-init.sh` | same stage 1 + Ubuntu-aware `gentoo-init.sh` with tmpfs `/dev` |
| `/data/gentoo.img` ext4 loop | same file, now Ubuntu rootfs |
| OpenRC `/etc/local.d/00-usb.start` etc. | `fleur-usb.service`, `fleur-adbd.service`, `fleur-control.service` |
| `04-control.start` + `gentty` + `rebootboot` | `fleur-control.sh` + the same `sbin/gentty`/`sbin/rebootboot` binaries |
| ADB keys in `/data/misc/adb/adb_keys` | present, 713 B, ends in `0x0a` (newline ✅) |

---

## 4. What is proven to work

* **Native boot into Ubuntu userspace:** `/ubuntu-pid1.txt` contains `/lib/systemd/systemd`; `/ubuntu-bootmark.txt` records 28+ successful boots (latest `Sat Nov 28 05:11:37 UTC 2026`). PID 1 is real systemd, not a container/chroot.
* Root filesystem: ext4 on loop0 from `/data/gentoo.img`, `/data` moved inside the rootfs.
* initramfs → systemd hand-off logged: `K2-UBUNTU: switch_root -> /sbin/init (systemd)`.
* On-screen DRM console modeset works: `drmterm-status` shows `CARD-OK / MASTER-OK / SETCRTC-OK / MMAP-OK`, 1080×2400 @ clk 322629, 10,368,000-byte dumb FB, plane bound with `SETPLANE rc=0`. Kernel log confirms `gentty` created a GEM buffer via `mtk_drm_gem_create`.
* Reboot-to-fastboot control loop is running (`fleur-control.service`).
* Overall this is a genuine, mostly working port of the Gentoo architecture to Ubuntu 20.04 — not a theoretical exercise.

---

## 5. Open problems (with evidence and likely causes)

### 5.1 ADB gadget fails to bind — highest priority

From the systemd journal on the last boot:

```
configfs-gadget gadget: adding 'Function FS Gadget' --> -19
configfs-gadget musb-hdrc: failed to start g1: -19
udc musb-hdrc: soft-connect without a gadget driver
```

and from the adbd journal:

```
adbd W ... timed out while waiting for FUNCTIONFS_BIND, trying again
```

`-19` is `ENODEV`: the gadget is being bound to the UDC **before `adbd` has opened `/dev/usb-ffs/adb/ep0`**. The reference port avoids exactly this by binding the UDC in a *delayed, separate* step. The device currently contains three divergent versions of the USB setup:

1. Rootfs tarball `fleur-usb.sh` — binds UDC inline after `sleep 8` (old approach, racy).
2. Installed rootfs + `/data/fleur-usb.sh` (md5 `0b3dbab5…`) — **does not bind UDC**; comment says `fleur-usb-bind.sh` does it later. Uses VID/PID `0x22d9:0x2765` instead of the reference `0x18d1:0xd001`.
3. `/data/fleur-usb-bind.sh` — binds UDC after `sleep 10`, but `g2test.log` shows `UDC` becomes empty and `fleur-usb-bind.log` ends with `state=... not attached`.

Other minor USB issues: `mount: /dev/usb-ffs/adb: adb already mounted` (functionfs mount is being attempted twice), and `/sys/class/android_usb/android0/f_ffs/aliases` does not exist on this kernel (harmless but shows the script assumes a non-standard sysfs path).

**Fix direction:** replicate the proven reference ordering strictly — mount configfs/functionfs and start `adbd` first, confirm `/dev/usb-ffs/adb/ep0` is open, then write `musb-hdrc` to `g1/UDC` (optionally toggle `cmode`/`soft_connect`). Keep exactly one script responsible for the bind; make `fleur-adbd.service` start before (or independently of) the bind step, and drop the duplicate functionfs mount.

### 5.2 On-screen TTY login loop

`drmterm-status` repeatedly shows:

```
LOGIN-PID=610
LOGIN-EXIT status=0 - restarting
```

`/bin/login` exits immediately with status 0 and `gentty` restarts it, so the screen never reaches a shell prompt. The DRM part is fine; the problem is Ubuntu's login/PAM configuration versus what the Gentoo-built `gentty` expects (it uses its own pty and `/bin/login`; Ubuntu's `login` uses PAM with `pam_systemd`/`logind` and `/etc/securetty`, which is missing/empty in this minimal rootfs). Connector/CRTC IDs also drift (28/63 → 29/64), suggesting a modeset race with the vendor DRM driver.

**Fix direction:** either (a) supply Ubuntu's expected `/etc/securetty`, `/etc/pam.d/login`, `/run/systemd/seats` state for the pty, or (b) bypass `login` and spawn `agetty`/`sh` directly on the pty from `gentty`, then simplify to one connector/CRTC selection.

### 5.3 Platform-level limitations (same as the Gentoo reference)

* Vendor kernel 4.14.186 is EOL; no GPU acceleration, no Wi-Fi/BT, camera, fingerprint, modem/RIL, or audio userspace. The journal shows many vendor-driver probe failures (`fs16xx`/`fpc1022` fingerprint, `mt6358-sound` routes, "can't find secondary charger", `msdc` SD errors) — expected for a headless port and not boot-blocking.
* systemd 245 warnings (`modprobe@*.service` missing `/sbin/modprobe`, `kernel.yama.ptrace_scope` and `net.core.default_qdisc` sysctls absent) are cosmetic in this environment.
* Mainline 6.18 remains blocked by missing MT6781 drivers, so staying on the stock 4.14 kernel is the only practical path.

### 5.4 State/rollback caution

The Ubuntu boot image is **staged but not flashed**; OrangeFox currently owns the boot flow. Since A/B slots are in use, always flash the tested image to one slot, keep the known-good image in the other, and never flash a recovery into a slot you want to boot Ubuntu from. Restore path: re-flash the saved stock `boot_a`/`vbmeta_a` from a backup.

---

## 6. Recommended next steps (in order)

1. **Fix USB ADB ordering** (§5.1): consolidate to one bind script, start `adbd` before UDC bind, verify `state=configured` and `adb devices` shows `FMIZIRT4YP5TTORG` in Ubuntu.
2. **Fix the on-screen TTY** (§5.2): get `/bin/login` or `agetty` working on the gentty pty; lock the connector/CRTC to avoid the modeset race.
3. **Only then flash** `ubuntu-fleur-boot.img` to a single slot from OrangeFox/fastboot, with a verified-good image retained in the other slot and stock partitions backed up.
4. Decide the goal: keep this **native headless Ubuntu** path (closest to the reference repo, modest effort) or pursue **Ubuntu Touch 20.04** (Halium 11 + vendor blobs + device tree for `fleur`; no existing official port — a much larger project with no guarantee of modem/camera).
5. If Wi-Fi/camera/GPU are required, plan for the long-term mainline/vendor-driver work documented in `docs/KERNEL-6.18.md`; nothing in the current 4.14 setup will provide them.

---

## 7. Local analysis files created

```
analysis/device/
├── ubuntu-fleur-boot.img        (pulled from /data)
├── ubuntu-fleur-rootfs.tar.gz   (pulled from /data)
├── debug-init.sh, fleur-init, fleur-*.sh, drmterm-status, g2test.log
├── unpack_boot.py               (copy of reference tool used to unpack)
├── unpacked/{kernel,ramdisk,dt} and unpacked/rd/  (extracted ramdisk)
└── rootfs/                      (selected files extracted from the tarball)
```

Device state after analysis: unchanged — no loop devices attached, no extra mounts, same OrangeFox recovery session.

---

## 8. Fixes applied (follow-up)

Detailed diagnosis, scripts and application notes are in **`analysis/fixes/README.md`**.

* **ADB** — reordered the gadget setup into three systemd units:
  `fleur-usb.service` (configfs/functionfs prep only) → `fleur-adbd.service` →
  new `fleur-usb-bind.service` (waits for `/dev/usb-ffs/adb/ep0`, then binds
  `musb-hdrc`). Also removed the duplicate functionfs mount and restored the
  proven ADB VID/PID `0x18d1:0xd001`.
* **On-screen TTY** — the "login loop" was only a 60-second input timeout; no
  credentials had been typed. Root password is **redacted** in this public
  repository (recover it from your local notes). `LOGIN_TIMEOUT`
  was raised to 120 s and `tty-send`/`tty-read` helpers were staged.
* Staged to `/data/ubuntu-fixes/` and **applied into `/data/gentoo.img`** from
  OrangeFox, with originals backed up in `/data/ubuntu-fixes/backup/`.
  Verified: new scripts/units installed, `fleur-usb-bind.service` enabled,
  `LOGIN_TIMEOUT=120`, loop device cleanly detached.
* **No boot partition or slot was modified** — the Ubuntu boot image is still
  staged only on `/data`. Flashing it is the remaining step, to be done only
  with a known-good image retained in the other slot.
