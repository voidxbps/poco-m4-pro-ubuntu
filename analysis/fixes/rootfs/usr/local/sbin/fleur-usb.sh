#!/bin/sh
# Prepare + bind the ADB USB gadget on fleur (Ubuntu 20.04).
# Self-contained: the delayed rebind runs in a background subshell, so it does
# not depend on systemd unit ordering. Mirrors the reference 00-usb.start +
# 05-udc.start: first bind usually fails (-ENODEV) before adbd opens ep0, the
# delayed retries succeed once adbd is up.
exec >/var/log/fleur-usb.log 2>&1
echo "START $(date)"
C=/config/usb_gadget/g1

echo "UDCs: $(ls /sys/class/udc 2>&1)"
mount -t configfs none /config 2>/dev/null
echo "configfs rc=$?"
mkdir -p "$C/strings/0x409" "$C/configs/b.1/strings/0x409" "$C/functions/ffs.adb"

echo 0 > "$C/bDeviceClass"
echo 0 > "$C/bDeviceSubClass"
echo 0 > "$C/bDeviceProtocol"
echo 0x40 > "$C/bMaxPacketSize0"
echo 0x0223 > "$C/bcdDevice"
echo 0x0200 > "$C/bcdUSB"
echo 0x18d1 > "$C/idVendor"
echo 0xd001 > "$C/idProduct"
echo FMIZIRT4YP5TTORG > "$C/strings/0x409/serialnumber"
echo xiaomi > "$C/strings/0x409/manufacturer"
echo 'Redmi Note 11S/Poco M4 Pro' > "$C/strings/0x409/product"
echo 1 > "$C/os_desc/b_vendor_code"
echo MSFT100 > "$C/os_desc/qw_sign"
ln -sf "$C/configs/b.1" "$C/os_desc/b.1"
echo 1 > "$C/os_desc/use"

mkdir -p /dev/usb-ffs/adb
if grep -q ' /dev/usb-ffs/adb ' /proc/mounts 2>/dev/null; then
    echo "functionfs already mounted"
else
    mount -t functionfs adb /dev/usb-ffs/adb \
        -o rmode=0770,fmode=0660,uid=2000,gid=2000,no_disconnect=1 2>&1
    echo "ffs mount rc=$?"
fi
echo adb > "$C/configs/b.1/strings/0x409/configuration"
echo 500 > "$C/configs/b.1/MaxPower"
echo 0x80 > "$C/configs/b.1/bmAttributes"
if [ ! -L "$C/configs/b.1/f1" ]; then
    ln -sf "$C/functions/ffs.adb" "$C/configs/b.1/f1"
fi
echo "f1=$(readlink "$C/configs/b.1/f1" 2>&1)"

echo 1 > /sys/module/musb_hdrc/parameters/kernel_init_done 2>/dev/null
echo 0 > /sys/devices/platform/mt_usb/saving 2>/dev/null
echo 1 > /sys/class/udc/musb-hdrc/soft_connect 2>/dev/null
for G in /config/usb_gadget/*; do [ -e "$G/UDC" ] && echo "" > "$G/UDC" 2>/dev/null; done
echo 1 > /sys/devices/platform/mt_usb/musb-hdrc/cmode 2>/dev/null
echo musb-hdrc > "$C/UDC" 2>&1
echo "first bind UDC=$(cat "$C/UDC" 2>&1)"
echo DONE

# ---- delayed rebind, independent of any other unit -----------------------
(
  exec >/var/log/fleur-usb-bind.log 2>&1
  echo "DELAYED REBIND START $(date)"
  sleep 18
  n=0
  while [ "$n" -lt 10 ]; do
    n=$((n + 1))
    echo "--- attempt $n $(date) ---"
    echo "ep0=$(ls -l /dev/usb-ffs/adb/ep0 2>&1)"
    echo "" > "$C/UDC" 2>/dev/null
    echo 1 > /sys/devices/platform/mt_usb/musb-hdrc/cmode 2>&1
    echo 1 > /sys/class/udc/musb-hdrc/soft_connect 2>&1
    echo musb-hdrc > "$C/UDC" 2>&1
    echo "write_rc=$? UDC=$(cat "$C/UDC" 2>&1)"
    if [ -r /dev/kmsg ]; then
        timeout 2 cat /dev/kmsg 2>/dev/null | grep -iE 'gadget|function|udc|ffs|musb' | tail -15
    fi
    STATE=$(cat /sys/class/udc/musb-hdrc/state 2>&1)
    echo "state=$STATE"
    case "$STATE" in
      *configured*) echo "BOUND on attempt $n"; break ;;
    esac
    sleep 3
  done
  echo "FINAL UDC=$(cat "$C/UDC" 2>&1) state=$(cat /sys/class/udc/musb-hdrc/state 2>&1)"
  echo DONE
) &
