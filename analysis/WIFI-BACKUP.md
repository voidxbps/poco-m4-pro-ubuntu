# Wi-Fi backup (2026-12-01)

Before moving to a different kernel/GPU path, the full working Wi‑Fi stack
was snapshotted on the device and copied off it:

- **On device:** `/data/backups/wifi-20261201.tar.gz` (2.7 MiB)
- **Off device:** `/tmp/opencode/wifi-20261201.tar.gz` (private; contains the
  saved WPA passphrase — do not commit it to this public repo)

Contents:
- `etc/` — `/etc/fleur/wifi.conf`, `/etc/fleur/wpa.conf`,
  `/etc/systemd/system/fleur-wifi.service`
- `scripts/` — `wifi-up.sh`, `wifi-connect.sh`, `wifi-boot.sh`, `mtdaemon*`
- `modules/` — the exact vendor `wmt_drv.ko`, `wmt_chrdev_wifi.ko`,
  `wlan_drv_gen4m.ko` (plus the patched builds used during development)
- `firmware/` — `WMT.cfg`, `WMT_SOC.cfg`, `soc2_2_ram_*_2_1_hdr.bin`,
  `soc2_2_ram_*_2a_1_hdr.bin`, `wifi.cfg`, `wifi_sigma.cfg`,
  `txpowerctrl.cfg`
- `manifest.txt` — kernel release (`4.14.186-perf-g53519c057ebf`), loaded
  modules, `ip addr`, and relevant dmesg lines

## Restore recipe

The vendor Wi‑Fi modules are built against this exact kernel vermagic, so a
kernel swap will break them. To restore Wi‑Fi, boot the original
`g53519c057ebf` kernel and then:

```sh
tar xzf /data/backups/wifi-20261201.tar.gz -C /
cp /wifi-20261201/firmware/* /lib/firmware/
cp /wifi-20261201/modules/*.ko /var/tmp/wifi-test/
cp /wifi-20261201/scripts/wifi-*.sh /usr/local/sbin/
cp /wifi-20261201/scripts/mtdaemon* /usr/local/sbin/
cp /wifi-20261201/etc/fleur/* /etc/fleur/
cp /wifi-20261201/etc/fleur-wifi.service /etc/systemd/system/
chmod 755 /usr/local/sbin/wifi-*.sh /usr/local/sbin/mtdaemon*
systemctl daemon-reload
systemctl enable --now fleur-wifi.service
```

Then verify:

```sh
lsmod | grep -E 'wlan_drv_gen4m|wmt_chrdev_wifi|wmt_drv|connfem'
ip addr show wlan0 | grep 'inet '
```

Reference for how the bring-up works: `analysis/WIFI-RESEARCH.md`.
