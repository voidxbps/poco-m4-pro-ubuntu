#!/bin/sh
# Bind the configfs gadget to the UDC after adbd has opened functionfs.
exec >/var/log/fleur-usb-bind.log 2>&1
echo "START $(date)"
sleep 10
C=/config/usb_gadget/g1
echo 1 > /sys/devices/platform/mt_usb/musb-hdrc/cmode 2>&1
echo 1 > /sys/class/udc/musb-hdrc/soft_connect 2>&1
echo musb-hdrc > $C/UDC 2>&1
echo "write_rc=$? state=$(cat /sys/class/udc/musb-hdrc/state 2>&1)"
echo DONE
