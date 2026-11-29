#!/bin/sh
# One-shot Wi-Fi bring-up for fleur native Ubuntu (slot a).
# Run ONCE per boot: adb shell sh /usr/local/sbin/wifi-up.sh
exec >/var/tmp/wifi-up.log 2>&1
echo "wifi-up START $(date)"

/system/bin/insmod /var/tmp/wifi-fixed/exact-connfem.ko 2>&1
/system/bin/insmod /var/tmp/wifi-fixed/exact-wmt_drv.ko 2>&1
/system/bin/insmod /var/tmp/wifi-fixed/exact-wmt_chrdev_wifi.ko 2>&1
/system/bin/insmod /var/tmp/wifi-fixed/exact-wlan_drv_gen4m.ko 2>&1

mknod /dev/wmtdetect c 154 0 2>/dev/null
mknod /dev/wmtWifi c 474 0 2>/dev/null
chmod 666 /dev/wmtdetect /dev/wmtWifi 2>/dev/null

LD_LIBRARY_PATH=/var/tmp/stock/lib64 timeout 10 \
  /var/tmp/stock/bin/linker64 /var/tmp/stock/bin/wmt_loader >/dev/null 2>&1

MAJ=$(grep mtk_stp_wmt /proc/devices | awk '{print $1}')
mknod /dev/stpwmt c $MAJ 0 2>/dev/null
chmod 666 /dev/stpwmt 2>/dev/null

pkill -9 mtdaemon4 2>/dev/null
setsid /var/tmp/mtdaemon4 -m 3 -p /lib/firmware > /var/tmp/mtdaemon4.log 2>&1 &
sleep 14

echo 1 > /dev/wmtWifi 2>/dev/null
echo "func-on sent"
sleep 35

/var/tmp/ifup wlan0 up 2>&1
echo "=== wlan0 ==="
ls -l /sys/class/net/wlan0 2>&1
cat /sys/class/net/wlan0/flags 2>&1
cat /sys/class/net/wlan0/address 2>&1
echo "wifi-up DONE $(date)"
