#!/bin/sh
exec >/var/log/adbd.log 2>&1
echo "START $(date)"
mkdir -p /dev/socket /data/misc/adb
chmod 755 /dev/socket
ls -l /data/misc/adb/adb_keys 2>&1
export LD_LIBRARY_PATH=/system/lib64:/system/lib64/hw
exec /system/bin/adbd
