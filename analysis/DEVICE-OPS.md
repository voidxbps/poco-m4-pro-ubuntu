# Device operations — do not forget between sessions

## Reboot to bootloader
The ONLY working trigger on this device:

```sh
adb shell 'echo 1 > /var/tmp/reboot-bootloader'
```

`adb reboot bootloader` is not valid here: this is native Ubuntu, not a
normal Android ROM. Do not use it.

**Critical:** `/var/tmp/reboot-bootloader` is a level-triggered flag, not a
one-shot command. If it contains `1`, the watcher re-enters fastboot on EVERY
boot. After using it, immediately clear it once Android/Ubuntu is back:

```sh
adb shell 'rm -f /var/tmp/reboot-bootloader'
```

Forgetting this causes an apparent "random" fastboot loop.

## Current status (2026-12-01)
- Device is **offline: battery dead**. Stop all device work until it reappears
  with `adb devices`.
- Do not interpret an empty `adb devices` as a transient glitch and keep
  issuing commands; wait for the user or for the device to come back.

## Verification when back online
```sh
adb devices -l                      # expect FMIZIRT4YP5TTORG
adb shell 'cat /proc/uptime'
adb shell 'cat /sys/class/power_supply/battery/capacity'
```

## Bootloader / recovery notes
- Host has `fastboot` at `/usr/local/bin/fastboot`.
- Slots: `boot_a` = 64 MiB (Ubuntu), `boot_b` = 64 MiB (OrangeFox recovery).
- Byte-for-byte backups before any kernel experiment:
  - `/data/backups/boot_a_original.img` (md5 `30a911ea908432e8dcdf5307a07570f7`)
  - `/data/backups/boot_b_original.img` (md5 `ab16d64fecf53de45ced5dc7c970f2ec`)
  - `/data/backups/recovery_b.img`
- Return to OrangeFox: `echo 1 > /var/tmp/reboot-bootloader`, then
  `fastboot set_active b && fastboot reboot`.
- Wi‑Fi backup: `/data/backups/wifi-20261201.tar.gz` (see `WIFI-BACKUP.md`).

## Kernel port state
- Work paused at stage 2 completion. Stage-2 test kernel built but **not
  flashed**: `/data/kernel-port/fleur-mainline-boot.img`.
- Do NOT flash it without verifying the recovery path first.
