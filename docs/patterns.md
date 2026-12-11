# Attributes

[Home](index.md)

The directory is `/sys/bus/spi/drivers/respeaker-2mic/spi0.0`.

| Attribute | Access | Values |
| :--- | :--- | :--- |
| `pattern` | read, write | a name from `patterns` |
| `patterns` | read | `off solid pulse spin rainbow breathe heartbeat strobe comet bounce chase dual-spin wipe candle twinkle rainbow-spin gradient alternate level progress` |
| `pattern_color` | read, write | `RRGGBB`, `#RRGGBB` or `0xRRGGBB` |
| `pattern_color2` | read, write | the second colour of `gradient`, `alternate`, `level`, `progress` and `twinkle` |
| `pattern_brightness` | read, write | 0 to 255; scales the colours |
| `pattern_period_ms` | read, write | 300 to 20000 |
| `pattern_value` | read, write | 0 to 100, for `level` and `progress` |
| `pixel` | write | `<index> <RRGGBB>`, index 0 to 2; the pattern becomes `off` and the other LEDs keep their colour |

The engine renders the 3 LEDs as a ring of 3 pixels, each 40 ms. It writes to the SPI bus only when the frame changes.

## LED class devices

Each LED is a multicolor LED class device: `respeaker-2mic:rgb:led0` to `led2`. Write `multi_intensity` (`R G B`) and `brightness`. A write stops the pattern, as a `pixel` write does. LED triggers work.

## Module parameters

| Parameter | Default | Effect |
| :--- | :--- | :--- |
| `boot_animation` | 0 | 1 breathes the LEDs from probe until userspace sets a pattern |
| `boot_color` | `0x0040ff` | the default `pattern_color` |

`/etc/modprobe.d/respeaker-2mic.conf` sets `boot_animation=1 boot_color=0x001040`.

## Button

The input device "respeaker_button" sends `BTN_0`: value 1 on press, 0 on release. This is the event of the Mark 1 knob click.

## Boot stages

`respeaker-leds` sets a pattern from a shell. The systemd units call it:

| Stage | Pattern |
| :--- | :--- |
| module probe | `breathe` 001040 |
| `local-fs` to `multi-user` | `progress` 20 to 90 |
| up | `breathe` 00c040 |
| shutdown | `wipe` ffa000; the driver turns the LEDs off at power-off |

A boot stage changes the LEDs only while the pattern is `breathe` or `progress`. When an application has set another pattern, the stages leave it.
