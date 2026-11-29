#!/bin/sh
# Started by the static PID-1 shim, before systemd. Wait for the configfs
# gadget to finish binding, then run adbd from the TWRP runtime.
exec >/var/log/adbd-early.log 2>&1
echo "START $(date)"
sleep 3
mkdir -p /dev/socket
chmod 755 /dev/socket
export LD_LIBRARY_PATH=/system/lib64:/system/lib64/hw
echo "keys: $(ls -l /data/misc/adb/adb_keys 2>&1)"
exec /system/bin/adbd
