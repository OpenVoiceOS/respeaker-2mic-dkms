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

## ALSA

`/etc/asound.conf` makes the codec the default card. Playback goes through `dmix` and capture through `dsnoop`, both at 48 kHz stereo, because the codec uses one clock for playback and capture. The default `plug` converts to the format that a program asks for:

```bash
arecord -D default -r 16000 -c 1 -f S16_LE test.wav
```

The install script keeps an older `/etc/asound.conf` as `/etc/asound.conf.bak`.
