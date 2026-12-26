# LEDs, button and boot
<!-- agent-hint
covers: sysfs files, patterns, LED class devices, module parameters, button and boot stages
source: driver/respeaker-2mic.c, overlays/respeaker-2mic-overlay.dts, systemd/
generated: no
verify: python3 docs/check_examples.py
see: install.md
-->

This page tells you how to control the LEDs, how to read the button and what the LEDs show at boot.

```bash
D=/sys/bus/spi/drivers/respeaker-2mic/spi0.0
echo '#ff8000' > $D/pattern_color
echo 50 > $D/pattern_value
echo level > $D/pattern        # LED 0 and LED 1 show the color
```

## Files

The directory is `/sys/bus/spi/drivers/respeaker-2mic/spi0.0`.
The [udev rule](install.md#file-access) sets which files the group `gpio` can write.

| File | Access | Values | Value at load |
| :--- | :--- | :--- | :--- |
| `pattern` | read, write | a name from `patterns` | `breathe`, or `off` with `boot_animation=0` |
| `patterns` | read | the pattern names, separated by spaces | |
| `pattern_color` | read, write | `RRGGBB`, `#RRGGBB` or `0xRRGGBB` | `001040` |
| `pattern_color2` | read, write | the same forms | `000000` |
| `pattern_brightness` | read, write | 0 to 255, scales every color | `255` |
| `pattern_period_ms` | read, write | 300 to 20000 | `3000` |
| `pattern_value` | read, write | 0 to 100, for `level` and `progress` | `0` |
| `pixel` | read, write | write `<index> <color>`: index 0 to 2, color in the forms of `pattern_color` | |
| `stage` | read, write | a [boot stage](#boot-and-shutdown) | `none` |
| `frame` | read | 3 values `RRGGBB`, LED 0 first | |

A write of a value that is not in this table fails with an error.
A [boot stage](#boot-and-shutdown) can change the two colors, the period and the value.

## Patterns

A period is the time in `pattern_period_ms`.
`color` is `pattern_color` and `color2` is `pattern_color2`.

| Pattern | Colors | Animated | What the 3 LEDs do |
| :--- | :--- | :--- | :--- |
| `off` | none | no | All dark |
| `solid` | color | no | All show the color |
| `pulse` | color | yes | All get brighter and dimmer one time each period and do not go dark |
| `spin` | color | yes | A bright LED with a dim tail goes around one time each period |
| `rainbow` | own | yes | Three hues turn through the color wheel one time each period |
| `breathe` | color | yes | All fade from dark to full and back one time each period |
| `heartbeat` | color | yes | Two flashes each period, the second one weaker |
| `strobe` | color | yes | One flash of 80 ms each period |
| `comet` | color | yes | As `spin`, with a brighter tail |
| `bounce` | color | yes | One LED goes 0, 1, 2, 1 each period |
| `chase` | color | yes | One LED goes around 4 times each period |
| `dual-spin` | color | yes | As `spin`, at two times the speed |
| `wipe` | color | yes | The LEDs come on one by one, then go off one by one |
| `candle` | color | yes | Each LED flickers at random |
| `twinkle` | color, color2 | yes | Each LED fades from color2 to color and back at random times |
| `rainbow-spin` | own | yes | Three fixed hues go around one time each period |
| `gradient` | color, color2 | yes | A blend of the two colors goes around one time each period |
| `alternate` | color, color2 | yes | LEDs 0 and 2 show one color and LED 1 shows the other. They swap each half period |
| `level` | color, color2 | no | The lit LEDs show color, the other LEDs show color2 |
| `progress` | color, color2 | yes | As `level`, and the next LED fades between color2 and color |

For `level` and `progress`, `pattern_value` sets the number of lit LEDs:

| `pattern_value` | Lit LEDs |
| :--- | :--- |
| 0 to 16 | 0 |
| 17 to 49 | 1 |
| 50 to 83 | 2 |
| 84 to 100 | 3 |

## When the driver sends a frame

For an animated pattern, the driver renders a frame each 40 ms.
It sends the frame to the LEDs when the colors, before the brightness scale, differ from the last frame.
With the pattern `off`, a write to `pattern_brightness` sends the frame again.

With a different pattern, a write to `pattern_brightness` does not reach the LEDs while the colors stay the same.
This applies, for example, to `solid`, `level` and `progress` with 3 lit LEDs.
To apply the brightness, write `off` and then write the pattern again.

A write to `pixel` sets the pattern to `off`, and the other LEDs keep their color.
A read of `pixel` returns the same text as `frame`.
`frame` gives the last frame that the driver sent without an SPI error, scaled by the `pattern_brightness` at the time of the read.

## LED class devices

Each LED is also a multicolor LED class device: `respeaker-2mic:rgb:led0` to `led2`.
`multi_intensity` holds `R G B`, and `brightness` is 0 to 255.
A write stops the pattern, as a `pixel` write does.
`pattern_brightness` scales these writes too.
The values of `multi_intensity` are 255 at load, so a write to `brightness` alone gives white.
The pattern engine does not update these two files. Read `frame` to see the colors.

## Module parameters

| Parameter | Default | Effect |
| :--- | :--- | :--- |
| `boot_animation` | `1` | The LEDs breathe from module load until a boot stage or a program sets a different pattern |
| `boot_color` | `0x001040` | The first value of `pattern_color` |

The parameters apply when the module loads.
To set them, add an `options` line in a file in `/etc/modprobe.d/`:

```text
options respeaker_2mic boot_animation=0
```

Do not name that file `respeaker-2mic.conf`: the install and remove scripts delete a file of that name that contains `boot_animation`.
With `boot_animation=0`, the boot stages do not change the LEDs.

## Button

The input device `respeaker_button` sends `KEY_VOICECOMMAND` (582): value 1 on press, 0 on release.
The overlay sets a debounce time of 20 ms.
The [README](../README.md#use-with-openvoiceos) describes the button with OpenVoiceOS.

## Boot and shutdown

The module breathes the LEDs in `boot_color` when it loads.
It turns them off at shutdown and when the driver unbinds.

The file `stage` takes a boot stage, and the module draws it:

| Stage | Pattern | `pattern_value` | `pattern_color` | `pattern_color2` | `pattern_period_ms` |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `local-fs` | `progress` | 20 | `0040ff` | `000008` | 1500 |
| `sysinit` | `progress` | 40 | `0040ff` | `000008` | 1500 |
| `basic` | `progress` | 55 | `0040ff` | `000008` | 1500 |
| `network-online` | `progress` | 75 | `00c0c0` | `000008` | 1500 |
| `multi-user` | `progress` | 90 | `00c0c0` | `000008` | 1500 |
| `ready` | `breathe` | 0 | `00c040` | `000000` | 4000 |

These rules apply:

- The driver ignores a stage that does not come after the last accepted stage in the table order.
- A read of `stage` returns the last stage that the driver accepted.
- A stage changes the LEDs only while the pattern is `breathe` or `progress`.
- A stage that arrives after a program set a different pattern leaves the LEDs alone.

The unit `respeaker-stage@.service` writes its instance name to `stage`, and each target wants its instance.
The unit `respeaker-stage-ready.service` writes `ready` after `multi-user.target` and the `multi-user` stage.
`/etc/modules-load.d/respeaker-2mic.conf` loads the module early, so that the first stages find the file.

## Delay the ready stage

`respeaker-stage-ready.service` depends only on the operating system.
A drop-in can delay `ready`, for example until a voice assistant runs.
Write your own wait program. The path below is an example.

```ini
# /etc/systemd/system/respeaker-stage-ready.service.d/wait.conf
[Service]
ExecStartPre=/usr/local/bin/wait-for-assistant
```

---

[← Prev](install.md) · [Home](index.md) · [Next →](audio.md)
