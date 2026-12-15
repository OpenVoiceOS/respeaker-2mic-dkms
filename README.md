# respeaker-2mic-dkms

A Linux 6.12 driver for the Seeed ReSpeaker 2-Mic Pi HAT on a Raspberry Pi, packaged for DKMS. It gives the 3 APA102 RGB LEDs a kernel pattern engine, the button an input device, and the WM8960 codec a driver with fixed routing and only two controls, `Master` and `Capture`.

```bash
sudo ./install.sh
sudo reboot
D=$(dirname /sys/bus/spi/drivers/respeaker-2mic/*/pattern)
echo 00c0c0 > $D/pattern_color
echo spin > $D/pattern
```

The pattern files and pattern names are the same as in `leds-sj201`, `aiy-patterns` and `mark1-faceplate`, so the same OVOS code drives a Mark II ring, an AIY button, a Mark 1 face and this HAT.

## Parts

| Part | Function |
| :--- | :--- |
| `respeaker-2mic` module | The APA102 LEDs on SPI0: 3 multicolor LED class devices, the pattern engine, the boot stages and the shutdown |
| `respeaker-2mic-audio` module | The WM8960 codec with fixed routing and two user controls, `Master` and `Capture` |
| `respeaker-2mic` overlay | The sound card, the LEDs, and the button on GPIO17 as `gpio-keys` (`KEY_VOICECOMMAND`); it replaces `wm8960-soundcard` |
| `/etc/asound.conf` | Makes the codec the default card, with `dmix`, `dsnoop` and a `plug` for any rate |
| `respeaker-stage@.service` | Writes each boot stage to the `stage` attribute; the module draws it |
| `respeaker-stage-ready.service` | Writes the final stage `ready` after `multi-user.target` |

## Documentation

See [docs/index.md](docs/index.md).

## License

- The kernel module and the overlay: MIT or GPL-2.0 (`Dual MIT/GPL`), at your choice.
- The scripts, the systemd units, the udev rules and the ALSA configuration: MIT.

The licence texts are in [LICENSES](LICENSES).
