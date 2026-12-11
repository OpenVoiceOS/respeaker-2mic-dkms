#!/bin/sh
# SPDX-License-Identifier: MIT
# Removes what install.sh installed. The wm8960-soundcard and i2c lines stay in config.txt.
set -eu
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
cd "$(dirname "$0")"
NAME=respeaker-2mic
VER=$(sed -n 's/^PACKAGE_VERSION="\(.*\)"$/\1/p' driver/dkms.conf)

systemctl disable respeaker-leds-boot.service respeaker-leds-up.service respeaker-leds-shutdown.service || true
for target in local-fs sysinit basic network-online multi-user; do
	rm -f "/etc/systemd/system/$target.target.wants/respeaker-leds-stage@$target.service"
done
rm -f /etc/systemd/system/respeaker-leds-boot.service /etc/systemd/system/respeaker-leds-up.service \
	/etc/systemd/system/respeaker-leds-shutdown.service /etc/systemd/system/respeaker-leds-stage@.service \
	/usr/local/sbin/respeaker-leds /usr/local/sbin/respeaker-2mic-audio /etc/modprobe.d/respeaker-2mic.conf \
	/etc/udev/rules.d/90-respeaker-2mic.rules /etc/udev/rules.d/91-respeaker-2mic-audio.rules
if [ -e /etc/asound.conf.bak ]; then mv /etc/asound.conf.bak /etc/asound.conf; else rm -f /etc/asound.conf; fi
systemctl daemon-reload
udevadm control --reload

sed -i '/^dtoverlay=respeaker-2mic$/d' /boot/firmware/config.txt
rm -f /boot/firmware/overlays/respeaker-2mic.dtbo
if dkms status "$NAME/$VER" | grep -q .; then
	dkms remove "$NAME/$VER" --all
fi
rm -rf "/usr/src/$NAME-$VER"
echo "removed; reboot to unload the driver"
