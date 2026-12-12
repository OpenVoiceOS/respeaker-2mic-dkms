# Audio

[Home](index.md)

## Codec driver

The package has its own codec driver, `respeaker-2mic-audio`, in place of the stock `snd-soc-wm8960`. The `respeaker-2mic` overlay holds the sound card, so `dtoverlay=wm8960-soundcard` is not used. The card name stays `wm8960soundcard`.

The driver sets the routing and the gains once, at probe. The card has only three controls:

| Control | Range | Function |
| :--- | :--- | :--- |
| `Master` | 48 to 127 (-73 dB to +6 dB) | the speaker and the headphone volume together. Codes below 48 mute the codec output and are not available |
| `Capture` | 0 to 63 (-17.25 dB to +30 dB) | the input PGA of both microphones |
| `Capture` switch | on, off | mutes the microphones |

```bash
amixer sset Master 80%
amixer sset Capture 30
```

`ovos-PHAL-plugin-alsa` uses `Master` for `mycroft.volume.set` with no configuration.

## Fixed codec settings

| Setting | Value |
| :--- | :--- |
| MCLK | 12.288 MHz; the Pi gives BCLK and LRCLK |
| Rates | 8, 12, 16, 24, 32 and 48 kHz, the same for playback and capture |
| Microphones | LINPUT1 and RINPUT1 to the input PGAs, boost +13 dB, PGA 30 (+5.25 dB), no mic bias |
| ADC volume | 195 (0 dB); ALC off |
| DAC volume | 230 (-12.5 dB) |
| Output mixers | DAC only; the microphone bypass is off |
| Speaker and headphone | 110 (-17 dB); class D AC and DC gain 4 |

With these values the quiet room level is about 300 RMS (16-bit), and speech does not clip.

The table of ovos-i2csound for this card sets the input boost to 3 (+29 dB), turns on the ALC and turns on the output boost bypass, which sends the microphones to the speaker. This package does not use these values.

At shutdown the driver mutes the DAC and turns off the outputs, so the speaker does not pop.

`alsa-restore.service` saves `Master` and `Capture` at shutdown and loads them at boot.

## ALSA

`/etc/asound.conf` makes the codec the default card. Playback goes through `dmix` and capture through `dsnoop`, both at 48 kHz stereo, because the codec uses one clock for playback and capture. The default `plug` converts to the format that a program asks for:

```bash
arecord -D default -r 16000 -c 1 -f S16_LE test.wav
```

The install script keeps an older `/etc/asound.conf` as `/etc/asound.conf.bak`.

## PulseAudio and PipeWire

A desktop image of Raspberry Pi OS runs PulseAudio or PipeWire for each user. Their ALSA hook replaces the default device with `pulse`. On a voice satellite, stop them for the user:

```bash
U="pulseaudio.socket pulseaudio.service pipewire.socket pipewire-pulse.socket pipewire.service pipewire-pulse.service wireplumber.service"
systemctl --user stop $U
systemctl --user mask $U
```
