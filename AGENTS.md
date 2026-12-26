# respeaker-2mic-dkms

Linux kernel driver package (DKMS) for the Seeed ReSpeaker 2-Mic Pi HAT: LED patterns, button and WM8960 codec.
There is no Python package and no unit test suite.

## Map

| Path | Content |
| :--- | :--- |
| `driver/respeaker-2mic.c` | LED module: pattern engine, sysfs files, boot stages, LED class devices |
| `driver/respeaker-2mic-audio.c` | Codec module: mixer controls, fixed routing |
| `driver/dkms.conf`, `driver/Kbuild`, `driver/Makefile` | DKMS and kernel build files |
| `driver/90-respeaker-2mic.rules` | udev write access for the group `gpio` |
| `overlays/respeaker-2mic-overlay.dts` | Sound card, SPI LEDs, GPIO17 button |
| `audio/asound.conf` | ALSA default device |
| `systemd/` | Boot stage units and the modules-load file |
| `install.sh`, `uninstall.sh`, `respeaker-root.sh` | System setup and removal |
| `docs/` | User pages; start at `docs/index.md` |

## Checks

These commands come from `.github/workflows/build.yml`.
CI runs them on arm64 in a `debian:trixie` container, on each pull request to `dev`.

```bash
apt-get install -y build-essential device-tree-compiler dwarves git linux-headers-arm64
KDIR=$(ls -d /usr/src/linux-headers-*-arm64 | sort -V | tail -1)
make -C "$KDIR" M=$PWD/driver W=1 modules
for f in overlays/*-overlay.dts; do dtc -@ -q -I dts -O dtb -o /dev/null "$f"; done
for f in $(git ls-files '*.sh'); do sh -n "$f"; done
```

Check the doc tables and the README quickstart against the source (CI does not run this):

```bash
python3 docs/check_examples.py
```

## Rules

- CI fails on a compiler warning in a `.c` or `.h` file.
- A `static_assert` keeps the `patterns[]` table and `enum rs_pattern` at the same length.
- Each pattern or sysfs file change needs the same change in the docs tables.
- A new writable sysfs file needs a line in the udev rule, or only root can write it.
- A boot stage needs an entry in `stages[]` and a unit instance in `install.sh` and `uninstall.sh`.
- `uninstall.sh` removes what `install.sh` installs. Change them together.
- The pattern files and names match `leds-sj201`, `aiy-patterns` and `mark1-faceplate`.
  `ovos-PHAL-plugin-dkms-patterns` depends on that match.
- The package version is `PACKAGE_VERSION` in `driver/dkms.conf`.
