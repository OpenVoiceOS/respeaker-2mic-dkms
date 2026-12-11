# Audio

[Home](index.md)

## Mixer

The udev rule `91-respeaker-2mic-audio.rules` runs `respeaker-2mic-audio` when the card `wm8960soundcard` appears. The script sets:

| Control | Value |
| :--- | :--- |
| Left and Right Output Mixer PCM | on |
| Playback | 230 |
| Speaker | 110 |
| Speaker AC, Speaker DC | 4 |
| Left and Right Input Mixer Boost | on |
| Left Boost Mixer LINPUT1, Right Boost Mixer RINPUT1 | on |
| Left and Right Input Boost Mixer LINPUT1/RINPUT1 | 1 |
| Capture | 30, capture on |
| ADC PCM | 195 |

With these values the quiet room level is about 300 RMS (16-bit), and speech does not clip.

## User controls

The user and OVOS change only two controls. Both are ALSA `softvol` controls on the codec card:

| Control | Direction | Default | Range |
| :--- | :--- | :--- | :--- |
| `Master` | playback | 75 % | 0 to 100 % |
| `Mic` | capture | 0 dB | -30 dB to +20 dB |

```bash
amixer sset Master 60%
amixer sset Mic 6dB
```

`Master` is the first simple control of the card, so `ovos-PHAL-plugin-alsa` uses it for `mycroft.volume.set` with no configuration. The codec controls stay at the fixed values above. They are not for the user.

The table of ovos-i2csound for this card sets the input boost to 3 (+29 dB), turns on the ALC and turns on the output boost bypass, which sends the microphones to the speaker. This package uses the input boost 1 (+13 dB) and no ALC, because these values give speech without clipping.

## ALSA

`/etc/asound.conf` makes the codec the default card. Playback goes through `dmix` and capture through `dsnoop`, both at 48 kHz stereo, because the codec uses one clock for playback and capture. The default `plug` converts to the format that a program asks for:

```bash
arecord -D default -r 16000 -c 1 -f S16_LE test.wav
```

The install script keeps an older `/etc/asound.conf` as `/etc/asound.conf.bak`.

## PipeWire

A desktop image of Raspberry Pi OS runs PipeWire for each user. Its ALSA hook replaces the default device with `pulse`, and then `Master` and `Mic` are not used. On a voice satellite, stop PipeWire for the user:

```bash
systemctl --user mask --now pipewire.socket pipewire-pulse.socket pipewire.service pipewire-pulse.service wireplumber.service
```
