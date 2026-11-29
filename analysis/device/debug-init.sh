#!/bin/sh
# PID-1 shim for fleur: the vendor initramfs/switch_root combination leaves
# /proc, /sys and /dev hidden, so set them up here with the STATIC busybox from
# the TWRP runtime, then hand over to the real Ubuntu systemd (PID 1).
BB=/system/bin/busybox-gentoo
exec >/data/ubuntu-init-debug.log 2>&1
echo "SHIM START pid=$$"

$BB mount -t proc proc /proc 2>&1; echo "proc rc=$?"
$BB mount -t sysfs sysfs /sys 2>&1; echo "sys rc=$?"
$BB mount -t tmpfs tmpfs /dev 2>&1; echo "dev rc=$?"
$BB mkdir -p /dev/block /dev/pts /dev/shm /dev/dri /dev/usb-ffs /dev/usb-ffs/adb
$BB mknod /dev/null c 1 3; $BB chmod 666 /dev/null
$BB mknod /dev/zero c 1 5; $BB chmod 666 /dev/zero
$BB mknod /dev/console c 5 1; $BB chmod 600 /dev/console
$BB mknod /dev/tty c 5 0; $BB chmod 666 /dev/tty
$BB mknod /dev/ptmx c 5 2; $BB chmod 666 /dev/ptmx
$BB mknod /dev/kmsg c 1 11; $BB chmod 644 /dev/kmsg
$BB mknod /dev/random c 1 8; $BB chmod 666 /dev/random
$BB mknod /dev/urandom c 1 9; $BB chmod 666 /dev/urandom
$BB mknod /dev/loop-control c 10 237
for i in 0 1 2 3 4 5 6 7; do $BB mknod /dev/block/loop$i b 7 $i; done
$BB mknod /dev/block/sdc59 b 259 43
$BB mknod /dev/dri/card0 c 226 0; $BB chmod 666 /dev/dri/card0
$BB mount -t devpts devpts /dev/pts 2>&1; echo "pts rc=$?"
$BB mount -t tmpfs tmpfs /dev/shm 2>&1; echo "shm rc=$?"

echo "--- after setup ---"
$BB ls -l /proc/self/exe 2>&1
$BB cat /proc/1/cmdline 2>&1; echo
$BB cat /proc/mounts 2>&1 | $BB grep -E ' /proc | /sys | /dev '

# capture systemd's kmsg log to /data
( while IFS= read -r line; do printf '%s\n' "$line"; done </dev/kmsg ) >/data/kmsg-capture.log 2>&1 &
sleep 1
echo "--- exec systemd ---"
exec /lib/systemd/systemd --log-target=kmsg --log-level=debug
