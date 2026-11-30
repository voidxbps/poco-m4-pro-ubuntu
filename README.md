# Native Ubuntu 20.04 on POCO M4 Pro 4G (`fleur`)

A complete, hand-written reverse-engineering project that boots **native Ubuntu
20.04.5 LTS (Focal, systemd)** directly on the POCO M4 Pro 4G / Redmi Note 11S
(codename `fleur`, MediaTek Helio G96 / MT6781) — with no Android running at
runtime, and with working ADB, Wi-Fi, on-screen display and GPU acceleration for
applications.

This repository contains **only the hand-written project**: research documents,
shell/Python/C sources, systemd units, configuration and the application scripts
installed into the device rootfs. It deliberately excludes all vendor firmware
images, kernel source trees, cross toolchains, compiled binaries and credentials
(see `.gitignore`).

---

## 1. Device scope and correctness

There are two phones sold as "POCO M4 Pro":

| Variant | Codename | SoC | Target? |
|---|---|---|---|
| POCO M4 Pro **4G** / Redmi Note 11S | `fleur` | MediaTek Helio G96 / MT6781 | ✅ This project |
| POCO M4 Pro **5G** | `evergreen` / `evergo` | MediaTek Dimensity 810 | ❌ Different SoC |

"Ubuntu 20.04" here means **native Ubuntu Focal with systemd**, not Ubuntu
Touch / Halium. PID 1 is `/lib/systemd/systemd`; the shell is on a framebuffer
TTY, not Lomiri. There is no official Ubuntu Touch port for `fleur`.

The device serial used during development is `FMIZIRT4YP5TTORG`.

---

## 2. Reference architecture (reused from the Gentoo port)

The design is inherited from <https://github.com/voidxbps/poco-m4-pro-gentoo>,
which boots the phone natively by keeping the stock vendor kernel and replacing
only the boot ramdisk:

1. **Boot image** — MediaTek header-v0, 64 MiB, 2048-byte pages. Only `boot_a`
   / `boot_b` are changed; `vbmeta`, `dtbo`, `vendor_boot` and GPT stay stock.
   Kernel is the stock 4.14.186-perf-g53519c057ebf vendor kernel; DTB is stock
   MT6781.
2. **Stage 1 `/init`** — minimal static ELF: creates `/dev/block/sdc59`
   (259:43), mounts f2fs `/data`, logs markers, execs a shell script.
3. **Stage 2 `gentoo-init.sh`** — mounts `/proc` and `/sys`, attaches
   `/data/gentoo.img` (12 GiB sparse ext4) to loop0 via a raw-syscall helper,
   mounts it on `/newroot`, `mount --move /data /newroot/data`, then
   `switch_root` to `/sbin/init`. Crucially it mounts `/dev` as tmpfs and
   pre-creates static device nodes because systemd 245 treats a failed devtmpfs
   mount as fatal on this vendor kernel.
4. **Userspace** — real systemd rootfs on ext4/loop0. TWRP-derived binaries
   under `/system` provide static `adbd` and `busybox-gentoo`.
5. **ADB** — USB gadget assembled from configfs + functionfs; UDC `musb-hdrc`
   must be bound **after** `adbd` opens `/dev/usb-ffs/adb/ep0`.
6. **Display** — originally `gentty` drew text directly into the DRM scanout
   with raw ioctls. In this Ubuntu port it is replaced at boot by a real X
   desktop (see §6).
7. **Control** — `/var/tmp/reboot-bootloader` triggers reboot-to-fastboot;
   `/var/tmp/poweroff` triggers poweroff; both are consumed by a root command
   loop.

---

## 3. Folder breakdown

```
.
├── README.md                          # this document
├── .gitignore                         # secrets / blobs / toolchains exclusions
├── analysis/
│   ├── UBUNTU-20.04-FLEUR-ANALYSIS.md  # original device & reference analysis
│   ├── WIFI-RESEARCH.md                # full CONSYS/WMT/nl80211 reverse engineering
│   ├── GPU-RESEARCH.md                 # Mali/PanVK/Zink/display investigation
│   ├── device/
│   │   ├── debug-init.sh               # static PID-1 shim → systemd handoff
│   │   ├── fleur-*.sh                  # early USB/ADB bring-up scripts
│   │   ├── poweroff.sh                 # poweroff trigger helper
│   │   ├── unpack_boot.py              # MediaTek header-v0 boot image unpacker
│   │   ├── drmterm-status              # captured DRM/TTY bring-up log
│   │   ├── rootfs/                     # files installed into /data/gentoo.img
│   │   │   ├── etc/fstab               # intentionally empty (initramfs handles mounts)
│   │   │   ├── etc/passwd, login.defs, os-release
│   │   │   ├── etc/systemd/system/     # fleur-usb/adbd/control units
│   │   │   └── usr/local/{sbin,bin}/   # control loop, USB, Wi-Fi, display scripts
│   │   └── wifi/
│   │       ├── *.py                    # DTB/FDT/ext4/sparse/boot-image patch tools
│   │       ├── g7-*.cfg                # WMT configuration variants
│   │       └── minird/gentoo-init.sh   # minimal ramdisk stage-2 variant
│   ├── fixes/
│   │   ├── README.md                  # diagnosis + apply instructions
│   │   ├── apply-fixes.sh             # applies rootfs fixes from OrangeFox
│   │   ├── host/tty-send, tty-read    # ADB → framebuffer TTY helpers
│   │   └── rootfs/                    # fixed systemd units and USB scripts
│   └── wifi-tools/
│       └── src/                        # all hand-written C sources (see §5)
```

Everything under `analysis/device/wifi/v138/`, `analysis/kbuild/`,
`analysis/khdr/`, `analysis/build/`, `analysis/wifi-tools/aarch64-linux-musl-cross/`,
and all `*.img`, `*.bin`, `*.ko`, `*.so`, `*.tgz`, `*.deb` files is **excluded**
from this repository.

---

## 4. Boot and runtime flow (as deployed on the device)

1. **Boot** — `ubuntu-fleur-boot.img` flashed to slot `a`; slot `b` remains
   OrangeFox as rollback.
2. **initramfs → systemd** — stage 1 + `gentoo-init.sh` mount the ext4 rootfs
   from `/data/gentoo.img`, `/proc`, `/sys`, tmpfs `/dev`, devpts, and hand off
   to systemd. `/ubuntu-pid1.txt` and `/ubuntu-bootmark.txt` prove native boot.
3. **USB ADB** — `fleur-usb.service` prepares configfs/functionfs with VID/PID
   `0x18d1:0xd001`, `fleur-adbd.service` starts adbd, and a self-contained
   delayed-retry loop in `fleur-usb.sh` binds `musb-hdrc` once `ep0` exists.
   `adb_keys` must be `shell:shell` 0644 in both `/data/misc/adb/` and `/adb_keys`.
4. **Control loop** — `fleur-control.sh` (root) creates `/dev/dri/card0`,
   `/dev/mali0`, `/dev/tty0`, `/dev/tty1`; watches the reboot/poweroff trigger
   files; and (in the Ubuntu port) launches the desktop stack.
5. **Wi-Fi** — `fleur-wifi.service` runs `wifi-up.sh` then `wifi-connect.sh`
   automatically at boot (see §5.3).
6. **Desktop** — `start-desktop` starts `Xvfb :0`, `xfbmirror`, and Plasma;
   `xfbmirror` is the first opener of `/dev/dri/card0`, becomes DRM master,
   sets the native 1080×2400 mode and blits the X framebuffer to the panel.

---

## 5. Core logic — hand-written components

### 5.1 `analysis/wifi-tools/src/` — C tools

All are static aarch64 binaries cross-compiled with the musl toolchain
(excluded from this repo). Each source is self-contained and documents its
ioctl constants from the MediaTek vendor driver.

| Source | Purpose |
|---|---|
| `mtinit.c` | `/dev/wmtdetect` chip-detect + module-init. Accepts MT6781 `0x6781`, forces the ID when the driver reports 0, and deliberately skips the hanging `MODULE_CLEANUP` ioctl. `-safe` skips init if WMT devices already exist. |
| `mtdaemon.c` | WMT firmware daemon. Opens `/dev/stpwmt`, validates chip ID (the query returns the ID in the **ioctl return value**), tells the kernel the chip ID (ioctl 23), points it at `WMT_SOC.cfg` (ioctl 21), sets BTIF STP mode (`0x23`), powers the chip (`LPBK_POWER_CTRL` arg **2**), and answers `srh_patch` / `srh_rom_patch` firmware requests from `/lib/firmware`. Uses `soc2_2_ram_*_2_1_hdr.bin`; zeroes `addRess[0]` in ROM patch info. Runs `powerOn` in a thread because the ioctl blocks. |
| `mtkioctl.c` | Sends an arbitrary ioctl to a device node by hex command/argument (used for `WMT_IOCTL_SET_STP_MODE` = `0x4004A005`, arg `0x23` = BTIF). |
| `nlscan.c` | Raw netlink nl80211 scan trigger + result dumper (no libnl): resolves the `nl80211` generic-netlink family ID, sends `TRIGGER_SCAN` and `GET_SCAN`. |
| `ifup.c` | Minimal `SIOCSIFFLAGS` interface up/down tool (the rootfs has no iproute2). |
| `minidhcp.c` | Hand-written DHCP DISCOVER/REQUEST client (kept for reference; busybox `udhcpc` is what actually works). |
| `forceinsmod.c` | `finit_module()` with `MODULE_INIT_IGNORE_*` flags — tested; this kernel ignores them. |
| `poweroffnow.c` | `sync()` + `reboot(RB_POWER_OFF)`. |
| `runroot.c` | setuid-root command launcher for the root command loop. |
| `ttytype.c` | Injects keystrokes into a TTY via `TIOCSTI` (host-side convenience). |
| `rdmem.c` | Reads 32-bit words from physical memory via `/dev/mem`. |
| `bionic32load.c`, `bionic_loadtest.c`, `bstart*.S` | PT_INTERP-patched test binaries that load the 32-bit Bionic vendor Mali blob with a custom `_start` and raw syscalls (documented dead end). |
| `gpudraw.c`, `maliopen.c`, `maliver.c`, `ioctltrace.c` | EGL/GLES surfaceless render+readback probe, `/dev/mali0` version ioctl probes and an LD_PRELOAD ioctl tracer. |
| `drmprobe.c`, `fbdraw.c`, `fbs.c`, `fbtest.c`, `display.c`, `restorefb.c` | DRM connector/CRTC/framebuffer inspection, direct FB painting, legacy vs modifier FB creation tests and native-mode restore. |
| `gbmtest.c`, `gbmshim.c`, `drmshim.c` | GBM handle/modifier diagnostics and LD_PRELOAD shims used to prove Zink's broken GBM path. |
| `xfbmirror.c` | **Final display path**: opens `/dev/dri/card0` first (becomes DRM master), creates a dumb framebuffer, `drmModeAddFB` + `drmModeSetCrtc` with native timing (clock 322629, htotal 1120, vtotal 2420), then reads the Xvfb root/composite-overlay window with `XGetImage` at ~10 fps and blits it into the scanout FB. |

### 5.2 `analysis/device/wifi/*.py` — reverse-engineering tools

- `unpack_boot.py` — MediaTek header-v0 boot image unpacker (kernel/ramdisk/dt).
- `ext4read.py` — minimal extent-based ext4 reader for extracting files from
  `vendor_a.img` (avoid recursive scans of huge images — they crash tooling).
- `sparse2raw.py` / `sparse_super.py` — stream Android sparse images to raw or
  extract a named logical partition from `super.img`.
- `lpunpack.py` — Android logical partition unpacker.
- `fdt_nodes.py` / `fdt_getprop.py` — flat device-tree inspection.
- `patch_dtb*.py` / `patch_sdio_simple.py` / `dtb_add_supplies.py` — safe
  **in-place** DTB patches that keep the 64 MiB boot image size and FDT header
  consistent (size-changing rebuilds bootlooped).
- `repack_boot.py` / `repack_exact.py` / `repack_prebuilt.py` — boot image
  repacking with preserved tail/DTB offsets.
- `patch_crc.py` / `rename_versions.py` / `zero_crc.py` — module `__versions`
  experiments. Renaming entries (not zeroing CRCs) makes the kernel skip CRC
  checks and load modules built for a different vermagic.
- `parse_ioctl.py` / `ioctls.py` / `find_ref.py` — aarch64 disassembly decoding
  of MediaTek WMT ioctl immediates.

### 5.3 Wi-Fi recipe (working)

1. Load exact-build modules in order: `connfem`, `wmt_drv`, `wmt_chrdev_wifi`,
   `wlan_drv_gen4m` from MIUI V13.0.8.0 (`g53519c057ebf` kernel).
2. Run stock `wmt_loader` through the stock Android linker
   (`linker64 /var/tmp/stock/bin/wmt_loader`) for chip detect + platform probe.
3. Start **one** `mtdaemon4` (fixed daemon, `soc2_2_ram_*_2_1_hdr.bin`).
4. Send `echo 1 > /dev/wmtWifi` **once** — repeated writes assert and tear down
   `wlan0`.
5. Ensure `/lib/firmware/wifi.cfg`, `wifi_sigma.cfg`, `txpowerctrl.cfg` exist
   and are non-empty (a comment line suffices).
6. `wifi-connect.sh <ssid> <psk>` runs `wpa_supplicant -D nl80211` and busybox
   `udhcpc`, then writes DNS. Credentials are **never** stored in this repo.

### 5.4 GPU stack (working for apps; compositor is software)

- The vendor blob is Arm DDK `r32p1-01eac0`, **32-bit Bionic** — unusable from
  glibc. The kernel kbase is `r32p1-00bet5` (UK 11.31).
- Working solution: `zenithblue-oss/panvk-kbase-android` release
  `panvk-kbase-v26.3.1` glibc build of PanVK (Vulkan) with an explicit
  `g57-v9-jm` profile, plus Mesa 21.2 Zink for OpenGL ES over Vulkan.
- `/usr/local/bin/gpu-run <program>` sets `VK_ICD_FILENAMES`,
  `GALLIUM_DRIVER=zink`, `MESA_LOADER_DRIVER_OVERRIDE=zink`,
  `LIBGL_ALWAYS_SOFTWARE=0`, and runs the program through a glibc-2.41 loader
  prefix at `/opt/glibcbase` (needed because the prebuilt driver requires
  glibc ≥ 2.32 while the system has 2.31).
- Verified: `glxinfo -B` → `OpenGL renderer string: zink (Mali-G57 MC2)`;
  `gpudraw` clear+readback produced real GPU-rendered pixels.
- **The compositor itself stays on llvmpipe.** Zink's GBM DRI backend segfaults
  / corrupts the heap on this Mesa+kernel combination (`gbm_bo_create` returns
  handle 0 under Zink), so Xorg/glamor cannot use it for scanout. A hardware
  compositor would need a newer kernel with panfrost/panthor or a fixed Zink
  GBM path. Full evidence is in `analysis/GPU-RESEARCH.md`.

### 5.5 Display path

The kernel has no `CONFIG_VT`. `gentty` originally held DRM master from boot;
since `drmSetMaster()` fails here, it cannot be replaced at runtime — it is
**commented out in the boot control script**. `start-desktop` runs instead:

```
Xvfb :0 -screen 0 1080x2400x24 &     # virtual X server
xfbmirror :0 &                       # first DRM opener → master → native modeset → blit
startplasma-x11 &                    # Plasma on :0
```

`xfbmirror` is the critical piece: it makes the physical panel show the desktop.

---

## 6. Applying / reproducing

All scripts are designed to be staged on the device and run from a root shell
(or through the root command loop where noted). Boot-image flashing is a
separate, deliberate step with slot `b` retained as rollback.

```
# Deploy fixed rootfs files from OrangeFox
adb push analysis/fixes /data/ubuntu-fixes
adb shell 'sh /data/ubuntu-fixes/apply-fixes.sh'

# Flash native boot image to ONE slot only
adb shell 'echo 1 > /var/tmp/reboot-bootloader'
fastboot flash boot_a /data/ubuntu-fleur-boot.img
fastboot set_active a
fastboot reboot

# Verify
adb devices                       # FMIZIRT4YP5TTORG    device
adb shell 'cat /proc/1/cmdline'   # /lib/systemd/systemd
adb shell 'cat /var/tmp/rootout'  # root command loop output
```

Wi-Fi and the desktop now start automatically at boot via systemd services and
`fleur-control.sh`.

---

## 7. Secrets and licensing

- No Wi-Fi passphrase, root password, ADB keys or password hashes are included.
  The originals were redacted before this repository was created.
- Vendor firmware images, kernel source and proprietary blobs are **not**
  redistributed here; they must be obtained from the device owner's own copies
  of the official firmware.
- Hand-written code is provided as-is for research and education.

---

## 8. Research documents

- `analysis/UBUNTU-20.04-FLEUR-ANALYSIS.md` — device identification, reference
  architecture, proven functionality, open problems and fixes.
- `analysis/WIFI-RESEARCH.md` — the complete CONSYS/BTIF/WMT bring-up story,
  module CRC experiments, nl80211 scan and full internet connectivity.
- `analysis/GPU-RESEARCH.md` — GPU identification, Bionic blob experiments,
  PanVK/Zink success, display solution and the definitive hardware-compositor
  blocker analysis.
