#!/bin/sh
# SPDX-License-Identifier: MIT
# The root steps for the ReSpeaker 2-Mic HAT on this Pi. Run as root, then reboot.
set -eu
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
apt-get update
apt-get install -y dkms device-tree-compiler alsa-utils evtest libopenblas0 libportaudio2 "linux-headers-$(uname -r)" linux-headers-rpi-v6
# Files of earlier versions of this package on this Pi.
rm -f /etc/udev/rules.d/91-respeaker-2mic-audio.rules /usr/local/sbin/respeaker-2mic-audio \
	/usr/local/sbin/respeaker-leds /etc/modprobe.d/respeaker-2mic.conf
for u in respeaker-leds-boot respeaker-leds-up respeaker-leds-shutdown; do
	systemctl disable "$u.service" 2>/dev/null || true
	rm -f "/etc/systemd/system/$u.service"
done
rm -f /etc/systemd/system/*.target.wants/respeaker-leds-stage@*.service /etc/systemd/system/respeaker-leds-stage@.service
systemctl daemon-reload
sh "$(dirname "$0")/install.sh"
# The user services of the satellite run without a login session.
loginctl enable-linger miro
echo "done; now reboot"
