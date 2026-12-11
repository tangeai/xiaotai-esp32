"""Install packages for boards whose own system firmware installs XiaoTai.

Some boards boot into system firmware of their own, a launcher, that installs
applications into an application partition and starts them. ESP-Mosaico's Vibe
Mode is one: it installs an application published on mosaico.ai by its six-digit
code, and the board's own tools install the same package over USB. board.json
"launcher" names the package format and the partition:

  "launcher": {"package": "esp-iris-system-update/0.2", "partition": "main_app",
               "minimum_recovery_version": "0.2.0"}

The package carries the partition table and the application image, nothing
else: the bootloader and the launcher stay as the device has them. Flashing
the build's bootloader would replace the launcher's, so on such a board
developers write everything but the bootloader (flash_segments) and releases
ship this package instead of a merged image.

esp-iris-system-update/0.2, unsigned: a ZIP archive. Its first member is
manifest.json, canonical JSON (sorted keys, no spaces, UTF-8) naming the target
chip and flash size, the SHA-256 of the partition-table sector the device must
end up with, and one entry per component (id, kind, target_offset, size,
sha256, file). The partition table is padded with 0xFF to its 4 KiB sector,
so its digest is the digest of the sector the device reads back. Components
follow in file-name order. Every member is deflated at zlib's default level
with the fixed time 1980-01-01 00:00 and mode 0644, so the same images give the
same bytes, the bytes ESP-Iris's own bundle builder writes for them.

Usage (to check a package): python scripts/launcher_package.py <file.irisfw>
"""
import hashlib
import io
import json
from pathlib import Path
import re
import struct
import sys
import zipfile

FORMAT = "esp-iris-system-update/0.2"
PARTITION_TABLE_OFFSET = 0x8000
SECTOR = 0x1000
APPLICATION_ALIGNMENT = 0x10000
MANIFEST = "manifest.json"
MANIFEST_LIMIT = 3072  # bytes the device reads for the manifest
TIMESTAMP = (1980, 1, 1, 0, 0, 0)
TABLE_FILE = "partition-table.bin"
APPLICATION_FILE = "ota_0.bin"
PARTITION = struct.Struct("<2sBBII16sI")
OTA_0 = 0x10
VERSION_TEXT = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+")


def _sha256(data):
    return hashlib.sha256(data).hexdigest()


def _declared(launcher):
    if not isinstance(launcher, dict) or launcher.get("package") != FORMAT:
        raise ValueError(f'board.json "launcher.package" must be {FORMAT!r}')
    unknown = sorted(set(launcher) - {"package", "partition", "minimum_recovery_version"})
    if unknown:
        raise ValueError(f'board.json "launcher" has unknown keys: {unknown}')
    label, recovery = launcher.get("partition"), launcher.get("minimum_recovery_version")
    if not isinstance(label, str) or not re.fullmatch(r"[A-Za-z0-9_]{1,16}", label):
        raise ValueError('board.json "launcher.partition" names the application partition')
    if not isinstance(recovery, str) or not VERSION_TEXT.fullmatch(recovery):
        raise ValueError('board.json "launcher.minimum_recovery_version" is a version such as "0.2.0"')
    return label, recovery


def application_partition(table, label):
    """Offset and size of the app/ota_0 partition called label in a partition-table image."""
    for at in range(0, len(table) - len(table) % 32, 32):
        entry = table[at:at + 32]
        if entry[:2] != b"\xaa\x50":
            break
        _, kind, subtype, offset, size, name, _ = PARTITION.unpack(entry)
        if name.split(b"\0", 1)[0].decode("ascii", "replace") == label:
            if (kind, subtype) != (0, OTA_0):
                raise ValueError(f"partition {label} is not app/ota_0")
            return offset, size
    raise ValueError(f"the partition table has no partition {label}")


def application_version(application):
    """The version text in the application's description (PROJECT_VER)."""
    if len(application) < 0x20 + 48 or struct.unpack_from("<I", application, 0x20)[0] != 0xABCD5432:
        raise ValueError("the application has no app description")
    return application[0x20 + 16:0x20 + 48].split(b"\0", 1)[0].decode("utf-8")


def _chip_id(application):
    if len(application) < 24 or application[0] != 0xE9:
        raise ValueError("the application is not an ESP image")
    return struct.unpack_from("<H", application, 12)[0]


def package(table, application, *, label, release, minimum_recovery_version, flash_size):
    """The package installing application into partition label with partition table table."""
    if not table or len(table) > SECTOR:
        raise ValueError("the partition table must fit its 4 KiB sector")
    if not isinstance(release, str) or not 1 <= len(release) <= 64:
        raise ValueError("release is a version text of 1 to 64 characters")
    if flash_size <= 0 or flash_size % SECTOR:
        raise ValueError("the flash size is a whole number of 4 KiB sectors")
    sector = table.ljust(SECTOR, b"\xff")
    offset, size = application_partition(sector, label)
    if offset % APPLICATION_ALIGNMENT or not application or len(application) > size or offset + size > flash_size:
        raise ValueError(f"the application does not fit partition {label} at {offset:#x}")
    files = {TABLE_FILE: sector, APPLICATION_FILE: application}
    manifest = {
        "schema": FORMAT,
        "release": release,
        "minimum_recovery_version": minimum_recovery_version,
        "target": {"chip_id": _chip_id(application), "flash_size": flash_size},
        "target_layout_sha256": _sha256(sector),
        "components": [
            {"id": 1, "kind": "partition_table", "target_offset": PARTITION_TABLE_OFFSET,
             "size": SECTOR, "sha256": _sha256(sector), "file": TABLE_FILE},
            {"id": 2, "kind": "application", "target_offset": offset,
             "size": len(application), "sha256": _sha256(application), "file": APPLICATION_FILE},
        ],
    }
    text = json.dumps(manifest, ensure_ascii=False, sort_keys=True, separators=(",", ":")).encode("utf-8")
    if len(text) > MANIFEST_LIMIT:
        raise ValueError("the manifest is larger than the device reads")
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for name, data in [(MANIFEST, text), *sorted(files.items())]:
            info = zipfile.ZipInfo(name, TIMESTAMP)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            archive.writestr(info, data)
    return out.getvalue()


def read(data):
    """The manifest of a package, after checking every member against it."""
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        names = archive.namelist()
        if not names or names[0] != MANIFEST or len(set(names)) != len(names):
            raise ValueError("manifest.json must be the first and only once")
        text = archive.read(MANIFEST)
        manifest = json.loads(text)
        canonical = json.dumps(manifest, ensure_ascii=False, sort_keys=True, separators=(",", ":")).encode("utf-8")
        if manifest.get("schema") != FORMAT or text != canonical or len(text) > MANIFEST_LIMIT:
            raise ValueError(f"not a canonical {FORMAT} manifest")
        components = manifest["components"]
        if names[1:] != sorted(item["file"] for item in components):
            raise ValueError("the archive's members are not the manifest's components in file-name order")
        chip, flash = manifest["target"]["chip_id"], manifest["target"]["flash_size"]
        for item in components:
            body = archive.read(item["file"])
            if len(body) != item["size"] or _sha256(body) != item["sha256"]:
                raise ValueError(f"{item['file']} does not match the manifest")
            if item["target_offset"] + item["size"] > flash:
                raise ValueError(f"{item['file']} lies past the end of flash")
            if item["kind"] == "partition_table":
                if (item["target_offset"], item["size"]) != (PARTITION_TABLE_OFFSET, SECTOR) or \
                        item["sha256"] != manifest["target_layout_sha256"]:
                    raise ValueError("the partition table is not the whole sector at 0x8000")
            elif item["kind"] == "application":
                if item["target_offset"] % APPLICATION_ALIGNMENT or _chip_id(body) != chip:
                    raise ValueError("the application is misaligned or built for another chip")
            else:
                raise ValueError(f"a {item['kind']} component is not something this package installs")
    return manifest


def flash_segments(layout, flasher_args):
    """What a developer writes on such a board: the build's segments without the bootloader, which
    stays the launcher's. IDF's blank OTA data stays in: it is how the launcher's own tools flash an
    application natively (boot the application, no probation), and it clears a probation an earlier
    install left unfinished."""
    boot = (int(flasher_args["bootloader"]["offset"], 16), flasher_args["bootloader"]["file"])
    return [row for row in layout["segments"] if (int(row["offset"], 16), row["file"]) != boot]


def build(folder, name, layout, launcher):
    """Write <name>.irisfw into a finished build folder; the build record's "launcher" entry."""
    label, recovery = _declared(launcher)
    folder = Path(folder)
    args = json.loads((folder / "flasher_args.json").read_text(encoding="utf-8"))
    table = (folder / args["partition-table"]["file"]).read_bytes()
    application = (folder / args["app"]["file"]).read_bytes()
    if int(args["partition-table"]["offset"], 16) != PARTITION_TABLE_OFFSET:
        raise ValueError("the partition table must be at 0x8000")
    offset, _ = application_partition(table.ljust(SECTOR, b"\xff"), label)
    if offset != int(layout["app_offset"], 16):
        raise ValueError(f"the build flashes the application at {layout['app_offset']}, not {label} at {offset:#x}")
    flash_size = int(layout["flash_size"].removesuffix("MB")) * 1024 * 1024
    data = package(table, application, label=label, release=application_version(application),
                   minimum_recovery_version=recovery, flash_size=flash_size)
    manifest = read(data)
    output = folder / f"{name}.irisfw"
    output.write_bytes(data)
    return {"package": FORMAT, "file": output.name, "bytes": len(data), "sha256": _sha256(data),
            "release": manifest["release"], "partition": label,
            "flash_segments": flash_segments(layout, args)}


def main(argv):
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[-1], file=sys.stderr)
        return 2
    manifest = read(Path(argv[1]).read_bytes())
    print(json.dumps(manifest, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
