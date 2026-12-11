# Install

[Home](index.md)

## Install

1. Install the kernel headers, `dkms`, `device-tree-compiler`, `alsa-utils` and `evtest`.
2. Run `sudo ./install.sh` from the repository root.
3. Reboot.

`respeaker-root.sh` does the three root steps of a new Pi in one run, and enables linger for the user `miro`.

The install script adds these lines to `/boot/firmware/config.txt`:

```
dtparam=i2c_arm=on
dtoverlay=wm8960-soundcard
dtoverlay=respeaker-2mic
```

DKMS builds the module again for each kernel that apt installs.

## Test

```bash
lsmod | grep respeaker_2mic
ls /sys/class/leds/ | grep respeaker-2mic
evtest /dev/input/by-path/platform-respeaker_button-event
amixer -c wm8960soundcard sget Speaker
```

Users in group `gpio` can write the LED attributes. Users in group `input` can read the button.

## Remove

Run `sudo ./uninstall.sh`, then reboot.
