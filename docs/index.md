# ReSpeaker 2-Mic HAT driver
<!-- agent-hint
covers: the reading order of the pages and the hardware connections
source: driver/respeaker-2mic.c, overlays/respeaker-2mic-overlay.dts
generated: no
verify: python3 docs/check_examples.py
see: ../README.md
-->

Use this driver to control the LEDs, the button and the sound of a ReSpeaker 2-Mic Pi HAT from Linux.
The LED engine has 20 patterns for the 3 LEDs.

The [README](../README.md) tells you how to install the driver.
After the reboot, this command shows the colors of the 3 LEDs, LED 0 first:

```bash
cat /sys/bus/spi/drivers/respeaker-2mic/spi0.0/frame
```

| Page | What you get there |
| :--- | :--- |
| [Install](install.md) | What the scripts change, how to test the driver and how to remove it |
| [LEDs, button and boot](patterns.md) | Every sysfs file, pattern, module parameter and boot stage |
| [Audio](audio.md) | The mixer controls, the codec settings and the ALSA configuration |

## Hardware

| Part | Connection |
| :--- | :--- |
| WM8960 codec | I2C1 address 0x1a, I2S |
| 3 APA102 LEDs | SPI0 chip select 0, MOSI (GPIO10) and SCLK (GPIO11) |
| Button | GPIO17, active low |
| Speaker and headphone jack | The outputs of the codec |

The overlay disables `spidev0`.
Thus a program cannot open `/dev/spidev0.0` to drive the LEDs.
