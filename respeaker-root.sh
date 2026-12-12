#!/bin/sh
# SPDX-License-Identifier: MIT
# The root steps for the ReSpeaker 2-Mic HAT on this Pi. Run as root, then reboot.
set -eu
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
apt-get update
apt-get install -y dkms device-tree-compiler alsa-utils evtest libopenblas0 libportaudio2 "linux-headers-$(uname -r)" linux-headers-rpi-v6
sh "$(dirname "$0")/install.sh"
# The user services of the satellite run without a login session.
loginctl enable-linger miro
echo "done; now reboot"
