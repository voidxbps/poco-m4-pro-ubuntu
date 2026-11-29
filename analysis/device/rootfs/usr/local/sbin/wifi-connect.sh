#!/bin/sh
# Connect fleur native Ubuntu to a Wi-Fi network.
# Usage: adb shell sh /usr/local/sbin/wifi-connect.sh [ssid] [psk]
# Default network is configured in /var/tmp/wpa.conf.
exec >/var/tmp/wifi-connect.log 2>&1
# Credentials must be supplied at runtime: wifi-connect.sh <ssid> <psk>
# or via the FLEUR_WIFI_SSID / FLEUR_WIFI_PSK environment variables.
SSID="${1:-${FLEUR_WIFI_SSID:-}}"
PSK="${2:-${FLEUR_WIFI_PSK:-}}"
if [ -z "$SSID" ] || [ -z "$PSK" ]; then
    echo "usage: $0 <ssid> <psk>  (or set FLEUR_WIFI_SSID / FLEUR_WIFI_PSK)"
    exit 2
fi
echo "wifi-connect START $(date) ssid=[$SSID]"

if [ ! -e /sys/class/net/wlan0 ]; then
    echo "no wlan0 — running wifi-up.sh"
    sh /usr/local/sbin/wifi-up.sh
    sleep 3
fi

mkdir -p /var/run/wpa_supplicant
cat > /var/tmp/wpa.conf <<CFG
ctrl_interface=/var/run/wpa_supplicant
update_config=1
network={
    ssid="$SSID"
    psk="$PSK"
    key_mgmt=WPA-PSK
}
CFG

pkill -9 wpa_supplicant 2>/dev/null
/var/tmp/wpa_supplicant -i wlan0 -D nl80211 -c /var/tmp/wpa.conf -f /var/tmp/wpa.log -B
echo "wpa started rc=$?"
sleep 15
tail -6 /var/tmp/wpa.log

pkill -9 udhcpc 2>/dev/null
rm -f /var/tmp/udhcpc.log
timeout 30 /var/tmp/busybox udhcpc -i wlan0 -n -q -s /var/tmp/udhcpc.script
echo "udhcpc rc=$?"

printf 'nameserver 8.8.8.8\nnameserver 1.1.1.1\n' > /etc/resolv.conf
/var/tmp/busybox ifconfig wlan0
/var/tmp/busybox route -n
echo "wifi-connect DONE $(date)"
