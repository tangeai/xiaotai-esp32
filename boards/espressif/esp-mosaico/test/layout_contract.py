# SPDX-License-Identifier: MIT
"""The partition table keeps ESP-Mosaico's layout 5: the first 2 MB exactly as
Vibe Mode installs them, XiaoTai in main_app (ota_0) from 0x210000, the slot
Vibe Mode installs applications into, and nothing else below it."""
import csv
import sys
from pathlib import Path

RETAINED = {
    "otadata": ("data", "ota", 0x9000, 0x2000),
    "phy_init": ("data", "phy", 0xB000, 0x1000),
    "sysmeta": ("data", "nvs", 0xC000, 0x14000),
    "vibe_mode": ("app", "test", 0x20000, 0x1C0000),
    "coredump": ("data", "coredump", 0x1E0000, 0x20000),
    "nvs": ("data", "nvs", 0x200000, 0x10000),
}
APPLICATION_START = 0x210000
FLASH = 16 * 1024 * 1024

rows = {}
lines = (line for line in Path(sys.argv[1]).read_text(encoding="utf-8").splitlines() if not line.startswith("#"))
for row in csv.reader(lines):
    if not row or not row[0].strip():
        continue
    name, kind, subtype, offset, size = (field.strip() for field in row[:5])
    flags = row[5].strip() if len(row) > 5 else ""
    if name in rows or flags:
        sys.exit(f"{name}: duplicate or flagged")
    rows[name] = (kind, subtype, int(offset, 0), int(size, 0))

for name, expected in RETAINED.items():
    if rows.get(name) != expected:
        sys.exit(f"{name}: {rows.get(name)} differs from Vibe Mode's {expected}")
app = rows.get("main_app")
if app is None or app[:3] != ("app", "ota_0", APPLICATION_START):
    sys.exit(f"main_app must be ota_0 at {APPLICATION_START:#x}: {app}")
for name, (kind, subtype, offset, size) in rows.items():
    if name not in RETAINED and offset < APPLICATION_START:
        sys.exit(f"{name} lies in the retained 2 MB")
    if offset + size > FLASH:
        sys.exit(f"{name} runs past the 16 MB flash")
    if kind == "app" and subtype == "factory":
        sys.exit("a factory slot would be booted instead of main_app")
