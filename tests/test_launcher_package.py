"""Install packages for a board's own launcher: what the package holds, where each image lands,
and that a developer's flash list leaves the launcher's bootloader alone."""
import hashlib
import io
import json
from pathlib import Path
import struct
import sys
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))

import launcher_package  # noqa: E402

FLASH = 16 * 1024 * 1024
# ESP-Mosaico's layout 5 (boards/espressif/esp-mosaico/partitions.csv).
LAYOUT = [("otadata", 1, 0x00, 0x9000, 0x2000), ("phy_init", 1, 0x01, 0xB000, 0x1000),
          ("sysmeta", 1, 0x02, 0xC000, 0x14000), ("vibe_mode", 0, 0x20, 0x20000, 0x1C0000),
          ("coredump", 1, 0x03, 0x1E0000, 0x20000), ("nvs", 1, 0x02, 0x200000, 0x10000),
          ("main_app", 0, 0x10, 0x210000, 0xDF0000)]


def table(rows=LAYOUT):
    data = b"".join(struct.pack("<2sBBII16sI", b"\xaa\x50", kind, subtype, offset, size, name.encode(), 0)
                    for name, kind, subtype, offset, size in rows)
    return data + b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(data).digest()


def application(version=b"0.5.4-dev", chip=0x20, size=4096):
    """An application image: header with the chip id, then the app description."""
    data = bytearray(size)
    data[0] = 0xE9
    struct.pack_into("<H", data, 12, chip)
    struct.pack_into("<I", data, 0x20, 0xABCD5432)
    data[0x30:0x30 + len(version)] = version
    return bytes(data)


def make(app=None, rows=LAYOUT):
    return launcher_package.package(table(rows), app or application(), label="main_app", release="0.5.4-dev",
                                    minimum_recovery_version="0.2.0", flash_size=FLASH)


class LauncherPackageTests(unittest.TestCase):
    def test_partition_table_and_application_only(self):
        data = make()
        self.assertEqual(data, make())  # the same images give the same bytes
        manifest = launcher_package.read(data)
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            self.assertEqual(archive.namelist(), ["manifest.json", "ota_0.bin", "partition-table.bin"])
            for info in archive.infolist():
                self.assertEqual((info.date_time, info.external_attr >> 16), ((1980, 1, 1, 0, 0, 0), 0o100644))
            sector = archive.read("partition-table.bin")
        self.assertEqual(len(sector), 0x1000)
        self.assertTrue(sector.startswith(table()) and sector.endswith(b"\xff"))
        self.assertEqual(manifest["target_layout_sha256"], hashlib.sha256(sector).hexdigest())
        self.assertEqual(manifest["target"], {"chip_id": 0x20, "flash_size": FLASH})
        self.assertEqual([(c["kind"], c["target_offset"]) for c in manifest["components"]],
                         [("partition_table", 0x8000), ("application", 0x210000)])
        self.assertEqual(manifest["minimum_recovery_version"], "0.2.0")

    def test_refuses_what_the_partition_cannot_hold(self):
        with self.assertRaisesRegex(ValueError, "does not fit"):
            make(application(size=0xDF0000 + 16))
        not_ota = [row if row[0] != "main_app" else ("main_app", 0, 0x00, 0x210000, 0xDF0000) for row in LAYOUT]
        with self.assertRaisesRegex(ValueError, "not app/ota_0"):
            make(rows=not_ota)
        with self.assertRaisesRegex(ValueError, "no partition"):
            make(rows=LAYOUT[:-1])

    def test_read_refuses_a_changed_member(self):
        data = make()
        out = io.BytesIO()
        with zipfile.ZipFile(io.BytesIO(data)) as source, zipfile.ZipFile(out, "w") as copy:
            for info in source.infolist():
                body = source.read(info)
                copy.writestr(info, body if info.filename != "ota_0.bin" else body[:-1] + b"\x01")
        with self.assertRaisesRegex(ValueError, "does not match"):
            launcher_package.read(out.getvalue())

    def test_developer_flash_leaves_the_launcher_alone(self):
        layout = {"segments": [{"offset": "0x2000", "file": "bootloader/bootloader.bin"},
                               {"offset": "0x8000", "file": "partition_table/partition-table.bin"},
                               {"offset": "0x9000", "file": "ota_data_initial.bin"},
                               {"offset": "0x210000", "file": "xiaotai_mosaico.bin"}]}
        args = {"bootloader": {"offset": "0x2000", "file": "bootloader/bootloader.bin"}}
        self.assertEqual([row["offset"] for row in launcher_package.flash_segments(layout, args)],
                         ["0x8000", "0x9000", "0x210000"])

    def test_declaration(self):
        board = json.loads((Path(__file__).resolve().parents[1] / "boards/espressif/esp-mosaico/board.json")
                           .read_text(encoding="utf-8"))
        self.assertEqual(launcher_package._declared(board["launcher"]), ("main_app", "0.2.0"))
        with self.assertRaisesRegex(ValueError, "unknown keys"):
            launcher_package._declared({**board["launcher"], "bootloader": True})
        self.assertEqual(launcher_package.application_version(application()), "0.5.4-dev")


if __name__ == "__main__":
    unittest.main()
