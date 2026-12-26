# Audio
<!-- agent-hint
covers: mixer controls, fixed codec settings, ALSA configuration and sound servers
source: driver/respeaker-2mic-audio.c, audio/asound.conf, overlays/respeaker-2mic-overlay.dts
generated: no
verify: python3 docs/check_examples.py
see: install.md
-->

This page tells you how to set the volume, how to record and what the codec driver fixes.

```bash
amixer sset Master 80%
amixer sset Capture 30
arecord -D default -r 16000 -c 1 -f S16_LE -d 5 test.wav
aplay test.wav
```

## Mixer controls

The package has its own codec driver, `respeaker-2mic-audio`, and does not use `snd-soc-wm8960`.
The `respeaker-2mic` overlay holds the sound card and takes the place of `dtoverlay=wm8960-soundcard`.
The ALSA card ID is `wm8960soundcard`, and the card name is `wm8960-soundcard`.

| Control | Range | Default | Function |
| :--- | :--- | :--- | :--- |
| `Master` | 48 to 127 (-73 dB to +6 dB) | 110 (-11 dB) | The volume of the speaker and the headphone together |
| `Capture` | 0 to 63 (-17.25 dB to +30 dB) | 30 (+5.25 dB) | The input gain of both microphones |
| `Capture` switch | on, off | on | Off mutes the microphones |

The card has no playback switch. To make the output quiet, lower `Master`.

## Fixed codec settings

The driver fixes these properties. No mixer control changes them.

| Setting | Value |
| :--- | :--- |
| Master clock | 12.288 MHz; the Pi gives BCLK and LRCLK |
| Rates | 8000, 12000, 16000, 24000, 32000 and 48000 Hz, the same for playback and capture |
| Formats | `S16_LE`, `S20_3LE`, `S24_LE`, `S32_LE` |
| Microphones | LINPUT1 and RINPUT1 to the input gain stages, boost +13 dB, no mic bias |
| ADC volume | 195 (0 dB), automatic level control off |
| DAC volume | 230 (-12.5 dB) |
| Output mixers | DAC only; the microphone bypass is off |
| Speaker | class D gain code 4 for AC and DC |

At shutdown, the driver mutes the DAC and turns off the outputs, to prevent a pop in the speaker.

## ALSA

`/etc/asound.conf` makes the codec the default card.
Playback goes through `dmix` and capture through `dsnoop`, both at 48 kHz stereo `S16_LE`.
Thus more than one program can use the card.
The default `plug` converts to the rate and channels that a program asks for, such as 16 kHz mono.

The install script deletes the file of mixer values that `alsa-utils` saved.
`alsa-utils` saves the values of `Master` and `Capture` again at shutdown and loads them at boot.

## OpenVoiceOS volume

[ovos-PHAL-plugin-alsa](https://github.com/OpenVoiceOS/ovos-PHAL-plugin-alsa) takes no control name from its configuration.
It uses the first mixer control that ALSA lists for the default card.
`mycroft.volume.set` sets the volume of that control.
`mycroft.volume.mute` has no effect on this card, because the card has no playback switch. The plugin writes a warning to its log.

[ovos-i2csound](https://github.com/OpenVoiceOS/ovos-i2csound) does not set up this card when a module of this package is loaded.
It loads no overlay and runs no mixer command for the card.
The [raspOVOS](https://github.com/OpenVoiceOS/raspOVOS) image has its own copy of the script, and that copy has no such check.

## PulseAudio and PipeWire

A sound server such as PulseAudio or PipeWire can replace the ALSA default device.
Then programs do not use the devices of `/etc/asound.conf`.
When your device needs no sound server, stop it for the user:

```bash
U="pulseaudio.socket pulseaudio.service pipewire.socket pipewire-pulse.socket pipewire.service pipewire-pulse.service wireplumber.service"
systemctl --user stop $U
systemctl --user mask $U
```

`systemctl --user unmask $U` undoes the mask.

---

[← Prev](patterns.md) · [Home](index.md)
