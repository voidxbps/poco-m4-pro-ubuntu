#!/bin/sh
# Delayed/retried UDC bind — equivalent to the reference 05-udc.start.
# adbd needs a few seconds after systemd reports it "started" before it has
# really opened /dev/usb-ffs/adb/ep0, so retry until the gadget binds.
exec >/var/log/fleur-usb-bind.log 2>&1
echo "START $(date)"
C=/config/usb_gadget/g1
echo "PATH=$PATH"
echo "ep0=$(ls -l /dev/usb-ffs/adb/ep0 2>&1)"
echo "gadget dir=$(ls -ld "$C" 2>&1)"
echo "f1=$(readlink "$C/configs/b.1/f1" 2>&1)"

n=0
while [ "$n" -lt 12 ]; do
    n=$((n + 1))
    echo "--- attempt $n at $(date) ---"
    echo "" > "$C/UDC" 2>/dev/null
    echo 1 > /sys/devices/platform/mt_usb/musb-hdrc/cmode 2>&1
    echo 1 > /sys/class/udc/musb-hdrc/soft_connect 2>&1
    echo musb-hdrc > "$C/UDC" 2>&1
    echo "write_rc=$? UDC=$(cat "$C/UDC" 2>&1)"
    # Capture fresh kernel messages for this attempt.
    if [ -r /dev/kmsg ]; then
        timeout 2 cat /dev/kmsg 2>/dev/null | grep -iE 'gadget|function|udc|ffs|musb' | tail -20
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
