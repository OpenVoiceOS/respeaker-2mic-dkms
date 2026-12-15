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
| `stage` | read, write | a boot stage, see below; reads the last stage that the driver processed, or `none`. The driver ignores a stage that does not come after that stage |
| `pixel` | read, write | write `<index> <RRGGBB>`, index 0 to 2; the pattern becomes `off` and the other LEDs keep their colour. A read returns the frame, as `frame` does |
| `frame` | read | 3 values `RRGGBB`, separated by spaces, LED 0 first: the colours that the driver last sent to the 3 LEDs without an SPI error, after the brightness scale |

`pixel` and `frame` change only after the SPI transfer succeeds. After a failed transfer, they keep the colours of the last frame that was sent. An animated pattern sends the frame again at its next step; a static pattern sends it at its next change. The LED class devices store the new brightness before the transfer, so they can read a value that the LEDs do not show.

The engine renders the 3 LEDs as a ring of 3 pixels, each 40 ms. It writes to the SPI bus only when the frame changes.

## LED class devices

Each LED is a multicolor LED class device: `respeaker-2mic:rgb:led0` to `led2`. Write `multi_intensity` (`R G B`) and `brightness`. A write stops the pattern, as a `pixel` write does. LED triggers work.

## Module parameters

| Parameter | Default | Effect |
| :--- | :--- | :--- |
| `boot_animation` | 1 | breathes the LEDs from probe until userspace sets a pattern |
| `boot_color` | `0x001040` | the default `pattern_color` |

## Button

The input device "respeaker_button" sends `KEY_VOICECOMMAND` (582): value 1 on press, 0 on release. The board presets of `ovos-PHAL-plugin-hotkeys` map this key to listen. The plugin `ovos-PHAL-plugin-dkms-patterns` does not read buttons.

## Boot and shutdown

The module breathes the LEDs in `boot_color` from probe, and turns them off in its shutdown callback. The 5 V supply of the HAT stays on after the Pi halts, so dark LEDs show that the Pi is off.

The attribute `stage` takes a boot stage, and the module renders it:

| Stage | Pattern |
| :--- | :--- |
| `local-fs` | `progress` 20, 0040ff |
| `sysinit` | `progress` 40, 0040ff |
| `basic` | `progress` 55, 0040ff |
| `network-online` | `progress` 75, 00c0c0 |
| `multi-user` | `progress` 90, 00c0c0 |
| `ready` | `breathe` 00c040 |

A stage that does not come after the last processed stage changes nothing. After `ready`, a late `basic` is ignored and `stage` still reads `ready`. A stage that the driver processes changes `stage` always, and it changes the LEDs only while the pattern is `breathe` or `progress`. When an application has set another pattern, a late stage leaves it.

The template unit `respeaker-stage@.service` writes its instance name to `stage`. Each target wants its instance. The standalone unit `respeaker-stage-ready.service` writes `ready` after `multi-user.target` and the `multi-user` stage. `/etc/modules-load.d/respeaker-2mic.conf` loads the module before `sysinit.target`, so that the first stages find the attribute.

## Integration

The unit `respeaker-stage-ready.service` depends only on the OS. A systemd drop-in `respeaker-stage-ready.service.d/*.conf` can delay `ready`, for example until a voice assistant is up. Without a drop-in, the signal of the OS applies.

```ini
# /etc/systemd/system/respeaker-stage-ready.service.d/wait.conf
[Service]
ExecStartPre=/usr/local/bin/wait-for-assistant
```
