#!/system/bin/sh
D=/data/adb/modules/infinix-hda-speaker

echo "== stop manual watcher"
pkill -x hdapoke 2>/dev/null
sleep 1

echo "== run the module's own service.sh"
setsid sh "$D/service.sh" </dev/null >/dev/null 2>&1 &
sleep 2
echo "running: $(ps -A -o PID,NAME | grep -w hdapoke)"

echo "== simulate reset again"
"$D/hdapoke" verb 0x1b 0x707 0x20 >/dev/null
"$D/hdapoke" verb 0x1b 0x300 0xB080 >/dev/null
sleep 4
sed -n "/^Node 0x1b /,/^Node 0x1c /p" /proc/asound/card0/codec#0 | grep -E "Amp-Out vals|Pin-ctls|^     0x"
dmesg | grep infinix-hda | tail -2
