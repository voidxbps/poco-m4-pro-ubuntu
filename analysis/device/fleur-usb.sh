#!/bin/sh
# configfs + functionfs setup only; UDC binding is done by fleur-usb-bind.sh
# after adbd has opened the functionfs endpoint (as in the reference port).
exec >/var/log/fleur-usb.log 2>&1
echo "START $(date)"
C=/config/usb_gadget/g1
echo "UDCs: $(ls /sys/class/udc 2>&1)"
mount -t configfs none /config 2>/dev/null
mkdir -p $C/strings/0x409 $C/configs/b.1/strings/0x409 $C/functions/ffs.adb
echo 0 > $C/bDeviceClass
echo 0 > $C/bDeviceSubClass
echo 0 > $C/bDeviceProtocol
echo 0x40 > $C/bMaxPacketSize0
echo 0x0223 > $C/bcdDevice
echo 0x0200 > $C/bcdUSB
echo 0x22d9 > $C/idVendor
echo 0x2765 > $C/idProduct
echo FMIZIRT4YP5TTORG > $C/strings/0x409/serialnumber
echo xiaomi > $C/strings/0x409/manufacturer
echo 'Redmi Note 11S/Poco M4 Pro' > $C/strings/0x409/product
echo 1 > $C/os_desc/b_vendor_code
echo MSFT100 > $C/os_desc/qw_sign
ln -sf $C/configs/b.1 $C/os_desc/b.1
echo 1 > $C/os_desc/use
mkdir -p /dev/usb-ffs/adb
mount -t functionfs adb /dev/usb-ffs/adb -o rmode=0770,fmode=0660,uid=2000,gid=2000,no_disconnect=1 2>&1
echo "ffs=$?"
echo adb > /sys/class/android_usb/android0/f_ffs/aliases 2>/dev/null
echo mtp_adb > $C/configs/b.1/strings/0x409/configuration
echo 500 > $C/configs/b.1/MaxPower
echo 0x80 > $C/configs/b.1/bmAttributes
ln -sf $C/functions/ffs.adb $C/configs/b.1/f1
echo 1 > /sys/module/musb_hdrc/parameters/kernel_init_done 2>&1
echo 0 > /sys/devices/platform/mt_usb/saving 2>&1
echo DONE
