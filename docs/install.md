# Install
<!-- agent-hint
covers: what install.sh, respeaker-root.sh and uninstall.sh change, the file access rules and the test commands
source: install.sh, uninstall.sh, respeaker-root.sh, driver/90-respeaker-2mic.rules, driver/dkms.conf
generated: no
verify: python3 docs/check_examples.py
see: patterns.md, audio.md
-->

This page tells you how to install, test and remove the driver.

The scripts are for Raspberry Pi OS: they use `apt-get` and `/boot/firmware/config.txt`.
Run these commands in a clone of this repository:

```bash
sudo apt-get install alsa-utils evtest "linux-headers-$(uname -r)"
sudo ./install.sh
sudo reboot
```

`alsa-utils` gives `amixer` and `arecord`. `evtest` is for the button test.

## What the install script changes

`install.sh` runs as root and does these steps:

1. It installs `dkms` and `device-tree-compiler` when they are missing.
2. It builds and installs the two modules with DKMS, as `respeaker-2mic` version 1.0.
3. It compiles the overlay and copies it to `/boot/firmware/overlays/respeaker-2mic.dtbo`.
4. It removes the line `dtoverlay=wm8960-soundcard` from `/boot/firmware/config.txt`.
5. It adds the lines below to that file when they are missing.
6. It deletes these files, which other versions of this package installed:
   - the `respeaker-leds` units
   - the programs `respeaker-2mic-audio` and `respeaker-leds` in `/usr/local/sbin`
   - the udev rule `91-respeaker-2mic-audio.rules`
   - the drop-in directory and the target link of `respeaker-stage@ready.service`
   - `/etc/modprobe.d/respeaker-2mic.conf`, when it contains `boot_animation`
7. It installs the udev rule `/etc/udev/rules.d/90-respeaker-2mic.rules`.
8. It deletes `/var/lib/alsa/asound.state`, the saved mixer values.
9. It installs `/etc/asound.conf`. It first copies a different `/etc/asound.conf` to `/etc/asound.conf.bak`.
10. It installs `/etc/modules-load.d/respeaker-2mic.conf` and the two boot stage units, and enables them.

```text
dtparam=i2c_arm=on
dtoverlay=respeaker-2mic
```

DKMS also builds the modules for a new kernel when the headers of that kernel are installed.

## The script for a new Pi

`respeaker-root.sh` runs as root and does three steps:

1. It runs `apt-get update` and installs packages: `dkms`, `device-tree-compiler`, `alsa-utils`, `evtest`, `libopenblas0`, `libportaudio2`, `linux-headers-$(uname -r)` and `linux-headers-rpi-v6`.
2. It runs `install.sh`.
3. It enables linger for the user `miro`, so that the services of that user run without a login.

The user name is fixed in the script. On a Pi with a different user name, use `install.sh`.

## Test

```bash
lsmod | grep respeaker_2mic
ls /sys/class/leds/ | grep respeaker-2mic
cat /sys/bus/spi/drivers/respeaker-2mic/spi0.0/stage
amixer -c wm8960soundcard sget Master
evtest /dev/input/by-path/platform-respeaker_button-event
```

The second command lists `respeaker-2mic:rgb:led0`, `led1` and `led2`.
The third command prints the last boot stage, which is `ready` after a full boot.

## File access

The udev rule gives write access to the group `gpio` for these files:

| Device | Files |
| :--- | :--- |
| each LED class device | `brightness`, `multi_intensity`, `trigger` |
| the SPI device | `pattern`, `pattern_color`, `pattern_color2`, `pattern_brightness`, `pattern_value`, `pattern_period_ms`, `pixel` |

Only root can write `stage`.
The package sets no rule for the button. On Raspberry Pi OS, the group `input` reads input devices.

## Remove

```bash
sudo ./uninstall.sh
sudo reboot
```

`uninstall.sh` removes the modules, the overlay, the udev rule, the modules-load file and the boot stage units.
It also removes the drop-in directory `respeaker-stage-ready.service.d`.
It deletes the files of other versions that step 6 of the install script lists.
It puts `/etc/asound.conf.bak` back, or deletes `/etc/asound.conf` when no backup exists.
It changes the line `dtoverlay=respeaker-2mic` to `dtoverlay=wm8960-soundcard`.

The line `dtparam=i2c_arm=on`, the installed packages and the linger setting stay.

---

[Home](index.md) · [Next →](patterns.md)
