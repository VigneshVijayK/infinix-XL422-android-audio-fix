#!/system/bin/sh
D=/data/adb/modules/infinix-hda-speaker

pkill -x hdapoke 2>/dev/null
sleep 1
setsid "$D/hdapoke" watch </dev/null >/dev/null 2>&1 &
sleep 1
echo "watch: $(ps -A -o PID,NAME | grep -w hdapoke)"

echo "== simulate a codec reset (pin IN, output amp muted)"
"$D/hdapoke" verb 0x1b 0x707 0x20 >/dev/null
"$D/hdapoke" verb 0x1b 0x300 0xB080 >/dev/null
sed -n "/^Node 0x1b /,/^  Pincap/p" /proc/asound/card0/codec#0 | grep -E "Amp-Out vals|Pin-ctls"

echo "== wait 4s"
sleep 4
sed -n "/^Node 0x1b /,/^  Pincap/p" /proc/asound/card0/codec#0 | grep -E "Amp-Out vals|Pin-ctls"
dmesg | grep infinix-hda | tail -3
