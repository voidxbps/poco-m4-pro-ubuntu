# Fixes for Ubuntu 20.04 native boot on `fleur`

Two problems were diagnosed from the phone's own logs; both are fixed entirely
in the **rootfs** — no kernel, ramdisk or boot partition rebuild is required.

## 1. USB ADB: correct the bind ordering

Evidence (systemd journal on the phone):

```
configfs-gadget gadget: adding 'Function FS Gadget' --> -19
configfs-gadget musb-hdrc: failed to start g1: -19
adbd W ... timed out while waiting for FUNCTIONFS_BIND, trying again
```

`-19` = `ENODEV`: the gadget was bound to `musb-hdrc` **before** `adbd` opened
`/dev/usb-ffs/adb/ep0`. The Gentoo reference avoids this with a delayed,
separate UDC bind (`05-udc.start`). The Ubuntu port had three conflicting USB
scripts (tarball version binds inline, installed version binds nowhere,
`/data/fleur-usb-bind.sh` binds on a fixed 10-second timer), plus a duplicate
functionfs mount (`ffs=32` / EBUSY).

Fix:

* `fleur-usb.service` → `fleur-usb.sh`: prepare configfs + functionfs **only**,
  idempotently, with the proven `0x18d1:0xd001` ADB VID/PID. It explicitly
  leaves `UDC` empty.
* `fleur-adbd.service`: starts `adbd` after the gadget is prepared.
* **new** `fleur-usb-bind.service` → `fleur-usb-bind.sh`: waits until
  `/dev/usb-ffs/adb/ep0` actually exists, then unbinds any stale gadget, sets
  `cmode`/`soft_connect`, binds `musb-hdrc`, and records the final UDC state.

Ordering: `fleur-usb.service` → `fleur-adbd.service` → `fleur-usb-bind.service`.

## 2. On-screen TTY: nothing was broken with PAM

`/var/tmp/tty-output` on the phone showed the real cause:

```
pocoubuntu login:
Login timed out after 60 seconds.
```

`login` was running correctly; nobody ever typed into `/var/tmp/tty-input`, so
it timed out and `gentty` respawned it (`LOGIN-EXIT status=0 - restarting`).

Login credentials are **redacted** from this public repository. They were set
during bring-up and verified against `/etc/shadow` on the device; recover them
from your own local notes or reset them from recovery. Never store credentials
in tracked files.

Send credentials one line at a time from the host while Ubuntu is running and
ADB is authorized (replace the placeholders with your own values):

```
printf '<user>\n'      | ./tty-send
printf '<password>\n'  | ./tty-send
./tty-read
```

`tty-send`/`tty-read` are in `host/`. `apply-fixes.sh` also raises
`LOGIN_TIMEOUT` in `/etc/login.defs` from 60 to 120 seconds so slow typing via
ADB does not get cut off.

## Applying

`apply-fixes.sh` is designed to be run from **OrangeFox recovery**. It backs up
every replaced file to `/data/ubuntu-fixes/backup/`, remounts `/data/gentoo.img`
read-write, installs the new scripts/units, enables the new bind unit, and
detaches the loop device. It does **not** touch any boot partition or slot.

```sh
adb push analysis/fixes /data/ubuntu-fixes
adb shell 'sh /data/ubuntu-fixes/apply-fixes.sh'
```

Then boot the staged Ubuntu image (do this only when ready):

```sh
adb shell 'echo 1 > /var/tmp/reboot-bootloader'
fastboot flash boot_a /data/ubuntu-fleur-boot.img   # or boot_b, one slot only
fastboot set_active a
fastboot reboot
```

Verification once Ubuntu is up:

```sh
adb shell 'cat /var/log/fleur-usb-bind.log'
# expect: ep0 ready after N polls / UDC=musb-hdrc / state=configured
adb devices
# FMIZIRT4YP5TTORG    device
```

If the gadget still refuses to bind, the journal lines in `/var/log/fleur-usb*.log`
plus `dmesg | grep -i gadget` will show the new failure point.

## Final resolution (verified on device)

The boot image was flashed to `boot_a` (slot `b` left untouched as rollback).
After several iterations, the working configuration is:

1. **Gadget bind** is fully self-contained in `fleur-usb.sh`: an initial bind
   attempt followed by a background delayed-retry loop (18 s, then up to 10
   attempts). It does not rely on a separate systemd bind unit ordering.
   Result: `cat /sys/class/udc/musb-hdrc/state` → **`configured`**.
2. **ADB authorization** required two extra changes:
   * the host public key must be present in **both** `/data/misc/adb/adb_keys`
     and the rootfs `/adb_keys` (this `libadbd_auth` reads both paths);
   * both files must be owned by **`shell:shell` (uid 2000)** with mode **0644**.
     With root-owned 0600 files adbd dropped privileges and saw no keys, giving
     `adb devices` → `unauthorized` even though the USB gadget was fine.
3. Verified from a booted Ubuntu:
   * `adb devices` → `FMIZIRT4YP5TTORG  device`
   * `/proc/1/cmdline` → `/lib/systemd/systemd`
   * `uname -a` → `Linux pocoubuntu 4.14.186-perf-g53519c057ebf ... aarch64`
   * rootfs on `/dev/loop0`, `/data` f2fs mounted
   * on-screen TTY login works: `root` / `<redacted>` → `root@pocoubuntu:~#`

The phone is currently booted into Ubuntu on slot `a`. To return to OrangeFox:
`adb shell 'echo 1 > /var/tmp/reboot-bootloader'`, then `fastboot set_active b && fastboot reboot`.
