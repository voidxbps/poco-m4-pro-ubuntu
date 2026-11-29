#!/bin/sh
# On-screen TTY + reboot-to-fastboot control loop. Port of the reference
# rootfs-overlay/etc/local.d/04-control.start.
mkdir -p /dev/dri /dev/pts /var/tmp /var/log
mknod /dev/dri/card0 c 226 0 2>/dev/null
chmod 666 /dev/dri/card0 2>/dev/null
mknod /dev/kmsg c 1 11 2>/dev/null
mknod /dev/ptmx c 5 2 2>/dev/null
mount -t devpts devpts /dev/pts 2>/dev/null

# Proof that PID 1 is the real Ubuntu init (systemd)
cat /proc/1/cmdline > /ubuntu-pid1.txt 2>/dev/null
echo "ubuntu userspace up $(date)" >> /ubuntu-bootmark.txt

sleep 12
/sbin/gentty >/var/log/gentty.log 2>&1 &
while true; do
    if [ -e /var/tmp/reboot-bootloader ]; then
        rm -f /var/tmp/reboot-bootloader
        /sbin/rebootboot
    fi
    if [ -e /var/tmp/poweroff ]; then
        rm -f /var/tmp/poweroff
        /sbin/poweroffnow
    fi
    sleep 1
done
