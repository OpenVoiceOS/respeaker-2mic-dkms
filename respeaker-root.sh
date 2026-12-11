#!/bin/sh
# SPDX-License-Identifier: MIT
# The root steps for the ReSpeaker 2-Mic HAT on this Pi. Run as root, then reboot.
set -eu
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
apt-get update
apt-get install -y dkms device-tree-compiler alsa-utils evtest libopenblas0 libportaudio2 "linux-headers-$(uname -r)" linux-headers-rpi-v6
# Files of the first version of this package on this Pi.
rm -f /etc/udev/rules.d/91-respeaker-2mic-audio.rules /usr/local/sbin/respeaker-2mic-audio \
	/etc/modprobe.d/respeaker-2mic.conf
if [ -e /etc/systemd/system/respeaker-leds-boot.service ]; then
	systemctl disable respeaker-leds-boot.service
	rm -f /etc/systemd/system/respeaker-leds-boot.service
	systemctl daemon-reload
fi
sh "$(dirname "$0")/install.sh"
# The user services of the satellite run without a login session.
loginctl enable-linger miro
echo "done; now reboot"
