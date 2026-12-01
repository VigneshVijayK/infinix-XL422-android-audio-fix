#!/system/bin/sh
MODDIR=${0%/*}

# Wait for the HDA codec to be probed (snd_hda_intel is built in, so this is
# usually there already by late_start service).
i=0
while [ "$i" -lt 120 ]; do
	[ -r /proc/asound/card0/codec#0 ] && break
	sleep 1
	i=$((i + 1))
done

# Only touch the machine this is meant for.
if ! grep -q 'Subsystem Id: 0x27820250' /proc/asound/card0/codec#0 2>/dev/null; then
	exit 0
fi

# If the driver already retasked pin 0x1b as the internal speaker (a newer
# kernel with the upstream ALC269 quirk, or gbOS HDA_PINS), leave it alone:
# the driver then owns the pin and must keep control of its mute switch.
if sed -n '/^Node 0x1b /,/^Node 0x1c /p' /proc/asound/card0/codec#0 2>/dev/null \
	| grep -q 'Pin Default 0x90170110'; then
	exit 0
fi

# Apply once, then keep it applied (the codec loses the pin state on resume).
exec "$MODDIR/hdapoke" watch
