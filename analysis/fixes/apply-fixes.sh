#!/bin/sh
# Run from OrangeFox recovery (adb shell) with /data/ubuntu-fixes/ present.
# Applies the USB ordering + TTY convenience fixes to the Ubuntu rootfs
# inside /data/gentoo.img. Keeps a backup of every replaced file.
set -e
BASE=/data/ubuntu-fixes
IMG=/data/gentoo.img
MNT=/mnt/u24fix

[ -f "$IMG" ] || { echo "FATAL: $IMG missing"; exit 1; }
[ -d "$BASE/rootfs" ] || { echo "FATAL: $BASE/rootfs missing"; exit 1; }

mkdir -p "$BASE/backup"
LOS=$(losetup -f)
echo "Using $LOS"
losetup "$LOS" "$IMG"
mkdir -p "$MNT"
mount -t ext4 -o rw "$LOS" "$MNT"

for f in \
    usr/local/sbin/fleur-usb.sh \
    usr/local/sbin/fleur-usb-bind.sh \
    etc/systemd/system/fleur-usb.service \
    etc/systemd/system/fleur-adbd.service \
    etc/systemd/system/fleur-usb-bind.service ; do
    if [ -e "$MNT/$f" ]; then
        mkdir -p "$BASE/backup/$(dirname "$f")"
        cp -a "$MNT/$f" "$BASE/backup/$f"
        echo "backed up $f"
    fi
    mkdir -p "$MNT/$(dirname "$f")"
    cp "$BASE/rootfs/$f" "$MNT/$f"
    chmod 755 "$MNT/$f"
    echo "installed $f"
done

# Give the framebuffer login more time before it times out.
if [ -f "$MNT/etc/login.defs" ]; then
    cp -a "$MNT/etc/login.defs" "$BASE/backup/etc/login.defs"
    sed -i 's/^LOGIN_TIMEOUT[[:space:]]*60/LOGIN_TIMEOUT\t\t120/' "$MNT/etc/login.defs"
    echo "LOGIN_TIMEOUT now: $(grep '^LOGIN_TIMEOUT' "$MNT/etc/login.defs")"
fi

# Enable the new bind unit.
mkdir -p "$MNT/etc/systemd/system/multi-user.target.wants"
ln -sf /etc/systemd/system/fleur-usb-bind.service \
    "$MNT/etc/systemd/system/multi-user.target.wants/fleur-usb-bind.service"
echo "enabled fleur-usb-bind.service"

sync
umount "$MNT"
losetup -d "$LOS" 2>/dev/null || true
echo "DONE - rootfs updated; no boot partition was changed"
