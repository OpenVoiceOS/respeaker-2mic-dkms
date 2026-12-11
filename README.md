# respeaker-2mic-dkms

A Linux 6.12 driver for the Seeed ReSpeaker 2-Mic Pi HAT on a Raspberry Pi, packaged for DKMS. It gives the 3 APA102 RGB LEDs a kernel pattern engine, the button an input device, and the WM8960 codec fixed mixer settings and an ALSA default.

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
| `respeaker-2mic` module | The APA102 LEDs on SPI0: 3 multicolor LED class devices and the pattern engine |
| `respeaker-2mic` overlay | Binds the LEDs to the module, and the button on GPIO17 to `gpio-keys` (`BTN_0`) |
| `respeaker-2mic-audio` | Sets the mixer when the `wm8960soundcard` card appears |
| `/etc/asound.conf` | Makes the codec the default card, with one `Master` volume, one `Mic` gain, `dmix`, `dsnoop` and a `plug` for any rate |
| systemd units | Show the boot progress, the "up" state and the shutdown on the LEDs |

## Documentation

See [docs/index.md](docs/index.md).

## License

- The kernel module and the overlay: MIT or GPL-2.0 (`Dual MIT/GPL`), at your choice.
- The scripts, the systemd units, the udev rules and the ALSA configuration: MIT.

The licence texts are in [LICENSES](LICENSES).
