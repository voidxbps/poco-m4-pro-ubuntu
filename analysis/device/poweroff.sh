#!/bin/sh
# Power off the device. Works like the reboot-bootloader trigger.
# From Ubuntu (slot a):  adb shell 'echo 1 > /var/tmp/poweroff'
#   or directly:         adb shell sh /data/poweroff.sh
# The root-command loop (rootcmd.sh) executes /var/tmp/rootcmd as root once/sec.
if [ -w /var/tmp/rootcmd ]; then
  echo "rm -f /var/tmp/rootcmd; poweroff" > /var/tmp/rootcmd
  echo "poweroff trigger sent"
else
  echo "poweroff" > /var/tmp/poweroff
  echo "poweroff trigger dropped"
fi
