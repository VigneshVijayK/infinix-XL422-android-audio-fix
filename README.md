# Infinix INBOOK X3 Slim (XL422) — internal speaker fix for Aluminium OS (Googlebook OS / gbOS86)

This is the fix for the **Aluminium OS** build of Android for Googlebook
laptops — also known as **Googlebook OS / gbOS86** — on the Infinix INBOOK X3
Slim (XL422). It does not apply to a Linux install on the same laptop; that
side is covered by [infinix-XL422-linux-audio-fix](https://github.com/VigneshVijayK/infinix-XL422-linux-audio-fix).

The internal speakers stay silent on this laptop because the BIOS declares the
wrong HDA pin as the speaker:

```
$ cat /proc/asound/card0/codec#0 | sed -n '/^Node 0x1b /,/^Node 0x1c /p'
Node 0x1b [Pin Complex] ...
  Pin Default 0x411111f0: [N/A] Speaker at Ext Rear
    Misc = NO_PRESENCE                    <- the speakers are wired here
  Pin-ctls: 0x20: IN
```

Pin `0x1b` (where the speakers are wired) is marked "no physical connection",
and pin `0x14` (nothing attached) is declared as the internal speaker, so the
driver drives a pin that isn't connected to anything.

Linux fixes this with the upstream ALC269 quirk
`ALC269VB_FIXUP_INFINIX_INBOOK_X3_SLIM` (SSID `2782:0250`), which retasks the
pins. See [infinix-XL422-linux-audio-fix](https://github.com/VigneshVijayK/infinix-XL422-linux-audio-fix)
for the Linux side.

This repository is the same fix for **Aluminium OS (Googlebook OS / gbOS86)**
on the host, where the usual methods are not available.

## Why the usual fixes don't work on Aluminium OS (gbOS86)

This machine runs the Aluminium OS kernel `#64` (`6.18.21-gbos-whl`, 2026-11-23),
which is built without the HD-audio reconfiguration interfaces:

```
# CONFIG_SND_HDA_HWDEP is not set
# CONFIG_SND_HDA_RECONFIG is not set
# CONFIG_SND_HDA_PATCH_LOADER is not set
```

and `snd_hda_intel` is built in. Consequences:

| approach | why it fails here |
|---|---|
| `HDA_PINS` in `gbos.cfg` | needs `/sys/class/sound/hwC0D0` (`SND_HDA_HWDEP`) |
| `hda-jack-retask.fw` + `options snd-hda-intel patch=...` | needs `SND_HDA_PATCH_LOADER`; also a built-in module cannot take `modprobe.d` options |
| `hda-verb` | needs `/dev/snd/hwC0D0` (same `HWDEP`) |
| KernelSU file-overlay module | cannot add a compile-time driver option or a missing device node |

The Aluminium OS project (gbOS86) added the quirk in commit *"HDA_PINS in gbos.cfg: HD-audio pin
overrides; Infinix INBOOK X3 Slim quirk"* (2026-11-25), but that is newer than
this kernel. Updating the kernel is the clean permanent fix; this module makes
the current kernel work.

## How this works

The HDA controller still exposes its **Immediate Command** registers in PCI
BAR0 (`/sys/bus/pci/devices/0000:00:1f.3/resource0`). Root can `mmap` them and
issue codec verbs directly, without `hwdep`:

```
$ hdapoke probe
GET_PARAM nid0 param0 rc=0 val=0x10ec0269      # Realtek ALC269VB
```

The module then rewrites the topology exactly like the Linux quirk does:

| verb | effect |
|---|---|
| `SET_PIN_WIDGET_CONTROL 0x1b 0x40` | enable pin `0x1b` as output |
| `SET_CONNECT_SEL 0x1b 1` | feed it from mixer `0x0d` (Speaker DAC `0x03`) |
| `SET_AMP_GAIN_MUTE 0x1b 0xb000` | unmute both channels of its output amp |
| `SET_AMP_GAIN_MUTE 0x0d 0x7000` | unmute mixer input 0 (from DAC `0x03`) |

`0x0d` is the same mixer the driver already uses for pin `0x14`, so the speaker
DAC (`0x03`, which owns *Speaker Playback Volume*) drives both pins, and the
volume slider keeps working.

Result in the codec dump:

```
Node 0x1b ... Pin-ctls: 0x40: OUT
  Amp-Out vals:  [0x00 0x00]
  Connection: 2
     0x0c 0x0d*
```

Verified by ear on the machine: 1 kHz and 440 Hz test tones come out of the
internal speakers.

### Two gotchas worth knowing

* `GET_CONNECT_SEL` returns `0` for **every** pin on this codec, even when the
  connection list shows `0x0d*` selected. The `*` in `/proc/asound/card0/codec#0`
  is the truthful source.
* `SET_AMP_GAIN_MUTE` silently ignores a write that does not set
  `AC_AMP_SET_LEFT (1<<13)` or `AC_AMP_SET_RIGHT (1<<12)`. `0x8000` does
  nothing; an output amp needs `0xb000`, an input amp `0x7000`.

## Install (KernelSU)

Requires KernelSU (or a compatible root) on the host. The module runs as root
and needs no app, overlay or SELinux change (the Aluminium OS kernel is permissive).

1. Download `infinix-hda-speaker-v1.0.zip` from
   [Releases](../../releases) and install it with the KernelSU app
   (Modules → Install from storage), **or**:

   ```sh
   git clone https://github.com/VigneshVijayK/infinix-XL422-android-audio-fix
   cd infinix-XL422-android-audio-fix
   make                 # builds module/hdapoke (static x86_64) and tone
   ./install.sh         # needs adb + root on the host
   ```

2. Reboot once so KernelSU starts `service.sh` at `late_start`.

`service.sh` waits for the codec, checks the subsystem ID is `2782:0250`, and
runs `hdapoke watch`, which:

* applies the verbs at boot,
* re-applies them within 2 s if the codec is reset (suspend/resume),
* mutes the speakers while headphones are plugged in (pin sense on `0x21`),
* does nothing at all if the driver already retasked `0x1b` (a newer kernel or
  gbOS `HDA_PINS`), so future kernels keep control of their own mute switch.

### Swap file (optional)

The `post-fs-data.sh` in the module sets up a 4 GB swap file on `/data/swapfile`
to reduce lowmemorykiller kills (this laptop has no swap by default). The swap
file is created automatically by `install.sh`, or manually with:

```sh
fallocate -l 4G /data/swapfile
chmod 600 /data/swapfile
mkswap /data/swapfile
swapon /data/swapfile
```

The swap is activated at boot by `post-fs-data.sh`.

### Uninstall

Remove the module in the KernelSU app and reboot. Sound returns to the broken
state; nothing else is modified.

## Manual use

```
hdapoke probe          # read codec vendor/device id
hdapoke state          # pin 0x1b config/ctl/amp + mixer + DAC
hdapoke apply          # retask the pin now
hdapoke watch          # apply and keep it applied
hdapoke verb NID VERB PARAM
tone [seconds] [hz]    # play a test tone to /dev/snd/pcmC0D0p
```

## Compatibility

* Tested on: Infinix INBOOK X3 Slim (XL422), Realtek ALC269VB, SSID
  `2782:0250`, gbOS86 kernel `6.18.21-gbos-whl #64`.
* Harmless on other machines: `service.sh` exits unless the codec reports
  `Subsystem Id: 0x27820250`.
* On kernels that already contain the upstream quirk (or with gbOS86
  `HDA_PINS` active) the module steps aside and does nothing.

## License

MIT — see [LICENSE](LICENSE).
