# respeaker-2mic-dkms
<!-- agent-hint
covers: what the driver package does, install, one LED example, use with OpenVoiceOS
source: driver/respeaker-2mic.c, driver/respeaker-2mic-audio.c, overlays/respeaker-2mic-overlay.dts, install.sh
generated: no
verify: python3 docs/check_examples.py
see: docs/index.md
-->

This package is a Linux kernel driver for the Seeed ReSpeaker 2-Mic Pi HAT on a Raspberry Pi.
DKMS builds it.
It gives the 3 APA102 RGB LEDs a pattern engine and the button an input device.
It gives the WM8960 codec a driver with fixed routing and two mixer controls, `Master` and `Capture`.

## Install

The install script is for Raspberry Pi OS: it uses `apt-get` and `/boot/firmware/config.txt`.
Install from a clone of this repository:

```bash
git clone https://github.com/OpenVoiceOS/respeaker-2mic-dkms
cd respeaker-2mic-dkms
sudo apt-get install "linux-headers-$(uname -r)"
sudo ./install.sh
sudo reboot
```

[Install](docs/install.md) lists the changes that the script makes to the system.

## Quickstart

Your user must be in the group `gpio`.
These commands make the 3 LEDs spin:

```bash
D=/sys/bus/spi/drivers/respeaker-2mic/spi0.0
echo 00c0c0 > $D/pattern_color
echo spin > $D/pattern
cat $D/pattern          # spin
cat $D/pattern_color    # 00c0c0
```

## Use with OpenVoiceOS

**Button.** The button sends `KEY_VOICECOMMAND`.
The `respeaker` preset of [ovos-PHAL-plugin-hotkeys](https://github.com/OpenVoiceOS/ovos-PHAL-plugin-hotkeys) maps this key to `ovos.mic.listen`.
The presets are in a prerelease of the plugin only, so the install command allows prereleases:

```bash
uv pip install --prerelease=allow ovos-PHAL-plugin-hotkeys
```

Run it in the environment that runs PHAL. The user that runs PHAL must be able to read the input devices.

Add this to `mycroft.conf`:

```json
{
  "PHAL": {
    "ovos-PHAL-plugin-hotkeys": {
      "board": "respeaker"
    }
  }
}
```

**Volume.** [ovos-PHAL-plugin-alsa](https://github.com/OpenVoiceOS/ovos-PHAL-plugin-alsa) takes the first mixer control of the default card.
It cannot mute this card, because the card has no playback switch.
[Audio](docs/audio.md) has the details.

**LEDs.** The PHAL plugin [ovos-PHAL-plugin-dkms-patterns](https://github.com/OpenVoiceOS/ovos-PHAL-plugin-dkms-patterns) is written to show the listener states on these LEDs.
It has no PyPI release.

The pattern files and pattern names are the same as in these drivers:
`leds-sj201` ([mycroft-sj201-dkms](https://github.com/OpenVoiceOS/mycroft-sj201-dkms)),
`aiy-patterns` ([aiy-bonnet-dkms](https://github.com/OpenVoiceOS/aiy-bonnet-dkms)) and
`mark1-faceplate` ([mycroft-mark1-dkms](https://github.com/OpenVoiceOS/mycroft-mark1-dkms)).

## Parts

| Part | Function |
| :--- | :--- |
| `respeaker-2mic` module | The APA102 LEDs on SPI0: 3 multicolor LED class devices, the pattern engine, the boot stages and the shutdown |
| `respeaker-2mic-audio` module | The WM8960 codec with fixed routing and the mixer controls `Master` and `Capture` |
| `respeaker-2mic` overlay | The sound card, the LEDs and the button on GPIO17 as `gpio-keys`. It takes the place of `wm8960-soundcard` |
| `/etc/asound.conf` | Makes the codec the default card, with `dmix`, `dsnoop` and a `plug` that converts formats |
| `respeaker-stage@.service` | Writes a boot stage to the `stage` file. The module draws it |
| `respeaker-stage-ready.service` | Writes the last stage, `ready`, after `multi-user.target` |

## Documentation

| Page | What you get there |
| :--- | :--- |
| [Install](docs/install.md) | What the scripts change, how to test the driver and how to remove it |
| [LEDs, button and boot](docs/patterns.md) | Every sysfs file, pattern, module parameter and boot stage |
| [Audio](docs/audio.md) | The mixer controls, the codec settings and the ALSA configuration |
| [OpenVoiceOS manual: i2c sound](https://openvoiceos.github.io/beta-technical-manual/i2c-sound/) | How OpenVoiceOS detects and sets up a sound HAT |

## License

- The kernel modules and the overlay: MIT or GPL-2.0-only (`Dual MIT/GPL`), at your choice.
- The scripts, the systemd units, the udev rules and the ALSA configuration: MIT.

The license texts are in [LICENSES](LICENSES).
