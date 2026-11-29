#!/bin/sh
# Assemble the USB ADB gadget from configfs. Port of the reference
# rootfs-overlay/etc/local.d/00-usb.start + 05-udc.start.
exec >/var/log/fleur-usb.log 2>&1
echo "START $(date)"
echo 1 > /sys/module/musb_hdrc/parameters/kernel_init_done 2>&1
echo "kid=$?"
echo 0 > /sys/devices/platform/mt_usb/saving 2>&1

mount -t configfs none /config 2>/dev/null
mkdir -p /config/usb_gadget/g1/strings/0x409
mkdir -p /config/usb_gadget/g1/configs/b.1/strings/0x409
mkdir -p /config/usb_gadget/g1/functions/ffs.adb
echo 0 > /config/usb_gadget/g1/bDeviceClass
echo 0 > /config/usb_gadget/g1/bDeviceSubClass
echo 0 > /config/usb_gadget/g1/bDeviceProtocol
echo 0x0223 > /config/usb_gadget/g1/bcdDevice
echo 0x0200 > /config/usb_gadget/g1/bcdUSB
echo FMIZIRT4YP5TTORG > /config/usb_gadget/g1/strings/0x409/serialnumber
echo xiaomi > /config/usb_gadget/g1/strings/0x409/manufacturer
echo fleur > /config/usb_gadget/g1/strings/0x409/product
echo 1 > /config/usb_gadget/g1/os_desc/b_vendor_code
echo MSFT100 > /config/usb_gadget/g1/os_desc/qw_sign
ln -sf /config/usb_gadget/g1/configs/b.1 /config/usb_gadget/g1/os_desc/b.1
echo 1 > /config/usb_gadget/g1/os_desc/use

mkdir -p /dev/usb-ffs/adb
mount -t functionfs adb /dev/usb-ffs/adb -o rmode=0770,fmode=0660,uid=2000,gid=2000,no_disconnect=1
echo "ffs=$?"
echo adb > /config/usb_gadget/g1/configs/b.1/strings/0x409/configuration
echo 0x18d1 > /config/usb_gadget/g1/idVendor
echo 0xd001 > /config/usb_gadget/g1/idProduct
ln -sf /config/usb_gadget/g1/functions/ffs.adb /config/usb_gadget/g1/configs/b.1/f1

# Delay the UDC bind, as in the proven 05-udc.start
sleep 8
echo 1 > /sys/devices/platform/mt_usb/musb-hdrc/cmode 2>/dev/null
echo musb-hdrc > /config/usb_gadget/g1/UDC 2>/dev/null
echo "UDC=$(cat /config/usb_gadget/g1/UDC 2>&1)"
echo DONE
