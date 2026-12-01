#!/system/bin/sh
# Stage-2 initramfs script for Ubuntu 20.04 on fleur.
# Based on the proven gentoo-init.sh from voidxbps/poco-m4-pro-gentoo, with one
# addition: /dev is mounted as tmpfs and populated with static nodes BEFORE
# switch_root, because systemd 245 treats a failed devtmpfs mount as fatal and
# this vendor kernel has no devtmpfs.
export PATH=/system/bin:/system/sbin:/sbin:/bin
echo "K2-UBUNTU: script start" > /dev/kmsg

mount -t proc proc /proc
mount -t sysfs sysfs /sys

# --- /dev setup (the Ubuntu-specific part) -------------------------------
mount -t tmpfs tmpfs /dev
mkdir -p /dev/block /dev/pts /dev/dri /dev/usb-ffs/adb /newroot
mknod /dev/null c 1 3 2>/dev/null; chmod 666 /dev/null
mknod /dev/zero c 1 5 2>/dev/null; chmod 666 /dev/zero
mknod /dev/console c 5 1 2>/dev/null; chmod 600 /dev/console
mknod /dev/tty c 5 0 2>/dev/null; chmod 666 /dev/tty
mknod /dev/ptmx c 5 2 2>/dev/null; chmod 666 /dev/ptmx
mknod /dev/kmsg c 1 11 2>/dev/null; chmod 644 /dev/kmsg
mknod /dev/random c 1 8 2>/dev/null; chmod 666 /dev/random
mknod /dev/urandom c 1 9 2>/dev/null; chmod 666 /dev/urandom
mknod /dev/loop-control c 10 237 2>/dev/null
for i in 0 1 2 3 4 5 6 7; do mknod /dev/block/loop$i b 7 $i 2>/dev/null; done
# Locate userdata by PARTNAME; mainline UFS may enumerate differently.
for b in /sys/class/block/*; do
    p=$(basename "$b")
    if [ "$(cat "$b/uevent" 2>/dev/null | grep PARTNAME | cut -d= -f2)" = "userdata" ]; then
        maj=$(cut -d: -f1 "$b/dev" 2>/dev/null)
        min=$(cut -d: -f2 "$b/dev" 2>/dev/null)
        [ -n "$maj" ] && [ -n "$min" ] && mknod /dev/block/userdata b "$maj" "$min" 2>/dev/null
        echo "K2-UBUNTU: userdata $p $maj:$min" > /dev/kmsg
        break
    fi
done
[ -e /dev/block/userdata ] || mknod /dev/block/userdata b 259 43 2>/dev/null
mount -t devpts devpts /dev/pts 2>/dev/null
echo "K2-UBUNTU: /dev ready" > /dev/kmsg

# --- rootfs on /data/gentoo.img (12 GB ext4 loop) ------------------------
/system/bin/loopattach
echo "K2-UBUNTU: loopattach rc=$?" > /dev/kmsg
/system/bin/busybox-gentoo mount -t ext4 -o rw /dev/loop0 /newroot
echo "K2-UBUNTU: rootfs rc=$?" > /dev/kmsg

# Make internal storage visible inside Ubuntu as /data
mount --move /data /newroot/data 2>/dev/null
/system/bin/busybox-gentoo mount --move /data /newroot/data 2>/dev/null

mkdir -p /newroot/var/log
echo "K2-UBUNTU: switch_root -> /sbin/init (systemd)" > /newroot/var/log/ubuntu-initramfs.log
echo "K2-UBUNTU: switching root" > /dev/kmsg
exec /system/bin/busybox-gentoo switch_root /newroot /sbin/init
