"""Check that every committed dependency lock was solved from the manifests in the tree.

The IDF component manager stores a manifest_hash in each lock: a digest of the
idf_component.yml of every local component in the project (main, made from
profiles/<product>-native.yml, and each selected component directory). A build whose
manifests digest differently does not use the lock as it is: it solves again, keeping
the locked versions of direct dependencies only, so indirect dependencies move to their
newest release (esp-dl 3.3.16 broke esp-sr that way in 12-2026).

profiles/dependency-locks/manifest-inputs.json records, per lock, the manifests it was
solved from and the manifest_hash the resolver gave them. The host tests compare it with
the tree, so a manifest edit without a lock refresh fails there, not in a clean build.

    python scripts/dependency_lock_inputs.py           # check
    python scripts/dependency_lock_inputs.py --write   # record, after adopting reviewed locks

Refresh a lock with python scripts/build.py <board> [--idf <line>] --resolve-only: the
build stops at the lock comparison and names the resolved lock; review the diff, copy it
over the committed lock, then record with --write.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys

import sdk_selection
import xiaotai_build as common
import xiaotai_build_native as native

RECORD = Path("profiles/dependency-locks/manifest-inputs.json")
REFRESH = ("re-solve it (python scripts/build.py <board> [--idf <line>] [--variant <name>] --resolve-only), "
           "review the diff, adopt the build directory's lock, then run "
           "python scripts/dependency_lock_inputs.py --write")


def digest(document):
    """The parsed manifest, in its own key order: comments and layout do not count,
    as they do not for the resolver."""
    text = json.dumps(document, ensure_ascii=False, separators=(",", ":"))
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def manifest_inputs(root, lock, main, components, local_names):
    """The manifests one lock is solved from, in build order: main first."""
    yaml = common.load_yaml()
    document = yaml.safe_load((root / main).read_text(encoding="utf-8"))
    if local_names:
        # The build points these at vendor/ (write_component_manifest); the lock says where.
        locked = common.read_dependency_lock(root / lock)["dependencies"]
        for name in (name for name in document["dependencies"] if name in local_names):
            path = locked.get(name, {}).get("source", {}).get("path")
            if not isinstance(path, str):
                raise ValueError(f"{lock}: local component {name} has no locked path")
            # Locked local paths are relative to build/<product>/<entry>/.
            document["dependencies"][name]["override_path"] = Path(
                os.path.normpath(Path("build/product/entry") / path)).as_posix()
    result = {main.as_posix(): digest(document)}
    for directory in components:
        manifest = root / directory / "idf_component.yml"
        if manifest.is_file():
            result[manifest.relative_to(root).as_posix()] = digest(
                yaml.safe_load(manifest.read_text(encoding="utf-8")))
    return result


def expected(root):
    """Every committed lock of every product and line: {lock path: manifests}."""
    result = {}
    for item in common.variants(root):
        name = item["name"]
        product = sdk_selection.load_product(root / "products" / name / "product.json")
        builds = [(None, product)] + [(variant, sdk_selection.apply_variant(product, variant))
                                      for variant, spec in sorted(product.get("variants", {}).items())
                                      if spec.get("without")]
        for line in common.sdk_lines(root)["lines"]:
            profile = native.profile_path(root, name, line=line)
            if not profile.is_file():
                continue
            local = sorted(json.loads(profile.read_text(encoding="utf-8")).get("vendor_hashes", {}))
            main = Path("profiles") / f"{name}{native.line_suffix(line, root)}-native.yml"
            for variant, selected in builds:
                lock = native.dependency_lock_path(root, name, variant, line=line)
                if not lock.is_file():
                    continue  # A variant without its own lock on this line is not built there.
                components = sdk_selection.plan(root, selected)["components"].values()
                key = lock.relative_to(root).as_posix()
                result[key] = manifest_inputs(root, lock.relative_to(root), main, components, local)
    return result


def locked_hash(root, lock):
    return common.read_dependency_lock(root / lock)["manifest_hash"]


def read_record(root):
    path = root / RECORD
    return json.loads(path.read_text(encoding="utf-8"))["locks"] if path.is_file() else {}


def changes(old, new):
    words = [f"changed {path}" for path in new if path in old and old[path] != new[path]]
    words += [f"added {path}" for path in new if path not in old]
    words += [f"removed {path}" for path in old if path not in new]
    if not words and list(old) != list(new):
        words.append("component order")
    return ", ".join(words)


def check(root=common.ROOT):
    """Problems, one sentence each; empty when every lock matches its manifests."""
    root = Path(root)
    record, current = read_record(root), expected(root)
    on_disk = {path.relative_to(root).as_posix() for path in (root / "profiles/dependency-locks").rglob("*.lock")}
    problems = [f"{lock}: no product or line builds with this lock" for lock in sorted(on_disk - set(current))]
    for lock, manifests in sorted(current.items()):
        entry = record.get(lock)
        if entry is None:
            problems.append(f"{lock}: its manifests are not recorded; run python scripts/dependency_lock_inputs.py "
                            "--write once the reviewed lock is in place")
        elif list(entry["manifests"].items()) != list(manifests.items()):
            problems.append(f"{lock} was solved from other manifests ({changes(entry['manifests'], manifests)}): "
                            f"a clean build would solve again; {REFRESH}")
        elif entry["manifest_hash"] != locked_hash(root, lock):
            problems.append(f"{lock} was replaced without recording its manifests; "
                            "run python scripts/dependency_lock_inputs.py --write")
    problems += [f"{RECORD.as_posix()}: {lock} has no lock" for lock in sorted(set(record) - set(current))]
    return problems


def write(root=common.ROOT):
    root = Path(root)
    record, current = read_record(root), expected(root)
    locks = {}
    for lock, manifests in sorted(current.items()):
        manifest_hash = locked_hash(root, lock)
        old = record.get(lock)
        if old is not None and list(old["manifests"].items()) != list(manifests.items()) \
                and old["manifest_hash"] == manifest_hash:
            raise ValueError(f"{lock}: the manifests changed ({changes(old['manifests'], manifests)}) but the lock "
                             f"still carries the manifest_hash it was solved with; {REFRESH}")
        locks[lock] = {"manifest_hash": manifest_hash, "manifests": manifests}
    text = json.dumps({"about": "Manifests each lock was solved from: scripts/dependency_lock_inputs.py",
                       "locks": locks}, ensure_ascii=False, indent=1) + "\n"
    (root / RECORD).write_text(text, encoding="utf-8", newline="\n")
    return locks


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--write", action="store_true", help="record the manifests of the committed locks")
    args = parser.parse_args(argv)
    try:
        if args.write:
            print(f"Recorded the manifests of {len(write())} locks in {RECORD.as_posix()}")
            return 0
        problems = check()
    except (ValueError, OSError, sdk_selection.SelectionError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    for problem in problems:
        print(problem, file=sys.stderr)
    if not problems:
        print("Every dependency lock matches the manifests it was solved from")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
