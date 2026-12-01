#!/bin/sh
# Install the speaker-pin fix on a connected gbOS86 host (needs adb + root).
set -e
cd "$(dirname "$0")"

D=/data/adb/modules/infinix-hda-speaker

[ -x module/hdapoke ] || make

adb push module/hdapoke  /data/local/tmp/hdapoke  >/dev/null
adb push module/service.sh /data/local/tmp/service.sh >/dev/null
adb push module/module.prop /data/local/tmp/module.prop >/dev/null

adb shell "su -c '
set -e
mkdir -p $D
cp /data/local/tmp/hdapoke $D/hdapoke
cp /data/local/tmp/service.sh $D/service.sh
cp /data/local/tmp/module.prop $D/module.prop
chown -R 0:0 $D
chmod 755 $D/service.sh $D/hdapoke
chmod 644 $D/module.prop
sync
echo \"-- module installed\"
ls -l $D
echo \"-- apply now\"
$D/hdapoke apply
echo \"-- state\"
$D/hdapoke state
'"

echo
echo "Reboot once so KernelSU starts service.sh at boot."
echo
echo "Creating 4GB swap file if it doesn't exist..."
adb shell "su -c 'if [ ! -f /data/swapfile ]; then fallocate -l 4G /data/swapfile; chmod 600 /data/swapfile; mkswap /data/swapfile; fi; swapon /data/swapfile 2>/dev/null || true'"
