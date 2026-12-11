# Audio

[Home](index.md)

## User controls

A user and OVOS change only two controls of the card `wm8960soundcard`:

| Control | Direction | Range | Function |
| :--- | :--- | :--- | :--- |
| `Master` | playback | 0 to 127 | sets `Speaker` and `Headphone` together |
| `Capture` | capture | 0 to 63 | the codec input PGA |

```bash
amixer sset Master 80%
amixer sset Capture 30
```

The module adds `Master` to the card. ALSA lists `Master` first, so `ovos-PHAL-plugin-alsa` uses it for `mycroft.volume.set` with no configuration.

## Fixed codec settings

When the card appears, the module sets the codec controls below. The other codec controls stay, but a user does not change them.

| Control | Value |
| :--- | :--- |
| Left and Right Output Mixer PCM | on |
| Left and Right Output Mixer Boost Bypass | off |
| Playback | 230 |
| Speaker, Headphone | 110 |
| Speaker AC, Speaker DC | 4 |
| Left and Right Input Mixer Boost | on |
| Left Boost Mixer LINPUT1, Right Boost Mixer RINPUT1 | on |
| Left and Right Input Boost Mixer LINPUT1/RINPUT1 | 1 (+13 dB) |
| Capture | 30, on |
| ADC PCM | 195 |
| ALC Function | off |

With these values the quiet room level is about 300 RMS (16-bit), and speech does not clip.

The table of ovos-i2csound for this card sets the input boost to 3 (+29 dB), turns on the ALC and turns on the output boost bypass, which sends the microphones to the speaker. This package does not use these values.

`alsa-restore.service` saves the mixer at shutdown and loads it at boot, after the module set the card. So `Master` and `Capture` keep the user values across a reboot. The install script deletes the saved state once, so that values from before the install do not come back.

Module parameter `card_id` names the card. An empty `card_id` makes the module leave the audio alone.

## ALSA

`/etc/asound.conf` makes the codec the default card. Playback goes through `dmix` and capture through `dsnoop`, both at 48 kHz stereo, because the codec uses one clock for playback and capture. The default `plug` converts to the format that a program asks for:

```bash
arecord -D default -r 16000 -c 1 -f S16_LE test.wav
```

The install script keeps an older `/etc/asound.conf` as `/etc/asound.conf.bak`.

## PulseAudio and PipeWire

A desktop image of Raspberry Pi OS runs PulseAudio or PipeWire for each user. Their ALSA hook replaces the default device with `pulse`. On a voice satellite, stop them for the user:

```bash
systemctl --user mask --now pulseaudio.socket pulseaudio.service pipewire.socket pipewire-pulse.socket pipewire.service pipewire-pulse.service wireplumber.service
```
