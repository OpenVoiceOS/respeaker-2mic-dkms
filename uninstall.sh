#!/bin/sh
# SPDX-License-Identifier: MIT
# Removes what install.sh installed and puts back the stock wm8960-soundcard overlay.
set -eu
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
cd "$(dirname "$0")"
NAME=respeaker-2mic
VER=$(sed -n 's/^PACKAGE_VERSION="\(.*\)"$/\1/p' driver/dkms.conf)

# Files of earlier versions of this package.
rm -f /etc/udev/rules.d/91-respeaker-2mic-audio.rules /usr/local/sbin/respeaker-2mic-audio /usr/local/sbin/respeaker-leds
grep -qs boot_animation /etc/modprobe.d/respeaker-2mic.conf && rm -f /etc/modprobe.d/respeaker-2mic.conf
for u in respeaker-leds-boot respeaker-leds-up respeaker-leds-shutdown; do
	systemctl disable "$u.service" 2>/dev/null || true
	rm -f "/etc/systemd/system/$u.service"
done
rm -f /etc/systemd/system/*.target.wants/respeaker-leds-stage@*.service /etc/systemd/system/respeaker-leds-stage@.service

for target in sysinit local-fs basic network-online multi-user ready; do
	rm -f /etc/systemd/system/*.target.wants/respeaker-stage@$target.service
done
systemctl disable respeaker-stage-ready.service 2>/dev/null || true
rm -rf /etc/systemd/system/respeaker-stage@ready.service.d /etc/systemd/system/respeaker-stage-ready.service.d
rm -f /etc/systemd/system/respeaker-stage-ready.service
rm -f /etc/modules-load.d/respeaker-2mic.conf /etc/systemd/system/respeaker-stage@.service /etc/udev/rules.d/90-respeaker-2mic.rules
if [ -e /etc/asound.conf.bak ]; then mv /etc/asound.conf.bak /etc/asound.conf; else rm -f /etc/asound.conf; fi
systemctl daemon-reload
udevadm control --reload

sed -i 's/^dtoverlay=respeaker-2mic$/dtoverlay=wm8960-soundcard/' /boot/firmware/config.txt
rm -f /boot/firmware/overlays/respeaker-2mic.dtbo
if dkms status "$NAME/$VER" | grep -q .; then
	dkms remove "$NAME/$VER" --all
fi
rm -rf "/usr/src/$NAME-$VER"
echo "removed; reboot to unload the driver"
