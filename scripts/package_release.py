"""Package finished XiaoTai firmware builds into a release folder.

For every build folder (the firmware output of scripts/build.py) this checks that the
build came from the release commit and that its images agree with each other, then writes
one complete image per product, the way the BK7258 line of the firmware names its
downloads (version first, then the board and the image type):

  v<version>_<board>_merged.bin   bootloader, partition table and app merged
                                  from 0x0 up to the end of the last of them
  v<version>_<board>.irisfw       instead, for a board whose own system installs XiaoTai
                                  (board.json "launcher"): the build's install package
                                  (scripts/launcher_package.py), the partition table and the
                                  app; a merged image would overwrite that system

<board> and the names a download page shows come from the board package: board.json
"identity.release" gives "slug" (the board's key on a download page), "model" (the name
readers see) and "file" (the <board> of the file name). Releases are built on one ESP-IDF
line, "release_line" in components/tirtc_sdk/packages.json; a board whose board.json "idf"
does not list that line is released on the first line it lists. A build on another line is
refused, so there is one image per board and no line in its name.
The image ends where its last part ends: the flash size is not padded out.
  release-manifest.json                   identity of every product and file
  xiaotai-v<version>-flashing-guide.md    flashing guide (Chinese)
  xiaotai-v<version>-release-notes.md     release text (Chinese)

Every file name is ASCII: GitHub renames release attachments with other characters.
  SHA256SUMS.txt                          checksums of everything above

Nothing is flashed and nothing leaves this machine. The output is the same for the same
inputs: no timestamps, sorted keys.

Usage:
  python scripts/package_release.py --version 0.2.0-rc.1 --out <empty dir> \
      --level xiaotai-szpi-s3=A --level xiaotai-cores3-lite=B <build dir>...
"""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath, PureWindowsPath
import re
import struct
import subprocess
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import image_trailer  # noqa: E402
from flash_layout import flash_layout  # noqa: E402
import launcher_package  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
VERSION = re.compile(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-(rc\.[1-9][0-9]*|dev))?")
LEVELS = {
    "A": "实机回归",
    "B": "代表板验证加本板构建",
    "C": "仅构建",
}
# esp_chip_id_t values written into every ESP image header.
CHIP_IDS = {"esp32": 0x00, "esp32s2": 0x02, "esp32c3": 0x05, "esp32s3": 0x09, "esp32c2": 0x0C,
            "esp32c6": 0x0D, "esp32h2": 0x10, "esp32p4": 0x12, "esp32c61": 0x14, "esp32c5": 0x17,
            "esp32s31": 0x20}
RELEASES = "https://github.com/tangeai/xiaotai-esp32/releases"
WEB_FLASHER = "https://xiaotai.chat/web-flasher/"

# High nibble of image header byte 3, as esptool writes it for these chips.
FLASH_SIZE_CODES = {"1MB": 0, "2MB": 1, "4MB": 2, "8MB": 3, "16MB": 4, "32MB": 5, "64MB": 6, "128MB": 7}
# esp_image_header_t (24 bytes) up to max_chip_rev_full.
IMAGE_HEADER = struct.Struct("<BBBB4xxxxxHBHH")
APP_DESC_OFFSET = 0x20  # image header + first segment header
APP_DESC_MAGIC = 0xABCD5432
PARTITION = struct.Struct("<2sBBII16sI")
DATA_SUBTYPES = {0x00: "ota", 0x01: "phy", 0x02: "nvs", 0x03: "coredump", 0x04: "nvs_keys", 0x05: "efuse",
                 0x81: "fat", 0x82: "spiffs", 0x83: "littlefs"}
GENERATED_ROOTS = {"build", "managed_components"}
RELEASE_KEY = re.compile(r"[a-z0-9]+(?:[.-][a-z0-9]+)*")


class ReleaseError(ValueError):
    pass


def check(condition, message):
    if not condition:
        raise ReleaseError(message)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def text(field):
    return field.split(b"\0", 1)[0].decode("utf-8", "replace")


def revision(full):
    return f"v{full // 100}.{full % 100}"


def image_header(data, target, what):
    check(len(data) >= IMAGE_HEADER.size and data[0] == 0xE9, f"{what} is not an ESP image")
    _, _, mode, size_freq, chip, _, minimum, maximum = IMAGE_HEADER.unpack_from(data)
    check(target in CHIP_IDS, f"No ESP chip id known for target {target}")
    check(chip == CHIP_IDS[target], f"{what} was built for chip id {chip}, not {target}")
    return {"flash_size_code": size_freq >> 4, "min_rev_full": minimum, "max_rev_full": maximum}


def app_description(data, what):
    check(len(data) >= APP_DESC_OFFSET + 176, f"{what} is too short for an app description")
    desc = data[APP_DESC_OFFSET:APP_DESC_OFFSET + 176]
    check(struct.unpack_from("<I", desc)[0] == APP_DESC_MAGIC, f"{what} has no app description")
    return {"version": text(desc[16:48]), "project": text(desc[48:80]), "idf": text(desc[112:144]),
            "elf_sha256": desc[144:176].hex()}


def partitions(data):
    rows, end = [], None
    for at in range(0, len(data) - len(data) % 32, 32):
        entry = data[at:at + 32]
        if entry[:2] == b"\xaa\x50":
            _, kind, subtype, offset, size, label, _ = PARTITION.unpack(entry)
            rows.append({"label": text(label), "type": {0: "app", 1: "data"}.get(kind, hex(kind)),
                         "subtype": (DATA_SUBTYPES.get(subtype, hex(subtype)) if kind == 1
                                     else "factory" if subtype == 0 else hex(subtype)),
                         "offset": hex(offset), "size": size})
        elif entry[:2] == b"\xeb\xeb":
            check(entry[16:] == hashlib.md5(data[:at]).digest(), "Partition table checksum is wrong")
        elif entry == b"\xff" * 32:
            end = at
            break
        else:
            raise ReleaseError(f"Partition table has an unknown entry at {at:#x}")
    check(rows and end is not None, "Partition table is empty or not terminated")
    return rows


def git(repo, *args, data=None):
    process = subprocess.run(["git", "-C", str(repo), *args], input=data, capture_output=True)
    check(process.returncode == 0, f"git {' '.join(args)}: {process.stderr.decode(errors='replace').strip()}")
    return process.stdout


class Commit:
    """Read files of one commit; contents are fetched in one batch."""

    def __init__(self, repo, ref):
        self.repo = repo
        self.id = git(repo, "rev-parse", "--verify", f"{ref}^{{commit}}").decode().strip()
        listing = git(repo, "ls-tree", "-r", "-z", self.id).split(b"\0")
        self.blobs = {}
        for line in filter(None, listing):
            meta, path = line.split(b"\t", 1)
            mode, kind, blob = meta.split()
            if kind == b"blob":
                self.blobs[path.decode("utf-8")] = blob.decode()
        self.cache = {}

    def digests(self, paths):
        wanted = [p for p in paths if p not in self.cache]
        if wanted:
            out = git(self.repo, "cat-file", "--batch",
                      data="".join(self.blobs[p] + "\n" for p in wanted).encode())
            at = 0
            for path in wanted:
                header_end = out.index(b"\n", at)
                size = int(out[at:header_end].split()[2])
                body = out[header_end + 1:header_end + 1 + size]
                self.cache[path] = sha256(body)
                at = header_end + 2 + size
        return {p: self.cache[p] for p in paths}

    def read(self, path):
        check(path in self.blobs, f"{path} is not in commit {self.id[:12]}")
        return git(self.repo, "cat-file", "blob", self.blobs[path])


def downloaded_packages(commit):
    """Files of the official TiRTC packages the build downloads, with the SHA-256 the commit pins.

    The archives are not in the repository: scripts/fetch_tirtc.py unpacks them into
    components/tirtc_sdk/packages/. Their library and headers must equal the contract
    that packages.json names for them in the release commit.
    """
    table = json.loads(commit.read("components/tirtc_sdk/packages.json"))
    pinned = {}
    for line in table.get("lines", {}).values():
        for entry in line.get("packages", {}).values():
            if "path" not in entry:
                continue
            folder = "components/tirtc_sdk/packages/" + entry["path"].rsplit("/", 1)[-1]
            contract = json.loads(commit.read("components/tirtc_sdk/" + entry["contract"]))
            pinned[f"{folder}/lib/libTiRTC.a"] = contract["sha256"]
            for name, digest in contract["headers"].items():
                pinned[f"{folder}/include/tirtc/{name}"] = digest
    return pinned


def source_check(record, inputs_raw, commit):
    """Every build input inside the source tree must equal the file in the release commit,
    or, for a downloaded TiRTC package, the official file the commit pins."""
    check(sha256(inputs_raw) == record.get("input_manifest_sha256"),
          f"{record['name']}: build-inputs.json does not match its build record")
    inputs = json.loads(inputs_raw)
    built = record["build_dir"]
    flavour = PureWindowsPath if re.match(r"[A-Za-z]:[\\/]", built) else PurePosixPath
    folder = flavour(built)
    check(folder.parts[-3] == "build" and folder.parts[-2] == record["name"] and folder.name.startswith("sdk-firmware"),
          f"{record['name']}: build folder {built} is not <source>/build/<product>/sdk-firmware*")
    base = folder.parents[2]
    pinned = downloaded_packages(commit)
    checked, outside, downloaded, mismatched, untracked = {}, 0, 0, [], []
    for name, digest in inputs.items():
        path = flavour(name)
        try:
            relative = path.relative_to(base).as_posix()
        except ValueError:
            outside += 1
            continue
        if relative.split("/", 1)[0] in GENERATED_ROOTS:
            continue
        if relative in pinned:
            downloaded += 1
            if digest != pinned[relative]:
                mismatched.append(relative)
        elif relative in commit.blobs:
            checked[relative] = digest
        else:
            untracked.append(relative)
    for relative, expected in commit.digests(sorted(checked)).items():
        if checked[relative] != expected:
            mismatched.append(relative)
    for path, digest in record.get("compatibility", {}).get("inputs", {}).items():
        if path not in checked:
            if path not in commit.blobs or commit.digests([path])[path] != digest:
                mismatched.append(path)
    problems = [f"differs from the commit: {p}" for p in sorted(set(mismatched))]
    problems += [f"not in the commit: {p}" for p in sorted(untracked)]
    check(not problems, f"{record['name']} was not built from commit {commit.id[:12]}:\n  "
          + "\n  ".join(problems[:20]) + (f"\n  ... {len(problems) - 20} more" if len(problems) > 20 else ""))
    return {"inputs_matched": len(checked), "inputs_downloaded": downloaded, "inputs_outside_source": outside}


def read_build(folder, version, commit):
    folder = Path(folder).resolve()
    check((folder / "build-record.json").is_file(), f"{folder}: no build-record.json")
    record = json.loads((folder / "build-record.json").read_text(encoding="utf-8"))
    name, target = record.get("name"), record.get("target")
    check(record.get("stage") == "firmware" and "flash_layout" in record,
          f"{folder}: not a finished firmware build")
    # SDK builds name the application image after the product, as scripts/xiaotai_build_native.py does.
    layout = flash_layout(folder, target, app_name=f"{str(name).replace('-', '_')}.bin")
    check(layout == record["flash_layout"], f"{name}: flash files changed after the build")

    files = {row["file"]: (folder / row["file"]).read_bytes() for row in layout["segments"]}
    args = json.loads((folder / "flasher_args.json").read_text(encoding="utf-8"))
    sections = {key: args[key]["file"] for key in ("bootloader", "partition-table", "app")}
    app = files[sections["app"]]
    if "image_trailer" in record:
        # Data a unit carries behind the image: part of the application file, so of the merged image too.
        try:
            image_trailer.verify(app, record["image_trailer"])
        except ValueError as error:
            check(False, f"{name}: {error}")
    header = image_header(app, target, f"{name} app")
    boot = image_header(files[sections["bootloader"]], target, f"{name} bootloader")
    size_code = FLASH_SIZE_CODES.get(layout["flash_size"])
    check(boot["flash_size_code"] == size_code,
          f"{name}: bootloader header flash size does not match {layout['flash_size']}")
    desc = app_description(app, f"{name} app")
    check(desc["version"] == version,
          f"{name}: firmware says version {desc['version']!r}, release is {version!r} (PROJECT_VER in cmake/esp-idf-product/CMakeLists.txt)")
    # The ELF carries the APP image's name (SDK builds name both after the product).
    elf_name = Path(sections["app"]).with_suffix(".elf").name
    check((folder / elf_name).is_file(), f"{name}: no {elf_name} next to {sections['app']}")
    elf = (folder / elf_name).read_bytes()
    check(sha256(elf) == desc["elf_sha256"], f"{name}: {elf_name} is not the ELF of {sections['app']}")

    table = partitions(files[sections["partition-table"]])
    app_offset = layout["app_offset"]
    owner = next((row for row in table if row["type"] == "app" and row["offset"] == app_offset), None)
    check(owner is not None, f"{name}: no app partition starts at {app_offset}")
    check(len(app) <= owner["size"], f"{name}: app ({len(app)} bytes) exceeds partition {owner['label']}")

    check((folder / "build-inputs.json").is_file(), f"{folder}: no build-inputs.json")
    source = source_check(record, (folder / "build-inputs.json").read_bytes(), commit)
    # Builds name the product's board in boards/; products/<name>/product.json declares it.
    check(record.get("entry") == "sdk", f"{name}: only SDK builds can be released")
    product = json.loads(commit.read(f"products/{name}/product.json"))
    check(product.get("name") == name and product.get("board") == record["board"],
          f"{name} is not a product of {record['board']} in commit {commit.id[:12]}")
    # The manifest keeps the board's own model name and its short Chinese title; the name readers see in
    # the notes, the guide and on the release page is identity.release.model.
    board_manifest = f"boards/{record['board']}/board.json"
    board = json.loads(commit.read(board_manifest)) if board_manifest in commit.blobs else {}
    identity = board.get("identity", {})
    board_model = identity.get("profile_model") or record["board"]
    title = identity.get("title") or board_model
    names = release_names(identity.get("release"), board_manifest)
    check(("launcher" in record) == ("launcher" in board),
          f"{name}: {board_manifest} and the build disagree on the install package (\"launcher\"); "
          "build again with scripts/build.py")
    launcher = (read_launcher(folder, name, record["launcher"], app, files[sections["partition-table"]], app_offset)
                if "launcher" in record else None)

    config = record.get("config", {})
    return {
        "name": name, "line": record.get("idf_line"), "board": record["board"], "board_model": board_model,
        "board_lines": [line for line in board.get("idf", []) if isinstance(line, str)],
        "title": title, "target": target, **names,
        "record": record, "args": args,
        "layout": layout, "files": files, "sections": sections, "elf": elf, "header": header, "desc": desc,
        "partitions": table, "app_partition": owner, "source": source, "launcher": launcher,
        "partition_table_name": str(config.get("CONFIG_PARTITION_TABLE_CUSTOM_FILENAME")
                                    or config.get("CONFIG_PARTITION_TABLE_FILENAME") or "").strip('"') or None,
    }


def read_launcher(folder, name, entry, app, table, app_offset):
    """The build's install package (board.json "launcher"), checked to install exactly this build."""
    path = folder / str(entry.get("file", ""))
    check(path.is_file() and path.suffix == ".irisfw", f"{name}: no install package {entry.get('file')!r}")
    data = path.read_bytes()
    check(sha256(data) == entry.get("sha256"), f"{name}: {path.name} changed after the build")
    try:
        manifest = launcher_package.read(data)
    except (ValueError, KeyError, TypeError, zipfile.BadZipFile) as error:
        raise ReleaseError(f"{name}: {path.name}: {error}") from None
    parts = {item["kind"]: item for item in manifest["components"]}
    check(sorted(parts) == ["application", "partition_table"] and len(manifest["components"]) == 2,
          f"{name}: {path.name} must carry the partition table and the app, nothing else")
    application = parts["application"]
    check(application["sha256"] == sha256(app) and application["target_offset"] == int(app_offset, 16),
          f"{name}: {path.name} does not install this build's app at {app_offset}")
    check(parts["partition_table"]["sha256"] == sha256(table.ljust(launcher_package.SECTOR, b"\xff")),
          f"{name}: {path.name} does not carry this build's partition table")
    return {"data": data, "package": manifest["schema"], "partition": entry.get("partition"),
            "release": manifest["release"], "minimum_recovery_version": manifest["minimum_recovery_version"]}


def merged(build):
    rows = build["layout"]["segments"]
    end = max(int(row["offset"], 16) + row["bytes"] for row in rows)
    image = bytearray(b"\xff" * end)
    for row in rows:
        at = int(row["offset"], 16)
        image[at:at + row["bytes"]] = build["files"][row["file"]]
    return bytes(image)


def release_names(declared, where):
    """The names a board is released under: board.json "identity.release"."""
    check(isinstance(declared, dict), f"{where}: identity.release (slug, model, file) names the board's downloads; "
                                      "a board without it is not released")
    for key in ("slug", "file"):
        check(isinstance(declared.get(key), str) and RELEASE_KEY.fullmatch(declared[key]),
              f"{where}: identity.release.{key} is lower-case ASCII letters, digits, '-' and '.'")
    model = declared.get("model")
    check(isinstance(model, str) and model and model.strip() == model and "\n" not in model,
          f"{where}: identity.release.model is the name readers see")
    return {"slug": declared["slug"], "model": model, "file": declared["file"]}


def file_stem(build, version):
    return f"v{version}_{build['file']}"


def product_entry(build, level, version, written):
    record, layout, header = build["record"], build["layout"], build["header"]
    stem = file_stem(build, version)
    launcher = build["launcher"]
    if launcher:
        # The board's own system and bootloader stay: the release is the package it installs.
        full, files = None, {"package": (f"{stem}.irisfw", None, launcher["data"])}
    else:
        full = merged(build)
        files = {"merged": (f"{stem}_merged.bin", "0x0", full)}
    if written.get("elf"):
        files["elf"] = (f"debug/{stem}.elf", None, build["elf"])
    entry_files = {}
    for role, (name, offset, data) in files.items():
        written["files"][name] = data
        entry_files[role] = {"name": name, "bytes": len(data), "sha256": sha256(data),
                             **({"offset": offset} if offset else {})}
    # GitHub rewrites non-ASCII attachment names, so the file keeps its ASCII name and the
    # release page shows this label (gh release create "<file>#<label>").
    if launcher:
        entry_files["package"]["label"] = f"{build['model']} 安装包 v{version}"
    else:
        entry_files["merged"]["label"] = f"{build['model']} 固件 v{version}"
    nvs = [row for row in build["partitions"] if row["subtype"] == "nvs"]
    settings = build["args"].get("flash_settings", {})
    idf = record.get("idf_identity", {})
    app = build["files"][build["sections"]["app"]]
    return {
        "name": build["name"],
        "slug": build["slug"],
        "model": build["model"],
        "board": build["board"],
        "board_model": build["board_model"],
        "title": build["title"],
        "target": build["target"],
        "level": level,
        "chip_revision": {"min": revision(header["min_rev_full"]), "max": revision(header["max_rev_full"]),
                          "min_full": header["min_rev_full"], "max_full": header["max_rev_full"]},
        "flash": {"size": layout["flash_size"], "mode": settings.get("flash_mode"), "freq": settings.get("flash_freq")},
        "partition_table": {
            "name": build["partition_table_name"],
            "sha256": sha256(build["files"][build["sections"]["partition-table"]]),
            "app": {k: build["app_partition"][k] for k in ("label", "offset", "size")},
            "nvs": [{k: row[k] for k in ("label", "offset", "size")} for row in nvs],
            "partitions": build["partitions"],
        },
        **({"launcher": {key: launcher[key] for key in ("package", "partition", "release",
                                                        "minimum_recovery_version")}}
           if launcher else {"full_image_erases_nvs": any(int(row["offset"], 16) < len(full) for row in nvs)}),
        "idf": {"line": record.get("idf_line"), "version": idf.get("version"), "commit": idf.get("git_commit"),
                "app_reports": build["desc"]["idf"]},
        "tirtc_package": record.get("tirtc_package"),
        "sdk_sha256": record.get("sdk_sha256"),
        "sdkconfig_sha256": record.get("sdkconfig_sha256"),
        "dependencies_lock_sha256": record.get("dependencies_lock_sha256"),
        "input_manifest_sha256": record.get("input_manifest_sha256"),
        "elf_sha256": build["desc"]["elf_sha256"],
        "app": {"offset": layout["app_offset"], "bytes": len(app), "sha256": sha256(app)},
        "source_check": build["source"],
        "files": entry_files,
    }


def changelog_section(commit, version):
    base = version.split("-", 1)[0]
    lines = commit.read("CHANGELOG.md").decode("utf-8").splitlines()
    start = next((i for i, line in enumerate(lines)
                  if re.match(rf"## {re.escape(base)}(?![0-9.])", line)), None)
    check(start is not None, f"CHANGELOG.md has no section for {base}")
    if "-" not in version:
        check("未发布" not in lines[start], f"CHANGELOG.md still marks {base} as unreleased")
    end = next((i for i in range(start + 1, len(lines)) if lines[i].startswith("## ")), len(lines))
    return "\n".join(lines[start + 1:end]).strip()


def erase_note(product):
    return ("会清掉配网和绑定" if product["full_image_erases_nvs"]
            else "不覆盖 `nvs`，但会覆盖镜像范围内的其他数据")


def prerelease(version):
    return version.partition("-")[2].startswith("rc.")


def download_url(version, name):
    return f"{RELEASES}/download/v{version}/{name}"


def package_section(product):
    """How to install a launcher board's package with esptool: OTA data erased (the board then starts
    XiaoTai), the partition table and the app written; the bootloader and the board's own system stay."""
    table, launcher = product["partition_table"], product["launcher"]
    package = product["files"]["package"]
    folder = package["name"].removesuffix(".irisfw")
    app = table["app"]
    ota = next(row for row in table["partitions"] if row["type"] == "data" and row["subtype"] == "ota")
    esptool = f"esptool --chip {product['target']} -p <串口>"
    return [f"这块板出厂带自己的系统和引导程序，小钛装在它的应用分区 `{app['label']}`（`{app['offset']}`）。"
            f"发的是安装包，{package['bytes'] / 1048576:.1f} MB，`{launcher['package']}` 格式的 ZIP，"
            "里面只有分区表和小钛的应用镜像：板子自带的系统、引导程序和配网、绑定都不动。"
            "不要从 `0x0` 写完整镜像，那会把板子自带的系统一起覆盖掉。", "",
            "解开安装包，清掉 OTA 记录（板子就直接启动小钛），再写分区表和应用：", "",
            "```bash", f"python -m zipfile -e {package['name']} {folder}",
            f"{esptool} --after no-reset erase-region {ota['offset']} {ota['size']:#x}",
            f"{esptool} --before no-reset --after watchdog-reset -b 460800 write-flash "
            f"{launcher_package.PARTITION_TABLE_OFFSET:#x} {folder}/{launcher_package.TABLE_FILE} "
            f"{app['offset']} {folder}/{launcher_package.APPLICATION_FILE}", "```", ""]


def flashing_guide(manifest):
    packages = [product["model"] for product in manifest["products"] if "package" in product["files"]]
    first = []
    if len(packages) < len(manifest["products"]):
        first += ["每块开发板一个完整镜像，文件名是 `v<版本>_<开发板>_merged.bin`。"
                  "从 `0x0` 开始写，会清掉配网和绑定，写完要重新配网、重新绑定。", ""]
    if packages:
        first += ["出厂带自己系统的开发板（" + "、".join(packages) + "）发的是安装包 `v<版本>_<开发板>.irisfw`，"
                  "只装分区表和小钛，不动板子自带的系统，也不清配网和绑定，装法见那块板的一节。", ""]
    web = ("不想装 Python 的话，最省事的是用 Chrome 或 Edge 打开小钛网页烧录工具 "
           f"{WEB_FLASHER} ，选开发板和版本直接写入；也可以用乐鑫的网页烧录工具 esptool-js。"
           if not prerelease(manifest["version"]) else
           "不想装 Python 的话，用 Chrome 或 Edge 打开乐鑫的网页烧录工具 esptool-js。")
    out = [f"# 小钛 v{manifest['version']} 烧录说明", "",
           "## 先看这一条", "", *first,
           web + "步骤见仓库里的 `docs/快速开始.md`（“烧录”一节）。下面是命令行的做法。", "",
           "## 准备", "",
           "1. 安装 esptool：`pip install -U esptool`。下面的命令是 esptool 5 的写法；esptool 4 把 `write-flash` 写成 `write_flash`，也不认识 ESP32-S31。",
           "2. 用 USB 线把板子接到电脑，找到串口：Windows 是 `COM3` 这样的名字，Linux 是 `/dev/ttyACM0` 或 `/dev/ttyUSB0`，macOS 是 `/dev/cu.usbmodem…`。",
           "3. 核对下载的文件：Linux 和 macOS 运行 `sha256sum -c --ignore-missing SHA256SUMS.txt`（只核对下载了的文件）；Windows 在 PowerShell 里运行 "
           "`Get-FileHash <文件名>`，和 `SHA256SUMS.txt` 里的值比对。", ""]
    for product in manifest["products"]:
        files = product["files"]
        port = "<串口>"
        flash = f"esptool --chip {product['target']} -p {port} -b 460800 write-flash"
        about = (f"型号 {product['board_model']}，产品 `{product['name']}`，板卡 `{product['board']}`，芯片 {product['target']}"
                 f"（芯片版本 {product['chip_revision']['min']} 到 {product['chip_revision']['max']}），"
                 f"Flash {product['flash']['size']}。")
        if "package" in files:
            out += [f"## {product['model']}", "", about, "", *package_section(product)]
            continue
        out += [f"## {product['model']}", "",
                about + f"镜像 {files['merged']['bytes'] / 1048576:.1f} MB，{erase_note(product)}：", "",
                "```bash", f"{flash} 0x0 {files['merged']['name']}", "```", ""]
    out += ["## 烧完以后", "",
            "命令最后出现 `Hash of data verified.` 才算写入并核对成功，进度到 100% 不算。"
            "然后开发板重启，按仓库里的 `docs/快速开始.md` 配网和绑定。"
            "连不上串口时，按仓库里这块板的页面（`docs/开发板/`）进一次下载模式再烧。", ""]
    return "\n".join(out)


def guide_name(version):
    return f"xiaotai-v{version}-flashing-guide.md"


def notes_name(version):
    return f"xiaotai-v{version}-release-notes.md"


def release_notes(manifest, changes):
    version = manifest["version"]
    out = [f"# 小钛 v{version}", ""]
    base = version.partition("-")[0]
    if prerelease(version):
        out += [f"这是 v{base} 的预发布版本，供测试使用。测试通过后，用同一份代码发布正式版 v{base}。", ""]
    out += [changes, "", "## 固件", ""]
    out += ["下面每块开发板一份固件。按型号选，型号不同的板不能互用。点文件名直接下载。", ""]
    if not prerelease(version):
        out += [f"也可以不下载文件：用 Chrome 或 Edge 打开[小钛网页烧录工具]({WEB_FLASHER})，连上开发板，选这块板和版本直接烧录。", ""]
    out += [
            "| 开发板 | 型号 | 芯片 | ESP-IDF | 固件文件 | 大小 |",
            "| --- | --- | --- | --- | --- | --- |"]
    kinds = set()
    for product in manifest["products"]:
        kind = "package" if "package" in product["files"] else "merged"
        kinds.add(kind)
        image = product["files"][kind]
        out.append(f"| {product['model']} | {product['board_model']} | {product['target']} | "
                   f"{product['idf']['version'] or product['idf']['line']} | "
                   f"[`{image['name']}`]({download_url(version, image['name'])}) | "
                   f"{image['bytes'] / 1048576:.1f} MB |")
    how = (["完整镜像从 `0x0` 写入，会清掉配网和绑定"] if "merged" in kinds else []) +           (["`.irisfw` 是出厂带自己系统的开发板的安装包，只装分区表和小钛，不动那套系统，也不清配网和绑定"]
           if "package" in kinds else [])
    out += ["", "；".join(how) + "，烧录方法和注意事项见 "
            f"`{guide_name(manifest['version'])}`（烧录说明），文件校验和见 `SHA256SUMS.txt`。",
            f"源码提交 `{manifest['source']['commit']}`。", "",
            "## English", ""]
    if prerelease(version):
        out += [f"This is a pre-release of v{base} for testing.", ""]
    out += [f"XiaoTai v{version} ships one full firmware image per board, listed above; click a file name to download it. "
            "Write the image from offset `0x0`; this erases saved Wi-Fi and binding. "
            + ("Flash it in Chrome or Edge with the "
               f"[XiaoTai Web Flasher]({WEB_FLASHER}), or with esptool as described in "
               if not prerelease(version) else "Flash it with esptool-js or esptool as described in ")
            + f"`{guide_name(version)}`. The changes are described in Chinese above.", ""]
    if "package" in kinds:
        out[-2:-1] = [out[-2] + " A board that comes with a system of its own gets an installer package (`.irisfw`) "
                      "instead: it writes only the partition table and XiaoTai, and keeps that system, Wi-Fi and binding."]
    return "\n".join(out)


def package(builds, version, out, levels, commit, elf=False, allow_build_only=False):
    match = VERSION.fullmatch(version)
    check(match, f"Version {version!r} is not X.Y.Z, X.Y.Z-rc.N or X.Y.Z-dev")
    out = Path(out)
    check(not out.exists() or not any(out.iterdir()), f"{out} is not empty")
    loaded = [read_build(folder, version, commit) for folder in builds]
    names = [build["name"] for build in loaded]
    check(len(set(names)) == len(names),
          f"Same product given twice: {sorted({name for name in names if names.count(name) > 1})}")
    lines = json.loads(commit.read("components/tirtc_sdk/packages.json"))
    line_key = "release_line" if lines.get("release_line") else "default_line"
    release_line = lines[line_key]
    # A board that does not build on the release line is released on the first line it lists.
    def released_on(build):
        lines_of_board = build["board_lines"]
        return release_line if release_line in lines_of_board or not lines_of_board else lines_of_board[0]

    other = sorted(f"{build['name']} (ESP-IDF {build['line']})" for build in loaded if build["line"] != released_on(build))
    check(not other, f"Releases are built on ESP-IDF {release_line} "
                     f"({line_key} in components/tirtc_sdk/packages.json), a board without that line on the first "
                     f"line of its board.json \"idf\"; built on another line: {other}")
    for key in ("slug", "file"):
        users = {}
        for build in loaded:
            users.setdefault(build[key], []).append(f"{build['name']} ({build['board']})")
        shared = {value: names for value, names in sorted(users.items()) if len(names) > 1}
        check(not shared, f"One download per name: identity.release.{key} is used by more than one product: {shared}")
    unknown = sorted(set(levels) - set(names))
    check(not unknown, f"--level names products that were not given: {unknown}")
    build_only = sorted(name for name in names if levels.get(name, "C") == "C")
    check(allow_build_only or not build_only,
          f"Only verified (A or B) firmware is released; build-only: {build_only}. "
          "Pass --allow-build-only for a local trial package.")
    written = {"files": {}, "elf": elf}
    products = [product_entry(build, levels.get(build["name"], "C"), version, written)
                for build in sorted(loaded, key=lambda b: b["name"])]
    manifest = {"schema": 2, "version": version, "tag": f"v{version}",
                "prerelease": match[4] is not None, "idf_line": release_line,
                "source": {"commit": commit.id}, "levels": LEVELS, "products": products}
    texts = {
        "release-manifest.json": json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
        guide_name(version): flashing_guide(manifest),
        notes_name(version): release_notes(manifest, changelog_section(commit, version)),
    }
    for name, content in texts.items():
        written["files"][name] = content.encode("utf-8")
    # Checksums cover the attachments; debug/ stays with whoever packaged (its hash is in the manifest).
    sums = "".join(f"{sha256(data)}  {name}\n" for name, data in sorted(written["files"].items())
                   if not name.startswith("debug/"))
    written["files"]["SHA256SUMS.txt"] = sums.encode("utf-8")
    out.mkdir(parents=True, exist_ok=True)
    for name, data in written["files"].items():
        path = out / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    return manifest


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("builds", nargs="+", type=Path,
                        help="firmware build folders on the release line (build/<product>/sdk-firmware-idf<line>)")
    parser.add_argument("--version", required=True, help="X.Y.Z, X.Y.Z-rc.N or X.Y.Z-dev; must equal PROJECT_VER")
    parser.add_argument("--out", required=True, type=Path, help="new or empty output folder")
    parser.add_argument("--repo", type=Path, default=ROOT, help="source repository (default: this one)")
    parser.add_argument("--commit", default="HEAD", help="release commit the builds must come from")
    parser.add_argument("--level", action="append", default=[], metavar="PRODUCT=A|B|C",
                        help="validation level per product; products not named are C (build only)")
    parser.add_argument("--allow-build-only", action="store_true", help="also package level C products")
    parser.add_argument("--elf", action="store_true",
                        help="keep the ELF files under debug/ for crash decoding (not an attachment)")
    args = parser.parse_args(argv)
    levels = {}
    for item in args.level:
        name, _, level = item.partition("=")
        if level not in LEVELS or not name:
            parser.error(f"--level {item}: expected PRODUCT=A, PRODUCT=B or PRODUCT=C")
        levels[name] = level
    try:
        manifest = package(args.builds, args.version, args.out, levels, Commit(args.repo, args.commit),
                           elf=args.elf, allow_build_only=args.allow_build_only)
    except ReleaseError as error:
        print(f"Release check failed: {error}", file=sys.stderr)
        return 1
    for product in manifest["products"]:
        image = product["files"].get("merged") or product["files"]["package"]
        print(f"{product['name']} (ESP-IDF {product['idf']['version']}): level {product['level']}, "
              f"{image['name']} "
              f"({product['source_check']['inputs_matched']} source inputs match {manifest['source']['commit'][:12]})")
    print(f"Wrote {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
