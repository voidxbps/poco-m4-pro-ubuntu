# GPU bring-up research — fleur native Ubuntu (2026-11-29)

## Hardware / kernel state
- GPU node: `/proc/device-tree/mali@13000000`, compatible
  `mediatek,mali arm,mali-valhall`, reg base `0x13000000`, size `0x400000`,
  6 interrupts. No clocks property.
- Kernel: `CONFIG_MTK_GPU_SUPPORT=y`,
  `CONFIG_MTK_GPU_VERSION="mali valhall r32p0"` — proprietary Arm Mali DDK
  built into the kernel (no panfrost, no `mali.ko`).
- `/sys/class/misc/mali0` exists, `dev = 10:117`. `/dev/mali0` was missing;
  created with `mknod /dev/mali0 c 10 117`, mode 666.
- Display DRM already works: `/dev/dri/card0` from `14000000.dispsys_config`
  (connectors DSI-1, Writeback-1/2). So KMS/scanout is up; only the render
  node (`renderD128`) is absent — that requires a GPU render driver.

## Userspace situation
- Vendor blob `vendor_a.img:lib/egl/libGLES_mali.so` (27 MB) is Arm DDK
  `r32p1-01eac0` but Bionic-linked with heavy Android deps (libnativewindow,
  libion_mtk, libged, HIDL mappers, etc.) — cannot be used directly by glibc
  Mesa/libglvnd.
- Mainline-friendly `libmali` packages (tsukumijima/libmali-rockchip) only
  ship Valhall G610 g6p0/g13p0/g24p0 — different GPU and DDK; kernel DDK
  version must match userspace, so those will not work with r32p0/r32p1.
- This GPU is Valhall (likely Mali-G57 MC2 in MT6781/Helio G96). panfrost
  supports Valhall but landed in Linux 5.x; our kernel is 4.14 — no panfrost
  in source and no kallsyms symbols. Backport is substantial.

## Baseline achieved
- apt works on device (Wi-Fi connected).
- Installed `mesa-utils libgl1-mesa-dri libegl1 libgles2 libegl1-mesa-dev
  libgles2-mesa-dev libgbm-dev gcc`.
- Built `/var/tmp/egltest` using surfaceless EGL:
  ```
  EGL 1.5
  VENDOR=Mesa/X.org
  RENDERER=llvmpipe (LLVM 12.0.0, 128 bits)
  VERSION=OpenGL ES 3.2 Mesa 21.2.6
  ```
  So the EGL/GLES stack works; currently software rendering only.

## Empirical results (2026-11-29)

- Created `/dev/mali0` (10:117). A probe tool opens it successfully — the
  kernel driver is alive.
- Baseline EGL surfaceless works: `VENDOR=Mesa/X.org`,
  `RENDERER=llvmpipe (LLVM 12.0.0, 128 bits)`.
- Vendor blob `libGLES_mali.so` is DDK `r32p1-01eac0` (from embedded source
  paths) and Bionic-linked with ~20 Android-specific dependencies
  (libnativewindow, libion_mtk, libged, HIDL mappers, etc.) — not directly
  loadable by glibc.
- Tried `libmali-valhall-g610-g6p0-gbm` (glibc-compatible, `g6p0-01eac0`)
  from tsukumijima/libmali-rockchip with symlinks libmali.so{,.1},
  libmali-hook.so.1. Result:
  ```
  Failed creating base context during opening of kernel driver.
  Kernel module may not have been loaded
  Segmentation fault
  ```
  Confirms the DDK version must match the kernel (r32p1 vs g6p0).

## Bionic loader experiment (2026-11-29)
- Built a PT_INTERP-patched musl test binary (`/var/tmp/bionic_loadtest2`)
  so it runs under the Android linker (`/var/tmp/l64` → linker64), with
  custom `_start` (bionic has no `__libc_start_main`) and raw syscalls for
  output. All 25 NEEDED libs staged in `/var/tmp/mali-libs`.
- `dlopen("libGLES_mali.so")` under Bionic works far enough to report:
  ```
  dlopen failed: "/var/tmp/mali-libs/libGLES_mali.so" is 32-bit instead of 64-bit
  ```
- Checked the blob: `ELF32 ARM EABI5` — the vendor GPU userspace is **32-bit**
  (vendor `lib/egl/libGLES_mali.so`; `lib64` has no Mali blob). System has
  `app_process32` and 32-bit `linker` but our cross toolchain is aarch64 only.
- A 64-bit glibc Ubuntu process therefore cannot load this 32-bit Bionic blob.
  Using it would require a 32-bit bionic helper process + IPC, or 32-bit apps.

## 32-bit Bionic loader progress (2026-11-29)
- Downloaded a 32-bit ARM cross toolchain via apt .debs (no sudo) into
  `/tmp/opencode/arm32tools/root`.
- Built `/var/tmp/bionic32load`: a 32-bit ARM PIE with custom `_start`, linked
  `-nostdlib` against Bionic's `libdl.so`, PT_INTERP patched from
  `/lib/ld-linux-armhf.so.3` to `/var/tmp/l32` (symlink to 32-bit `linker`
  extracted from `com.android.runtime.apex` → `apex_payload.img` ext2 image).
- Extracted 32-bit Bionic `libc.so`, `libdl.so`, `libm.so`, 32-bit `linker`
  from the APEX into `/var/tmp/mali-libs32/`.
- `dlopen("/var/tmp/mali-libs32/libGLES_mali.so")` now resolves dependencies
  through the 32-bit Bionic loader — we got past the "32-bit vs 64-bit"
  error. Remaining missing libs are 32-bit Android system libs
  (`libnativewindow.so`, `libutils.so`, `liblog.so`, `libc++.so`, `libz.so`,
  `libhardware.so`, `libhidlbase.so`, `libgralloctypes.so`, `libion.so`,
  `libsync.so`, etc.). `system/lib` in system.img is empty; only vendor
  `lib/` has 32-bit libs (9 of the 25 needed are present).
- Tried 288 no-op C function stubs (`stub32.so`) symlinked as the missing
  libs; `dlopen` advanced through several missing libs before the device
  ran out of battery. Stubs are risky (wrong return values can crash).
- Downloading Android NDK r25c (531 MB) in the background to get a proper
  32-bit Android sysroot.

## Confirmed hardware identity
`gpuinfo` reports `Mali-G57 2 cores r0p1 0x9093`; kernel kbase version ioctl
returns API 11.31; blob is DDK r32p1-01eac0 (exact match to this GPU).

## BREAKTHROUGH — PanVK kbase + Zink (2026-11-29)
The 32-bit Bionic path was abandoned: even with a working 32-bit loader and
stub/shim libraries, a full Android graphics userspace (gralloc, HIDL mappers,
native window) is unavailable in the firmware. Instead we found open-source
Mesa projects that run Panfrost/PanVK **directly on the vendor kbase device**
without replacing the kernel.

### Working stack
- Project: `zenithblue-oss/panvk-kbase-android`, release
  `panvk-kbase-v26.3.1`, asset `libvulkan_panfrost-glibc-aarch64.so`
  (33,917,432 bytes). Includes an explicit `g57-v9-jm` profile; the universal
  build handles MediaTek JM atom layout and **kbase UAPI 11.31 — exact match
  to our kernel** (`/sys/module/mali_kbase/version` = `r32p1-00bet5 (UK 11.31)`).
- Staged on device:
  - `/usr/local/lib64/libvulkan_panfrost.so`
  - `/usr/local/share/vulkan/icd.d/panfrost_icd.x86_64.json`
  (ICD JSON library_path = `/usr/local/lib64/libvulkan_panfrost.so`).
- The prebuilt needs newer glibc/Wayland than Ubuntu 20.04, so a versioned
  prefix was installed at `/opt/glibc241`:
  - glibc 2.41 (`libc6_2.41-12+deb13u5_arm64.deb`) → loader
    `/opt/glibc241/usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1`
  - libwayland-client 1.26.0 and libffi8 (both Debian trixie arm64 .debs)
  - Run via `/usr/local/bin/gpu-run <program>` which sets
    `VK_ICD_FILENAMES`, `GALLIUM_DRIVER=zink`, `MESA_LOADER_DRIVER_OVERRIDE=zink`,
    `LIBGL_ALWAYS_SOFTWARE=0`, `XDG_RUNTIME_DIR`, and invokes the 2.41 loader
    with `--library-path /opt/glibc241/usr/lib/aarch64-linux-gnu:/usr/lib/...:/usr/local/lib64`.
  - System packages installed on device: `spirv-tools`, `vulkan-tools`.

### Verified results
- `gpu-run /usr/bin/vulkaninfo`:
  - `Devices: count = 1`, `GPU id 0 (Mali-G57 MC2)`
  - Driver log: `kbase: JM driver, uAPI version 11.31`,
    `kbase: MediaTek JM atom layout (frame_nr), stride 64, probe event 0x1`,
    `panvk: gpu_id 0x90930010 variant 0 arch v9 model Mali-G57`
- `gpu-run /var/tmp/gpudraw` (EGL surfaceless pbuffer, GLES3 clear+readback):
  - `VENDOR=Collabora Ltd`
  - `RENDERER=zink (Mali-G57 MC2)`
  - `VERSION=OpenGL ES 3.1 Mesa 21.2.6`
  - `pixel=49,101,206,255` for a `glClearColor(0.2,0.4,0.8,1.0)` — matches
    expected ~51,102,204,255; `glError=0`. **Real hardware rendering.**
- Non-fatal warning: Zink 21.2 misses `alphaToOne` and some line-raster
  features on PanVK; basic rendering is unaffected.

### Notes / caveats
- `/dev/mali0` must exist: created via rootcmd
  `mknod /dev/mali0 c 10 117; chmod 666 /dev/mali0` (not auto-created after boot).
- The custom loader prefix is needed only because the prebuilt glibc driver
  targets glibc >= 2.32 and Wayland >= 1.20; system glibc is 2.31.
- Alternative (untried): build the driver from source against focal's glibc.
- VRAM: PanVK allocates 2 x 512 MiB tiler heaps via kbase ALLOC — works.

## KDE Plasma on GPU (2026-11-29)
- Installed `kde-plasma-desktop` (439 packages) + `x11-apps`, `vulkan-tools`.
- Xorg 1.20 needs `/dev/tty0`/`tty1` but this kernel has no `CONFIG_VT`.
  Created `mknod /dev/tty0 c 1 3`, `/dev/tty1 c 1 3` (point at /dev/null),
  launched with `vt1 -novtswitch -sharevts -masterfd 9` where fd 9 is a
  pre-opened `/dev/dri/card0`. This bypasses VT detection and DRM master
  acquisition; Xorg then initialises glamor on Zink successfully.
- Launch Xorg via `gpu-run /usr/lib/xorg/Xorg ...` (NOT `/usr/bin/Xorg`,
  which is a shell script; the dynamic loader needs the real ELF).
- Disabled phantom DRM outputs with
  `xrandr --output Unknown18-1 --off --output Unknown18-2 --off` so screen is
  exactly 1080x2400 DSI-1. `xrandr` mode changes fail (`Configure crtc 0
  failed`) — the MediaTek DSI driver rejects SETCRTC; panel stays in the
  mode set at boot.
- `glxinfo -B` under `gpu-run` on `:0`:
  - `OpenGL renderer string: zink (Mali-G57 MC2)`
  - core profile 4.2, GLES profile 3.1, Mesa 21.2.6
- Plasma starts via `/usr/local/bin/start-gpu-plasma` with `HOME=/root`,
  `XDG_RUNTIME_DIR=/run/user/0` (0700), `xhost +`. `plasmashell`, `kwin_x11`
  run and render the desktop; XWD screenshot confirms GPU-rendered wallpaper
  and Plasma UI. A `ksplashqml` crash dialog appears (splash aborts with
  SIGABRT) but the desktop itself works.
- Remaining cosmetic issue: black band + scanline noise in the middle/top of
  the panel — likely a DSI scanout/stride mismatch (kernel fb0 virtual size
  1088x7200, triple-buffered; Xorg uses its own framebuffer). Not blocking.

### Persistent launchers
- `/usr/local/bin/gpu-run <program>` — GPU environment + glibc 2.41 loader.
- `/usr/local/bin/start-gpu-plasma` — full Xorg + Plasma bring-up (creates
  device nodes, starts DRM-master Xorg, disables phantom outputs, launches
  Plasma through gpu-run).
- `/usr/local/sbin/fleur-control.sh` now creates `/dev/mali0`, `/dev/tty0`,
  `/dev/tty1` at boot.

## Physical panel remains black (root-caused 2026-11-29)
Despite GPU rendering working, the **phone's physical screen stays black** in
native Ubuntu. This is a display-pipeline problem, not a GPU/GL problem:

- Kernel is Android 4.14 with `CONFIG_VT` disabled — no framebuffer console.
- DRM device starts `runtime_status=suspended`; forcing
  `echo on > /sys/class/drm/card0/device/power/control` makes it `active`, but
  the panel still shows nothing.
- `drmSetMaster()` returns EINVAL (no VT), so no userspace process can become
  DRM master normally. Xorg needs `-masterfd 9` with a pre-opened fd.
- CRTC reports `DSI-1` connected with 1080x2400 native timing initially
  (htotal 1120 / vtotal 2420), bound to fb 106 (kernel boot FB). Writing a
  gradient directly into fb 106 via `MAP_DUMB`+mmap did **not** appear on the
  panel — so the DSI pipeline is not scanning out these FBs.
- Xorg modesetting cannot create a framebuffer: GBM returns
  `DRM_FORMAT_MOD_INVALID`, and Xorg calls
  `drmModeAddFB2WithModifiers` with **handle=0**, pitch 4352 → EINVAL
  (`failed to add fb -22`, `failed to set mode: Invalid argument`).
  Tried shimming to legacy `drmModeAddFB2` (correct arg forwarding) and
  forcing a 1080x2400 virtual screen — still handle=0.
- fbdev Xorg driver starts but renders vertical-stripe garbage (wrong stride).
- Xorg switching to its bogus EDID modeline (htotal 1474 / vtotal 3648) makes
  things worse; the panel's connector modes both have this bogus timing.

Conclusion: driving the physical panel requires Android's display HAL/HWC
or a proper DSI/DRM setup that native Ubuntu currently lacks. ADB/virtual
X display remain the only ways to see the desktop. GPU acceleration itself
is verified via offscreen EGL readback and `glxinfo` on Xvfb/Xorg virtual
screens.

## SOLVED — visible GPU-accelerated desktop on the panel (2026-11-29)
The physical panel *does* work; the earlier black screen was caused by my own
experiments stealing DRM master. `gentty` holds DRM master from boot and
`drmSetMaster()` fails on this kernel, so the fix was to **replace it at boot**,
not kill it at runtime:

- `fleur-control.sh`: gentty line commented out; it now launches
  `/usr/local/sbin/start-desktop` in the background 15 s after boot.
- `start-desktop`:
  1. creates `/dev/dri/card0`, `/dev/mali0`, `/dev/tty0/1` nodes,
  2. starts `Xvfb :0 -screen 0 1080x2400x24` and **waits for `/tmp/.X11-unix/X0`**,
  3. starts `/usr/local/sbin/xfbmirror :0` — the *first* opener of
     `/dev/dri/card0`, so it becomes DRM master, calls `drmModeAddFB` (legacy)
     + `drmModeSetCrtc` with the native 1080x2400 timing
     (htotal 1120 / vtotal 2420, clock 322629), then blits the Xvfb root
     window into the scanout FB at ~10 fps,
  4. starts Plasma on `:0`.
- Plasma is run with **software compositing** (`LIBGL_ALWAYS_SOFTWARE=1`) for a
  complete, stable desktop. GPU-accelerated Plasma (Zink) showed a black
  vertical band (tiler artifact), so compositor stays on llvmpipe.
- GPU acceleration remains available to individual apps via
  `gpu-run` (PanVK kbase + Zink): verified `glxinfo` reports
  `zink (Mali-G57 MC2)` and a glxgears window rendered on the visible desktop.
- Wi-Fi auto-starts via `fleur-wifi.service` (no manual module loading).

Verified: after boot, panel shows the Plasma desktop; device stayed up >9 min
with no reboot. The "bootloops" during development were my own repeated
`/sbin/reboot` commands, not kernel crashes.

### Hardware compositor — attempted, blocked
The compositor is currently llvmpipe. Hardware compositing was attempted via:
- **Xorg modesetting + glamor on Zink**: Xorg calls `gbm_bo_create` with
  ARGB8888 but the GBM BO comes back with **handle=0, fd=-1** (verified with a
  preload shim; the same call from a standalone C program returns handle=1).
  Xorg then fails `drmModeAddFB2WithModifiers` with -22 and cannot set the
  mode. Shimmed `gbm_bo_create_with_modifiers`→`gbm_bo_create`,
  `gbm_bo_get_handle_for_plane`→`gbm_bo_get_handle`, XRGB8888 instead of
  ARGB8888 — all still handle=0. This looks like Mesa 21.2's Zink GBM backend
  not allocating DRM dumb buffers.
- **Xvfb + Zink GLX**: KWin GPU-composited, but XGetImage of both root and
  the XComposite overlay shows a ~256 px vertical black band that moves
  between captures — unrendered tiles. Tried PanVK v26.3.1 and rc3-lowmem,
  tiler heap env tweaks, EGL backend (`KWIN_OPENGL_INTERFACE=EGL` — fails
  to create a DRI screen), 32-bit Xvfb depth (server won't start).
- **KWin Wayland**: refuses to run as root; as uid 1000 its Qt Wayland
  platform plugin fails to load under the glibc-2.41 loader prefix.

### Definitive root cause (2026-11-29)
A standalone C probe (`gbmfmt2.c`) that calls `gbm_create_device()` +
`gbm_bo_create()` works normally with system Mesa (returns handle=1,
stride=4352). But the **same probe segfaults / corrupts the heap as soon as
Zink is selected** — both with `MESA_LOADER_DRIVER_OVERRIDE=zink` and with
`GALLIUM_DRIVER=zink`:

```
$ /tmp/gbmfmt2                    -> master rc=0, handle=1, stride=4352
$ MESA_LOADER_DRIVER_OVERRIDE=zink /tmp/gbmfmt2 -> Segmentation fault
$ GALLIUM_DRIVER=zink /tmp/gbmfmt2 -> malloc(): unsorted double linked list corrupted
```

Zink's GBM DRI backend is broken on this Mesa/kernel combination — it
cannot allocate a GEM handle. This is exactly why Xorg modesetting gets a
GBM BO with `handle=0, fd=-1` and `drmModeAddFB2WithModifiers` fails with
EINVAL. Since Xorg's glamor requires GBM for scanout buffers, **a Zink-based
hardware compositor cannot work on this stack**. Mesa 26 was also staged in
the glibc-2.41 prefix (with matching Xorg 1.21, libepoxy, nettle) but its
glamor module segfaulted against this kernel's DRM.

The only working GL driver with GBM support here is swrast (llvmpipe), hence
the compositor stays on software. GPU acceleration is still fully available
to individual apps via `gpu-run` (Zink over PanVK, verified `zink
(Mali-G57 MC2)` in `glxinfo`, real pixels rendered). A hardware compositor
would require either a Mesa panfrost/panthor driver (needs newer kernel) or
a working Zink GBM path (needs a different Mesa/kernel combination).

## GPU compositor on Xvfb — SOLVED (2026-12-01)

The earlier "GPU compositor" attempt failed only because of a PanVK tiler
artifact, not because GLX/Zink compositing was impossible. The fix is one
PanVK kbase option:

```
PANVK_KBASE_COHERENT_POOLS=1
```

PanVK 26 logs this knob at startup (`coherent pools off ... =1 enables`).
With it set, KWin composited through Mesa 21 Zink on Xvfb renders cleanly:
no black/unrendered tile band in repeated XComposite-overlay captures
(0.0% dark pixels across 12 vertical bands, four captures over ~15 s),
while `glxinfo` still reports `zink (Mali-G57 MC2)`.

Persistent wiring:
- `/usr/local/bin/kwin-gpu` — exports `LIBGL_ALWAYS_SOFTWARE=0` and
  `PANVK_KBASE_COHERENT_POOLS=1`, then runs `/usr/bin/kwin_x11` via `gpu-run`.
- `/usr/local/bin/kwin_x11` — PATH shim (`/usr/local/bin` precedes `/usr/bin`)
  so Plasma starts GPU-composited KWin automatically at boot.
- Desktop startup still keeps `LIBGL_ALWAYS_SOFTWARE=1` globally; the shim
  overrides it for KWin only.

### Mesa 26 GLX alternative — ruled out
A Mesa 26 Zink-only build (no LLVM/GBM) was completed from `/data/mesa26`
into `/opt/mesa26zink` (`libGL.so.1.2.0`, `libEGL.so.1.0.0`,
`libgallium-26.3.0-devel.so`). It does **not** help on Xvfb: Mesa 26 dropped
the legacy GLX/DRI2 fallback, so `glxinfo` fails with `DRI3 not available`
and "couldn't find RGB GLX visual or fbconfig". Xvfb has no DRI3. Mesa 21.2
still has the fallback, which is why it works. Mesa 26's EGL surfaceless
path also hits a driconf assertion (`driQueryOptionb`) with this toolchain.
Conclusion: stay on Mesa 21.2 + PanVK 26 for both apps and compositor.

## Vulkan-direct compositor (2026-12-01, in progress)
Firecrawl was stopped and removed from `start-desktop` autostart to free
resources for this work.

Proven:
- `analysis/vulkan-compositor/vkoffscreen.c` creates a Vulkan instance/device
  on PanVK kbase, renders a full-screen triangle to an offscreen image and
  copies it to a host buffer. Verified with a PPM dump (`VK_OK`).
- `vkpresent.c` extends this to a 1080x2400 target and presents each frame to
  an Xvfb root window via `XPutImage`. Verified visually (`VK_OK presented`).
  No GLX, GBM, glamor, or Mesa GL is used — only libvulkan + PanVK ICD.
- `vkomp.c` adds XComposite redirection, captures window contents with
  `XGetImage`, uploads them to Vulkan textures, composites them over a
  shader-generated background, and presents to the root window. It builds and
  runs (`VKOMP_OK`).

Debugging found two real bugs, both fixed:
1. The stage buffer -> Vulkan texture copy (`vkCmdCopyBufferToImage` plus
   layout barriers) was never recorded, so window textures sampled black.
2. PanVK's readback rows are bottom-up relative to X/DRM scanout, so every
   presented row is flipped (`src = (H-1-y)*W + x`).

With those fixed, `vkdrm.c` presents the Vulkan-composited desktop directly
into a DRM dumb framebuffer on the physical panel (no XPutImage, no
XComposite overlay involved). Verified by dumping the dumb FB: it shows the
Plasma wallpaper, clock, three Konsole windows, glxgears and the taskbar,
all composited by PanVK. `DRM ready master=1 pitch=4320`, ~12 fps.

Persistence:
- `/usr/local/sbin/vkomp-drm` — installed self-contained binary (SPIR-V is
  embedded at build time; no runtime data files).
- `/usr/local/sbin/vkomp-drm.sh` — launcher with fallback to `xfbmirror` if
  Vulkan compositing fails.
- `start-desktop` no longer starts `xfbmirror`; it starts the Vulkan path
  after Plasma.

Remaining cosmetic issue: window positions in the Vulkan composite are a few
pixels off (X window coords are parent-relative, not root-relative), so some
window titles are clipped at the left edge. Functional desktop is visible.

### Why it is not 60 Hz / not true zero-copy (2026-12-01)
The current `vkomp-drm` pipeline has two CPU round-trips:
`XGetImage` -> host memcpy -> Vulkan texture, and Vulkan image -> host
readback -> memcpy into the DRM dumb FB. It renders on the GPU but presents
through the CPU, hence ~12 fps.

Alternatives investigated with concrete probes in `analysis/vulkan-compositor`:

1. **VK_KHR_display swapchain** (`vkdisplay-probe.c`): PanVK advertises the
   extension, but `vkGetPhysicalDeviceDisplayPropertiesKHR` returns **0
   displays and 0 planes**. Dead end on this driver/kernel.
2. **Import DRM dumb buffer as Vulkan image** (`vkzero.c`): dma-buf import is
   advertised (`VK_EXT_external_memory_dma_buf`, linear tiling supported),
   and `vkAllocateMemory` succeeds after `vkGetMemoryFdPropertiesKHR`, but
   the driver **segfaults** during allocation/binding of the imported
   linear image. Not usable.
3. **Export Vulkan image to DRM** (`vkexport.c`): `vkGetMemoryFdKHR` with
   `VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT` fails with
   `VK_ERROR_OUT_OF_HOST_MEMORY (-2)` for every memory type. Not usable.

3b. **EGL_MESA_drm_image / EGL dma-buf export** (`eglzero.c`): EGL surfaceless
   + Zink works (`RENDERER=zink (Mali-G57 MC2)`), and all export function
   pointers exist, but both `eglExportDRMImageMESA` and
   `eglExportDMABUFImageQueryMESA` segfault inside Mesa 21. Same class of
   failure as the Zink GBM backend.

**Measured ceiling of the current CPU-mediated path:** with the artificial
80 ms sleep removed, `vkdrm` managed only ~200 frames in 60 s (**~3.3 fps**).
The bottleneck is `XGetImage` + `vkQueueWaitIdle` + the host memcpy into the
dumb FB. This path cannot reach 60 Hz by tuning.

So PanVK 26 on kbase 11.31 has no working GPU->scanout zero-copy path here.
The practical remaining options are:
- Reduce CPU cost in the current path: drop `vkQueueWaitIdle`, use a
  triple-buffered readback buffer + fence, raise the loop to vsync cadence,
  and capture only damaged window regions instead of full `XGetImage`.
- Use a Mesa panfrost/panthor driver with a newer kernel. Mainline Linux has
  no `mt6781` device tree (only mt6779/mt6795 etc.), so this requires
  writing/porting a full DTS for fleur — a large project. Wi-Fi was backed
  up first (`analysis/WIFI-BACKUP.md`) so this can be attempted without
  losing the working setup.
- Accept GPU-rendered apps (`gpu-run`) on a software-composited desktop,
  which is the stable configuration from before this experiment.

### 2026-12-02: all zero-copy paths exhausted
Additional code-backed results:
- `mali_kbase` requires a kbase handshake (`KBASE_IOCTL_VERSION_CHECK` 11.31 +
  `SET_FLAGS`) before `MEM_IMPORT`; without it the ioctl returns `EPERM`.
- After handshake, `BASE_MEM_IMPORT_TYPE_UMM` (dma-buf fd) fails with `ENOMEM`
  for every ION heap bit and for DRM dumb buffers. The source path calls
  `ion_import_dma_buf_fd(kbdev->client, fd)`; the GPU's `kbdev->client` is
  likely NULL because ION was not ready at mali probe in native Ubuntu.
  Rebinding the `mali` platform driver did not fix it.
- `BASE_MEM_IMPORT_TYPE_USER_BUFFER` (get_user_pages on ordinary pages) also
  fails with `ENOMEM` for every valid flag combination.
- Vulkan external memory: both `DMA_BUF` and `OPAQUE_FD` handle types fail
  (`VK_ERROR_INVALID_EXTERNAL_HANDLE` / segfault) even though the reported
  compatible-handle mask includes both.

Conclusion: on this vendor kernel + PanVK 26 stack there is **no working
GPU→DRM zero-copy path**. The only functional GPU compositor remains the CPU-
mediated `vkomp-drm` (GPU renders, CPU blits to the dumb FB), which is not
60 Hz. A true 60 Hz hardware-composited desktop requires a different kernel
with upstream Panfrost/GBM, which needs a full mt6781 DTS port that this
bootloader has so far refused to execute.
