#!/usr/bin/env python3
"""Compare the docs tables and the README quickstart with the source files. Standard library only."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


LED = read("driver/respeaker-2mic.c")
AUDIO = read("driver/respeaker-2mic-audio.c")
PATTERNS_PAGE = read("docs/patterns.md")
AUDIO_PAGE = read("docs/audio.md")
INSTALL_PAGE = read("docs/install.md")

failed = []
compared = []


def same(what, docs, code):
    compared.append(what)
    if docs != code:
        failed.append(f"{what}\n  docs: {docs}\n  code: {code}")


def rows(page, header):
    """Cells of the table whose header row starts with `header`, without backticks."""
    lines = page.split(header, 1)[1].splitlines()[2:]
    out = []
    for line in lines:
        if not line.startswith("|"):
            break
        out.append([c.strip().replace("`", "") for c in line.strip("|").split("|")])
    return out


def define(source, name):
    return int(re.search(rf"^#define {name}\s+(\d+)", source, re.M).group(1))


# patterns
code = [(n, "yes" if a == "true" else "no")
        for n, a in re.findall(r'\[PAT_\w+\] = \{ "([^"]+)", \w+, (true|false) \}', LED)]
same("pattern names and animation", [(r[0], r[2]) for r in rows(PATTERNS_PAGE, "| Pattern | Colors |")], code)
same("pattern count in the index", int(re.search(r"has (\d+) patterns", read("docs/index.md")).group(1)), len(code))

# sysfs files
files = {r[0]: r for r in rows(PATTERNS_PAGE, "| File | Access |")}
access = {n: "read, write" if k == "RW" else "read" for k, n in re.findall(r"^static DEVICE_ATTR_(RW|RO)\(([a-z]\w*)\);", LED, re.M)}
ranges = {n: (lo, hi) for n, lo, hi in re.findall(r"^RS_U32_ATTR\((\w+), \w+, (\w+), (\w+)\);", LED, re.M)}
access.update({n: "read, write" for n in ranges})
same("sysfs files and access", {n: r[1] for n, r in files.items()}, access)
for name, (lo, hi) in ranges.items():
    lo, hi = (int(v) if v.isdigit() else define(LED, v) for v in (lo, hi))
    same(f"{name} range", tuple(map(int, re.match(r"(\d+) to (\d+)", files[name][2]).groups())), (lo, hi))
params = dict(re.findall(r"^static (?:bool|uint) (\w+) = (\w+);", LED, re.M))
params["boot_animation"] = {"true": "1", "false": "0"}[params["boot_animation"]]
same("module parameters", {r[0]: r[1] for r in rows(PATTERNS_PAGE, "| Parameter | Default |")}, params)
init = dict(re.findall(r"^\trs->(color2|brightness|value|period_ms) = (\w+);", LED, re.M))
same("values at load",
     [files[n][3] for n in ("pattern_color", "pattern_color2", "pattern_brightness",
                            "pattern_period_ms", "pattern_value")],
     [f"{int(params['boot_color'], 16):06x}", f"{int(init['color2']):06x}", init["brightness"],
      str(define(LED, init["period_ms"])), init["value"]])

# boot stages
stage = r'\{ "([\w-]+)", PAT_(\w+), 0x(\w+), 0x(\w+), (\d+), (\d+) \}'
same("boot stages",
     [tuple(r) for r in rows(PATTERNS_PAGE, "| Stage | Pattern |")],
     [(n, p.lower(), v, c, c2, per) for n, p, c, c2, per, v in re.findall(stage, LED)])

# level table: lit = (value * RING + 50) / 100
ring = define(LED, "RING")
assert "u32 lit = (rs->value * RING + 50) / 100;" in LED
bands = {}
for v in range(101):
    bands.setdefault((v * ring + 50) // 100, []).append(v)
same("lit LEDs per value", rows(PATTERNS_PAGE, "| `pattern_value` | Lit LEDs |"),
     [[f"{v[0]} to {v[-1]}", str(lit)] for lit, v in bands.items()])

# button
key = int(re.search(r"linux,code = <0x([0-9a-f]+)>", read("overlays/respeaker-2mic-overlay.dts")).group(1), 16)
same("button key code", int(re.search(r"KEY_VOICECOMMAND` \((\d+)\)", PATTERNS_PAGE).group(1)), key)

# file access
rule = read("driver/90-respeaker-2mic.rules")
leds = re.search(r"chgrp gpio (/sys%p/[^\"]+)\"", rule).group(1)
spi = re.search(r"chgrp gpio (%S%p/[^\"]+)\"", rule).group(1)
same("udev writable files",
     [r[1].split(", ") for r in rows(INSTALL_PAGE, "| Device | Files |")],
     [[p.rsplit("/", 1)[1] for p in group.split()] for group in (leds, spi)])

# config.txt lines
same("config.txt lines",
     re.search(r"```text\n(.*?)```", INSTALL_PAGE, re.S).group(1).split(),
     re.search(r"^for line in (.*?); do", read("install.sh"), re.M).group(1).split())

# mixer controls
low, step = map(int, re.search(r"out_tlv, (-?\d+), (\d+),", AUDIO).groups())
in_low, in_step = map(int, re.search(r"in_tlv, (-?\d+), (\d+),", AUDIO).groups())
master_min = define(AUDIO, "MASTER_MIN")
out_vol, in_vol = define(AUDIO, "OUT_VOL"), define(AUDIO, "IN_VOL")


def db(value):
    return f"{value / 100:+g}" if value else "0"


capture_max = int(re.search(r'SOC_DOUBLE_R_TLV\("Capture Volume", \w+, \w+, 0, (\d+),', AUDIO).group(1))
same("mixer controls", [r[:3] for r in rows(AUDIO_PAGE, "| Control | Range |")], [
    ["Master", f"{master_min} to 127 ({db(low)} dB to {db(low + (127 - master_min) * step)} dB)",
     f"{out_vol} ({db(low + (out_vol - master_min) * step)} dB)"],
    ["Capture", f"0 to {capture_max} ({db(in_low)} dB to {db(in_low + capture_max * in_step)} dB)",
     f"{in_vol} ({db(in_low + in_vol * in_step)} dB)"],
    ["Capture switch", "on, off", "on"],
])

# fixed codec settings
settings = dict(rows(AUDIO_PAGE, "| Setting | Value |"))
rates = re.search(r"rates\[\] = \{ ([\d, ]+) \};", AUDIO).group(1).split(", ")
same("rates", re.findall(r"\d+", settings["Rates"]), rates)
same("formats", settings["Formats"].split(", "), re.findall(r"SNDRV_PCM_FMTBIT_(\w+)", AUDIO))
same("ADC and DAC volume",
     [settings["ADC volume"].split()[0], settings["DAC volume"].split()[0]],
     [str(define(AUDIO, "ADC_VOL")), str(define(AUDIO, "DAC_VOL"))])

# README quickstart
readme = read("README.md")
written = {f: v for v, f in re.findall(r"^echo (\S+) > \$D/(\w+)$", readme, re.M)}
same("README quickstart output", dict(re.findall(r"^cat \$D/(\w+) +# (\S+)$", readme, re.M)), written)
same("README quickstart pattern exists", written["pattern"] in [n for n, _ in code], True)

print("compared:", "; ".join(compared))
for f in failed:
    print("DIFFERENT:", f)
print(f"{len(compared)} sets, {len(failed)} differences")
sys.exit(1 if failed else 0)
