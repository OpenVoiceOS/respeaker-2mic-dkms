#!/bin/sh
# SPDX-License-Identifier: MIT
# Installs the ReSpeaker 2-Mic HAT driver with DKMS, the overlay, the udev rule,
# /etc/asound.conf and the LED boot stage unit. Run as root from the
# repository root. Needs dkms, device-tree-compiler and the kernel headers.
set -eu
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
cd "$(dirname "$0")"
NAME=respeaker-2mic
VER=$(sed -n 's/^PACKAGE_VERSION="\(.*\)"$/\1/p' driver/dkms.conf)
CONFIG=/boot/firmware/config.txt

for pkg in dkms device-tree-compiler; do
	dpkg -s "$pkg" >/dev/null 2>&1 || apt-get install -y "$pkg"
done

if dkms status "$NAME/$VER" | grep -q .; then
	dkms remove "$NAME/$VER" --all
fi
rm -rf "/usr/src/$NAME-$VER"
install -d "/usr/src/$NAME-$VER"
install -m 644 driver/*.c driver/Kbuild driver/dkms.conf "/usr/src/$NAME-$VER/"
dkms install "$NAME/$VER"

make -C driver dtbos
install -m 644 overlays/respeaker-2mic.dtbo /boot/firmware/overlays/respeaker-2mic.dtbo
# The respeaker-2mic overlay holds the sound card, in place of wm8960-soundcard.
sed -i '/^dtoverlay=wm8960-soundcard$/d' "$CONFIG"
for line in dtparam=i2c_arm=on dtoverlay=respeaker-2mic; do
	grep -qx "$line" "$CONFIG" || echo "$line" >> "$CONFIG"
done

# Files of earlier versions of this package.
rm -f /etc/udev/rules.d/91-respeaker-2mic-audio.rules /usr/local/sbin/respeaker-2mic-audio /usr/local/sbin/respeaker-leds
grep -qs boot_animation /etc/modprobe.d/respeaker-2mic.conf && rm -f /etc/modprobe.d/respeaker-2mic.conf
for u in respeaker-leds-boot respeaker-leds-up respeaker-leds-shutdown; do
	systemctl disable "$u.service" 2>/dev/null || true
	rm -f "/etc/systemd/system/$u.service"
done
rm -f /etc/systemd/system/*.target.wants/respeaker-leds-stage@*.service /etc/systemd/system/respeaker-leds-stage@.service

install -m 644 driver/90-respeaker-2mic.rules /etc/udev/rules.d/
# alsa-restore would load the controls of the stock WM8960 driver.
rm -f /var/lib/alsa/asound.state
[ ! -e /etc/asound.conf ] || cmp -s audio/asound.conf /etc/asound.conf || cp /etc/asound.conf /etc/asound.conf.bak
install -m 644 audio/asound.conf /etc/asound.conf
udevadm control --reload

install -m 644 systemd/respeaker-2mic.conf /etc/modules-load.d/respeaker-2mic.conf
install -m 644 systemd/respeaker-stage@.service /etc/systemd/system/
install -m 644 systemd/respeaker-stage-ready.service /etc/systemd/system/
# The ready instance of the template, from earlier versions.
rm -rf /etc/systemd/system/respeaker-stage@ready.service.d
rm -f /etc/systemd/system/multi-user.target.wants/respeaker-stage@ready.service
systemctl daemon-reload
for target in sysinit local-fs basic network-online multi-user; do
	systemctl add-wants "$target.target" "respeaker-stage@$target.service"
done
systemctl enable respeaker-stage-ready.service
echo "installed; reboot to apply the overlay"
