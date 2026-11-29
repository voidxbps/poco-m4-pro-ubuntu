# Wi-Fi reverse engineering — POCO M4 Pro 4G (`fleur`) native Ubuntu

Status: **research in progress**. Device is currently on the working boot image,
Ubuntu boots, ADB works. No Wi-Fi yet.

## 1. Hardware / kernel facts (confirmed on device)

- SoC: MT6781 (Helio G96). DTB nodes exist: `mediatek,mt6781-consys`,
  `consys@18002000`, `wifi@18000000`, `wifi-reserve-memory`, `ldo_vcn33_wifi`.
- Running kernel: `Linux version 4.14.186-perf-g53519c057ebf` (clang 11.0.1,
  built 2023-03-02). `CONFIG_MODVERSIONS=y`, `CONFIG_DEVTMPFS` **not set**.
- `CONFIG_MTK_COMBO=y`, `CONFIG_MTK_COMBO_CHIP_CONSYS_6781=y`,
  `CONFIG_MTK_COMBO_WIFI=y`, `CONFIG_CFG80211=y`.
- But `/proc/devices` has **no** `wmtdetect`/`stpwmt`/`wmtWifi` entries and
  `/dev/wmt*` does not exist: the actual WMT/gen4m driver is **not built into**
  our kernel image. It is a vendor **module** pair/triple:
  `wmt_drv.ko`, `wmt_chrdev_wifi.ko`, `wlan_drv_gen4m.ko`.
- Clean boot has no `wlan0`, no sdio/mmc devices (CONSYS is an on-die BTIF block).

## 2. Bring-up sequence (from the Galaxy A31 connsys RE, same wmt/gen4m stack)

1. `mtinit` talks to `/dev/wmtdetect`: power detect → get SOC chip ID →
   `SET_CHIP_ID` → `MODULE_CLEANUP` → `DO_MODULE_INIT`. This creates
   `/dev/stpwmt`, `/dev/wmtWifi`, `/dev/stpbt`.
2. `mtdaemon` keeps `/dev/stpwmt` open, answers firmware commands from the
   kernel (`srh_patch` / `srh_rom_patch`) and powers the chip on
   (`WMT_IOCTL_LPBK_POWER_CTRL`). Firmware blobs are downloaded into EMI.
3. `echo 1 > /dev/wmtWifi` functions-on Wi-Fi → `wlan0` appears.
4. `wpa_supplicant -D nl80211` + DHCP (WEXT is disabled in this kernel).

Our kernel has no devtmpfs, so all device nodes must be created manually with
`mknod` after the modules register their majors (read majors from `/proc/devices`).

## 3. Firmware harvested from fleur vendor dump

From `xiaomi-mt6781-fleur-dev/xiaomi_fleur_dump` (MIUI 13.0.10, Android 11):

`WMT_SOC.cfg` (`co_clock_flag=1`, BTIF config), `WIFI_RAM_CODE_soc2_2_*`,
`soc2_2_ram_{bt,mcu,wifi}_2_1_hdr.bin` (and `2a_1` variants),
`soc3_0_ram_{bt,mcu}_1a_1_hdr.bin`.

These are staged in the Ubuntu rootfs at `/lib/firmware/` (plus `WMT.cfg`
copy). `mtinit`/`mtdaemon` are staged at `/usr/local/sbin/`.

## 4. Tools built from source (in `analysis/wifi-tools/`)

- `mtinit` — C, musl cross-compiled static aarch64. Patched chip table to
  accept `0x6781` (MT6781).
- `mtdaemon` — C, musl cross-compiled static aarch64. Derived from
  open-source reimplementation but **patched from scratch** for our chip:
  accepts `0x6781`, uses `soc2_2_ram_*` firmware names, implements
  `srh_rom_patch` with `addRess[0]=0`, sets `WMT_SOC.cfg` via ioctl 21,
  and tells the kernel the chip ID via ioctl 23.
- `forceinsmod` — C tool calling `finit_module()` with
  `MODULE_INIT_IGNORE_MODVERSIONS|IGNORE_VERMAGIC`. Tested: this 4.14 vendor
  kernel ignores those flags (still `ENOEXEC`), so it does not help.

## 5. Ioctl constants reverse engineered from `wmt_launcher`

Disassembled the stock bionic binary with aarch64 objdump and decoded the
ADRP/ADD immediate ioctl commands (`analysis/device/wifi/wmt_launcher.dis`,
`parse_ioctl.py`):

```
_IOW (0xA0, 5, 4)    SET_STP_MODE
_IOW (0xA0, 7, 4)    LPBK_POWER_CTRL
_IOR(0xA0,12, 4)    GET_CHIP_INFO
_IOW (0xA0,13, 4)    SET_LAUNCHER_KILL
_IOW (0xA0,14, 4)    SET_PATCH_NUM
_IOW (0xA0,15, 8)    SET_PATCH_INFO
_IOWR(0xA0,21, 8)    WMT_CFG_NAME
_IOR(0xA0,22, 4)    QUERY_CHIPID
_IOR(0xA0,29, 4)    (unknown — likely patch version/status)
_IOR(0xA0,30, 8)    (unknown)
_IOW (0xA0,31, 8)    SET_ROM_PATCH_INFO
```

These confirm most of the open-source loader's constants; 29/30 still need
semantic identification from the surrounding disassembly.

## 6. The hard blocker: module version CRC

Vendor modules built for other fleur firmware builds have vermagic with a
different git suffix (`ga31adf04f219`, `e39a2e2e26eb`, `g9c006bf7e943`, …).
Our kernel is `g53519c057ebf`. Results:

- Patching vermagic alone → `module_layout: disagrees about version`.
- Zeroing all module `__versions` CRCs → still `module_layout` disagreement
  (`check_modstruct_version` is a hard check).
- `finit_module` ignore flags → ignored by this kernel.
- Swapping to a kernel matching the modules always bootlooped with
  `VFS: Cannot open root device "ram"`, i.e. the initramfs was not mounted
  after the boot image was rebuilt. (Tried: zero-padded ramdisk, exact-size
  ramdisk, stock ramdisk modified, minimal ramdisk.) Restored working image
  every time.

## 7. What is NOT a dead end

Need a module built against **`g53519c057ebf`**, or a way to patch that
kernel's `__kcrctab_module_layout`. Concrete paths, in order of preference:

1. Find/download the MIUI build whose kernel is `g53519c057ebf` (build date
   2023-03-02 — likely a MIUI 13.0.9/13.0.10/Android 12 or early 14 EEA/global
   build) and extract `vendor/lib/modules/{wmt_drv,wmt_chrdev_wifi,wlan_drv_gen4m}.ko`
   plus its `vendor/firmware`. No boot-image changes needed.
2. Build those modules from MediaTek's kernel-module source for CONSYS_6781
   against a matching 4.14.186 source tree (MiCode `MTK_kernel_modules`,
   `fleur-*` branch) — heavier but fully from source.
3. Patch the running kernel image **in place** (same size, original ramdisk
   and DTB untouched): locate `__kcrctab_module_layout` via the kernel's
   kallsyms/`check_version` disassembly and overwrite its 8-byte CRC with the
   CRC expected by the modules. This avoids all boot-image layout changes.

Once a module loads, the remaining bring-up is already implemented and staged:
load modules in order → create char nodes → `mtinit` → `mtdaemon` →
`echo 1 > /dev/wmtWifi` → `ip link set wlan0 up` → `wpa_supplicant -D nl80211`.

## 7b. Breakthrough and current blocker (later session)

**Solved:** module loading. Two tricks together work on the running 4.14.186 kernel:
1. Patch the module's `vermagic` string to `4.14.186-perf-g53519c057ebf`.
2. Rename every entry in the module's `__versions` section (e.g. first char → `X`)
   so `check_version()` finds no matching name and **skips the CRC check**.
   Zeroing the CRC does *not* work; renaming does (`no symbol version for
   module_layout`, module taints kernel and loads).

Using `insmod` with those patched modules:
- Dec-2022 (V13.0.7 SKEMIXM) modules: load, register majors 154/190/473/474,
  `mtinit` succeeds, but power-on crashes in `mtk_wcn_consys_hw_reg_ctrl+0xa4`
  (NULL callback deref, `el1_da`).
- Nov-2023 (V14.0.6) modules: load cleanly, `wlan_drv_gen4m` probes, allocates
  the reserved memory (0x600000 @ 0x18000000), registers the wlan device —
  but power-on via `mtdaemon`/function-on still reboots the phone.
- A binary patch zeroing three callback loads in `mtk_wcn_consys_hw_reg_ctrl`
  was staged for testing but not yet validated.

`mtinit` was adapted from scratch: accepts `0x6781`, forces the chip ID when
the kernel returns 0, and skips the hanging `MODULE_CLEANUP` ioctl.

**Still missing:** `wlan0`. The remaining fault is a driver/DTB/clock mismatch
during CONSYS power-on. Only a driver built against this exact kernel/DTB
(build `g53519c057ebf`, 2023-03-02) can be guaranteed to work.

Device state: slot `a`, working Ubuntu boot image, ADB online, auto-start WiFi
service disabled. Nothing is bootlooping.

## 7c. Exact-build modules obtained (latest)

The user downloaded `fleur_global_images_V13.0.8.0.SKEMIXM_20230302...tgz`.
Its `boot.img` kernel is **exactly** `4.14.186-perf-g53519c057ebf` (confirmed).
Extracted from `super.img` using `lpunpack.py` (unix3dgforce) and a small ext4
reader (`ext4read.py`) from `vendor_a.img`:

```
analysis/device/wifi/v138/modules/
  wmt_drv.ko, wmt_chrdev_wifi.ko, wlan_drv_gen4m.ko, connfem.ko, WMT_SOC.cfg
```
All four `.ko` files have vermagic matching the running kernel exactly and
**load cleanly unpatched** (`insmod` rc=0, majors 154/190/473/474 registered,
`wlan_drv_gen4m` probes and allocates `wifi-reserve-memory`).

`mtinit` also succeeds fully on this build.

Tested both a DTB compatible patch (`mt6781`→`mt6785`, same length) and a driver
compatible patch (`mediatek,connectivity-combo`→`mediatek,mt6781-consys`);
both modules load, but function-on still panics. The kernel is missing the
consys platform driver that sets `g_pdev` (no `mtk_*consys*` driver appears in
`/sys/bus/platform/drivers`), so platform ops dereference NULL.

**Remaining crash:** `echo 1 > /dev/wmtWifi` (function-on) still panics in
`mtk_wcn_consys_hw_reg_ctrl+0xa4` (NULL `g_pdev`). The driver's of_match table
contains `mediatek,connectivity-combo` and `mediatek,mt6781-consys`, but the
DTB only exposes `mediatek,mt6781-consys`; the platform device is not bound,
so platform ops dereference NULL. Next step is to patch the DTB compatible
string (or force-bind a platform device), not the driver binary.

Device state: slot `a`, Ubuntu, ADB online, stable.

## 7d. Decisive source-level finding (latest)

Disassembly of the exact `wmt_drv.ko` plus its matching MediaTek source
(`connectivity/common/common_main/platform/mtk_wcn_consys_hw.c`) shows:

- `mtk_wcn_consys_hw_init()` registers `platform_driver mtk_wmt` whose
  `.of_match_table = apwmt_of_ids` contains `mediatek,mt6781-consys` — this is
  what sets `g_pdev` in `mtk_wmt_probe()`.
- Separately, `wmt_gpio_init()` calls
  `of_find_compatible_node(NULL, NULL, "mediatek,connectivity-combo")`.
- Therefore the consys DTB node must expose **both** compatibles. Stock fleur
  DTB has only `mediatek,mt6781-consys`.

A DTB patch to only `mediatek,connectivity-combo` booted but broke platform
probe (`g_pdev` still NULL); a DTB with both strings caused bootloop (the 64 MB
boot image tail/AVB layout is fixed, so rebuilding the DTB in place is unsafe).
The safe remaining route is to patch the module's `apwmt_of_ids` table so one
unused entry points at the existing `mediatek,connectivity-combo` string, or
to build a correctly AVB-resigned boot image with the two-compatible DTB.

Binary stubbing of `mtk_wcn_consys_hw_reg_ctrl`, `..._gpio_ctrl`,
`..._hw_pwr_on` and the `..._dump` callbacks prevented the panic but skipped
real hardware power-on, so no `wlan0` was produced — confirming the panic is
in platform-device setup, not the firmware loader.

Device stable on slot `a` with the original boot image; stale `rootcmd` /
`reboot-bootloader` files cleared.

## 7e. BREAKTHROUGH — stock wmt_loader via Android bionic linker (latest)

Running the **stock** `wmt_loader` / `wmt_launcher` binaries from the exact ROM
through the stock Android linker on Ubuntu finally performs the missing init.

Setup (all files from the same V13.0.8.0 ROM / its ramdisk):
```
/var/tmp/stock/bin/linker64        (from boot ramdisk system/bin/linker64)
/var/tmp/stock/bin/wmt_loader      (vendor_a.img bin/wmt_loader)
/var/tmp/stock/bin/wmt_launcher    (vendor_a.img bin/wmt_launcher)
/var/tmp/stock/lib64/{libc.so,libdl.so,liblog.so,libc++.so,libm.so,libcutils.so}
```
Run with:
```
LD_LIBRARY_PATH=/var/tmp/stock/lib64 \
  /var/tmp/stock/bin/linker64 /var/tmp/stock/bin/wmt_loader
```
Result (dmesg): `mtk_wmt_probe` **succeeds**, CONSYS EMI cleared, A-DIE
detected (id 6631), chip ID set to 0x6781, STP major 190 installed,
`wmtd_thread` starts. This is what my hand-written `mtinit` never did — it
never issued the detect ioctls that cause the platform driver to probe.

Then `mknod /dev/stpwmt c 190 0` and send the launcher's HIF ioctl:
```
/var/tmp/mtkioctl /dev/stpwmt 0x4004A005 0x24
```
`WMT_IOCTL_SET_STP_MODE = _IOW(0xa0, 5, int)`; hifconf `0x24` =
`STP_SDIO (0x4)` + `WMT_FM_COMM (2)<<4`. Log confirms
`luncher set STP mode success!`. (Using only `0x4` fails with
`invalid fm mode: 0`.)

Current blocker after `echo 1 > /dev/wmtWifi`:
```
wmt_ctrl_sdio_func(1057):mtk_wcn_hif_sdio_wmt_control(0, TRUE) fail(-8)
wmt_core_stp_init(822): turn on SDIO_FUNC_STP func fail (-8)
mtk_wcn_cmb_sdio_off no sd callback!!
```
i.e. the **HIF SDIO bridge client is not registered**. Need to load the
MediaTek `hif_sdio` kernel module (or register its SDIO client) before
function-on. The earlier NULL `g_pdev` crash is now fully solved.

Tool built: `analysis/wifi-tools/mtkioctl` (static aarch64, source in
`src/mtkioctl.c`) — sends arbitrary ioctl to a device node by hex cmd/arg.

## 7f. SDIO host DTB patch + current blocker (latest)

The stock loader also depends on the MMC host being in SDIO mode. Stock fleur
DTB sets `msdc1@11240000/host_function = 1` (MSDC_SD) and has a `no-sdio`
property. Kernel enum (`include/dt-bindings/mmc/mt6781-msdc.h`):
`MSDC_EMMC=0`, `MSDC_SD=1`, `MSDC_SDIO=2`.

`analysis/device/wifi/patch_sdio_simple.py` applies a **safe in-place** patch
to `ubuntu-fleur-boot.img` → `wifi/boot-sdio.img` (same file size, no FDT
header/size changes, so no bootloop):
- `host_function` byte `01` → `02` for msdc1 only (msdc0 stays `00`)
- `no-sdio` property name renamed `xo-sdio` (same length)

Verified after flashing `boot_a`: `host_function=02`, `no-sdio` absent, device
boots normally. `boot-sdio.img` md5 `29ab63bc9393b3213b9492b19a0b5fc6`.
Note earlier size-changing DTB rebuilds (`boot-dtb-both2.img`) always
bootlooped; in-place patches are the only safe DTB route.

With this patch `mtk-msdc` now probes `msdc1` as SDIO (`DT probe msdc11!`,
`device renamed to externdevice`), but **no SDIO card ever enumerates**:
- `/sys/bus/sdio/devices` and `/sys/bus/mmc/devices` stay empty
- boot log: `Card insert<1>`, then `CMD52 MSDC_INT_RSPCRCERR`, `CMD1/CMD55`
  all CRC-error; card detect GPIO asserts but nothing answers
- `vcn33_wifi`, `vcn18`, `vmch`, `vmc` regulators all report `disabled`
  (`vio18` is enabled); `msdc_sdio_power()` in `mt6781/msdc_cust.c` is a
  no-op for host id 1, so combo-chip SDIO power must come from CONSYS.

Consequences in WMT: after loader + `WMT_IOCTL_SET_STP_MODE` (`0x24`), func-on
still fails with `hif_sdio_stp_on:no supported func probed` →
`mtk_wcn_hif_sdio_wmt_control(0,TRUE) fail(-8)` → `wmt_core_stp_init` fails.
`g_pdev` is now correct; the fault is strictly "no SDIO card".

Other findings:
- Stock `wmt_launcher -m 4 -p /lib/firmware/` (4 = SDIO mode; I had wrongly
  used 3 = BTIF) stays alive but never opens `/dev/stpwmt` — likely blocked
  in bionic property-service init (no `/dev/socket/property_service`).
- My `mtdaemon` also doesn't get firmware requests; kernel shows
  `wmt_ctrl_ul_cmd:wait signal timeout` and
  `mtk_wcn_soc_rom_patch_dwn:failed to get patch`.
- `echo 1 > /dev/wmtWifi` can block indefinitely (use `timeout`).
- Heavy recursive scans of `vendor_a.img` via `ext4read.py` crash OpenCode;
  avoid them.

Device currently: slot `a`, `boot-sdio.img` flashed, boots fine, root command
loop clean. Known-good rollback image remains `ubuntu-fleur-boot.img`.

## 7g. BTIF HIF breakthrough + VCN33 power failure (latest)

Restored original `ubuntu-fleur-boot.img` (stock `msdc1/host_function=1`;
confirmed stock MIUI `v138/images/boot.img` DTB also has `1`, so Wi-Fi SDIO
is **not** simply msdc1 — our SDIO DTB patch was a red herring).

Discovered `wmt_launcher -m 4` = SDIO, `-m 3` = BTIF, `-m -1` = UART.
`STP_BTIF_FULL=0x03`, `STP_SDIO=0x04`, `WMT_FM_COMM=2`, so HIF ioctl arg for
BTIF is `0x23` (vs `0x24` for SDIO). Setting it works:
```
/var/tmp/mtkioctl /dev/stpwmt 0x4004A005 0x23
-> opfunc_hif_conf: WMT HIF info added
```
Now `echo 1 > /dev/wmtWifi` returns I/O error and the WMT core really enters
BTIF STP: logs show `STP-BTIF`, `btif_rxd`, BTIF TX/RX DMA dumps — **no SDIO
card needed**. This confirms BTIF is the correct STP transport path here.

But the chip never answers:
```
wmt_dev_rx_timeout: gRxCount != 0 (-1)
wmt_ctrl_rx: RX waiting [14508] ms
BTIF TX DMA: data in tx dma is not completely sent by HW
mtk_wcn_consys_hw_pwr_on: CONSYS-HW-PWR-ON, start
consys_hw_vcn33_ctrl: Turn on reg_VCN33_1_BT in legacy mode
mtk_wcn_consys_hw_pwr_on(900): CONSYS-HW-PWR-ON, failed!(-7)
```
So the remaining blocker is **CONSYS power-on failing** — VCN33 control falls
back to "legacy mode" (direct PMIC register writes) and returns -7, leaving
the combo chip unpowered/in reset, hence no BTIF/SDIO response and no `wlan0`.

Also: `WMT_IOCTL_FUNC_ONOFF_CTRL` (`0x4004A006`, arg `0xBEEF003`) is compiled
out (`#if WMT_DBG_SUPPORT`), so only the `/dev/wmtWifi` write triggers func-on.

Also: `cfg80211` is built into the kernel (so it isn't the missing piece).

## 7h. Regulator supply DTB patch (did not resolve the blocker)

`wifi/dtb_add_supplies.py` correctly adds `vcn33_bt-supply` (phandle `0xc7`)
and `vcn33_wifi-supply` (phandle `0xc8`) to the `/consys@18002000` node:
- rebuilds the FDT with **correct** header fields (`size_dt_strings` unchanged,
  only `totalsize`, `off_dt_strings`, `size_dt_struct` updated)
- consumes the added bytes from the zero padding after the DTB so the 64 MB
  image size is unchanged → verified boot works (`boot-supplies.img`,
  md5 `d6e45bb506edc40e3ef014092c2b2d01`)

Earlier `boot-dtb-both2.img` bootlooped because `size_dt_strings` was wrongly
incremented; the stale reboot trigger also caused a false boot-failure once.

With the supplies present, `/proc/device-tree/consys@18002000/` shows both
properties and the device boots, **but CONSYS power-on still fails**:
```
consys_hw_vcn18_ctrl: Turn on VCN18 in legacy mode
consys_hw_vcn33_ctrl: Turn on reg_VCN33_1_BT in legacy mode
consys_hw_vcn28_ctrl: Turn on reg_VCN28 in legacy mode
mtk_wcn_consys_hw_pwr_on(900): CONSYS-HW-PWR-ON, failed!(-7)
```
The ~6.35 s gap before `-7` looks like a hardware-ready polling timeout, not
a regulator-get error. So the chip still does not come out of reset; BTIF TX
DMA never drains and RX times out. No `wlan0`.

At this point the driver/platform init chain is fully understood:
stock loader (chip detect + platform probe) ✅, HIF config (BTIF `0x23`) ✅,
regulator supplies ✅, firmware staging ✅ — the remaining failure is
hardware-level CONSYS power-on inside the exact vendor driver.

## 7i. Correct firmware, daemon fixes, calibration blocker (latest)

**Correct firmware variant**: `soc2_2_ram_*_2a_1_hdr.bin` (not `*_2_1_*`). With
`2a` the driver's `wmt_core_hw_check` succeeds and reports chip id `0x6781`;
with `2_1` it fails (`get hwcode (chip id) fail (-3)`). Daemon `mtdaemon2` now
uses the `2a` files (source currently back on `2_1` — revert to `2a`!).

**Fixed bugs in `wifi-tools/src/mtdaemon.c`**:
- `WMT_IOCTL_WMT_QUERY_CHIPID` returns the chip id in the ioctl **return value**
  (26497 = 0x6781), not via copy_to_user. Passing NULL originally killed the daemon.
- `WMT_IOCTL_LPBK_POWER_CTRL` arg must be **2** (forces func_on); arg 1 is gated
  behind `always_pwr_on_flag`.
- LOG macros now fflush (static musl binary ignores `stdbuf`).

**Current chain now works**: stock loader → platform probe; daemon sets cfg
(`WMT_SOC.cfg`), chip id, BTIF HIF; LPBK power-on → `CONSYS-HW-PWR-ON finish(0)`;
ROM patches downloaded to EMI; `hw_check` reads chip id `0x6781`; STP Tx/Rx
traffic flows over BTIF.

**Remaining blocker**: `mtk_wcn_soc_calibration` fails:
```
wmt_core_init_script_retry(718): read (start RF calibration data) iRet(-1) evt len err(rx:0, exp:6)
mtk_wcn_soc_do_calibration(4017): do calibration failed (-1)
mtk_wcn_soc_sw_init(1499): calibration failed  → sw_init -36 → func_on fails
```
The command is `{01 14 01 00 01}`, expected event `{02 14 02 00 00 01}` —
the chip sends no response. `calibration_table` has only this one command.

Binary stubs skipping calibration (`wmt_drv-nocal.ko`, `-nocal2.ko`) let sw_init
continue but the firmware asserts (`<ASSERT> id=0x1 BT, swid=0x6721, lr=0x46E84`)
and later init steps fail; still no `wlan0`. Do not trust those modules.

`WMT.cfg` power-on slots were added (all `10`) and `co_clock_flag` toggled —
neither changed the calibration failure. No NVRAM (`/data/nvram/APCFG/APRDEB/WIFI`)
exists on this device; the ROM images contain none either.

Device: slot `a`, `boot-supplies4.img` flashed (consys has all four supplies),
boots fine. Recent community reference `pminervini/mt6750-connsys` documents
the same class of CONSYS/BTIF stack and stresses NVRAM + launcher firmware
naming outside Android.

## 7j. Clean single-daemon run (confirms calibration blocker)

With exactly one daemon (the bring-up script itself starts one — earlier runs
had two daemons racing on `/dev/stpwmt`), the full handshake is visible:
```
srh_rom_patch → patch info for types 0/3/4 set → command result: ok
CONSYS-HW-PWR-ON finish(0)
hw_check: chip id 0x6781
calibration: start RF calibration data → rx:0, exp:6 → do calibration failed(-1)
sw_init -36 → func_on fails
```
So the daemon and firmware path are now fully correct. Two daemons were a
transient mistake, not the cause. `WMT.cfg` power-on slots and `co_clock_flag`
have no effect. Only the chip's missing calibration response remains.

`wifi-tools/src/mtdaemon.c` currently uses the correct `2a` firmware names;
staged binary is `/var/tmp/mtdaemon3`.

## 7k. BREAKTHROUGH — correct firmware is `2_1`, chip powers on, wlanProbe runs

The earlier `2_1` failures were caused by the **buggy daemon** (NULL chip-id ioctl,
wrong LPBK arg), not the firmware. With `mtdaemon4` (fixed daemon, `2_1` files)
and exactly one instance:
```
srh_rom_patch → patch info for types 0/3/4
CONSYS-HW-PWR-ON finish(0)
hw_check: chip id 0x6781
CALIBRATION SUCCEEDS (no error!)
mtk_wcn_soc_calibration_backup: gBTCalResultSize=552 gWiFiCalSize=8192 → Backup success
coex config steps run → "chip powered on!"
```
`2a` was the wrong variant — it breaks calibration. **Use `2_1`.**

Then `echo 1 > /dev/wmtWifi` (returns I/O error but does trigger) reaches:
```
opfunc_wlan_probe → wlanProbe enter → glBusSetIrq request_irq(221)
wlanCfgInit, wlanLoadDefaultCustomerSetting
request_firmware: wifi_sigma.cfg → wifi.cfg (both missing, hangs)
```
So the last blocker moved to the **wlan driver's config files**. Staged empty
`/lib/firmware/wifi.cfg` and `wifi_sigma.cfg` so request_firmware succeeds.

Next: clean reboot → load modules → mtdaemon4 → func-on → check wlan0.

## 7l. wlan0 CREATED (partial) — final steps

After staging `wifi.cfg`, `wifi_sigma.cfg`, `txpowerctrl.cfg` (all with a
single comment line — empty files give -22), wlanProbe completed:
```
wlanDownloadFW: WIFI_RAM_CODE_soc2_2_2_1.bin done
FW_START EVT success!! / Ready bit asserted
wlanProbe: probe success, feature set: 0x84881418, persistNetdev: 1
/sys/class/net/wlan0 exists, MAC 00:08:22:e8:86:ff, operstate down
```
Caveats: `glLoadNvram fail` → dynamically generated MAC (expected, no NVRAM).
Repeated `echo 1 > /dev/wmtWifi` writes cause `RST_DRV_OWN_FAIL` asserts and
tear wlan0 down — trigger only ONCE per boot.

Rootfs has no `ip`/`iw`/busybox; `analysis/wifi-tools/src/ifup.c` was compiled
to `ifup` for SIOCSIFFLAGS. Next clean run: one func-on, wait ~30s, ifup.

## 7m. Wi-Fi WORKING — wlan0 up, nl80211 scan works

Final recipe (all confirmed in a clean run):
1. Modules: `connfem`, `wmt_drv` (exact, unpatched), `wmt_chrdev_wifi`,
   `wlan_drv_gen4m` from V13.0.8.0.
2. `wmt_loader` via bionic linker (chip detect / platform probe).
3. `/var/tmp/mtdaemon4` — fixed daemon using **`soc2_2_ram_*_2_1_hdr.bin`**
   (NOT `2a`), one instance only. Calibration + backup succeed.
4. One single `echo 1 > /dev/wmtWifi` — repeated writes cause asserts.
5. Firmware configs in `/lib/firmware`: `wifi.cfg`, `wifi_sigma.cfg`,
   `txpowerctrl.cfg` — each must be NON-EMPTY (a comment line works).
6. `ifup wlan0 up` (compiled `wifi-tools/ifup`, no iproute2 in rootfs).
7. `nlscan wlan0` (compiled `wifi-tools/nlscan`, raw netlink nl80211):
   `nl80211 family id: 19`, `scan triggered on wlan0 (ifindex 31)`,
   `scan dump: 48 bytes received`.

Result: `/sys/class/net/wlan0` exists, flags `0x1002` (UP), MAC
`00:08:22:e8:86:ff` (dynamically generated — no NVRAM), `phy0` present.

`glLoadNvram fail` is expected and non-fatal. Remaining nice-to-have: a
wpa_supplicant binary for association/DHCP (rootfs has no `ip`/`iw`/
wpa_supplicant). The original goal — working `wlan0` — is achieved.

## 7n. FULL INTERNET CONNECTIVITY — INDRA C

Cross-compiled on host (all staged persistently in `/usr/local/sbin/`):
- `wpa_supplicant` 2.11 (static aarch64, libnl-3.8.0 static, internal TLS)
- `busybox` 1.36.1 (static aarch64, udhcpc + ifconfig + route + ping)
- `ifup`, `nlscan`, `minidhcp` (helpers)

Connect sequence (`sh /usr/local/sbin/wifi-connect.sh [ssid] [psk]`):
```
wpa_supplicant -i wlan0 -D nl80211 -c /var/tmp/wpa.conf -B
  → Associated with e4:72:e2:d5:85:4c
  → WPA: Key negotiation completed [PTK=CCMP GTK=TKIP]
  → CTRL-EVENT-CONNECTED
udhcpc -i wlan0 -n -q -s /var/tmp/udhcpc.script
  → lease 192.168.100.194 from 192.168.100.1, mask 255.255.255.0
  → DNS 118.98.44.100 118.98.44.10
```
Verified: ping gateway 3/3, ping 8.8.8.8 3/3 (~23 ms), DNS resolves
google.com → 216.239.38.120. Default route via wlan0. `/etc/resolv.conf`
set to 8.8.8.8 / 1.1.1.1.

`udhcpc` needed SO_BINDTODEVICE but my hand-written minidhcp still got no
offer — busybox udhcpc works perfectly.

Fully persistent scripts: `/usr/local/sbin/wifi-up.sh`, `wifi-connect.sh`.

### 2026-11-29 script fixes
- `wifi-up.sh`: replaced `/system/bin/insmod` (Bionic toybox, gave EPERM from
  native Ubuntu) with `/usr/local/sbin/busybox insmod`.
- Both `wifi-up.sh` and `wifi-connect.sh`: changed `exec >/var/tmp/*.log` to
  `exec >>/var/tmp/rootout` because root cannot create/truncate those files in
  the sticky `/var/tmp`; the rootcmd loop owns rootout.
- Bring-up/connect must run through the rootcmd loop (uid 2000 lacks
  CAP_NET_ADMIN/RAW for insmod/mknod/sockets). Working sequence:
  rootcmd `sh /usr/local/sbin/wifi-up.sh` (~50 s), then rootcmd
  `sh /usr/local/sbin/wifi-connect.sh` (~45 s). Got IP 192.168.100.195.

## 8. Files

- `analysis/device/wifi/` — downloaded kernels, modules, firmware, boot images,
  disassembly, ioctl parser, CRC patch scripts.
- `analysis/wifi-tools/` — musl aarch64 cross toolchain and C sources for
  `mtinit`, `mtdaemon`, `forceinsmod`.
