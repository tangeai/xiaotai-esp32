# SPDX-License-Identifier: MIT
import json
import subprocess
import sys
from pathlib import Path


# What the firmware knows of the board's identity; "title" and "release" name it for readers and downloads.
RUNTIME_IDENTITY = ("model", "revision", "profile_model", "profile_chip")
manifest = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
board = json.loads(subprocess.check_output([sys.argv[2]], text=True))
expected = {key: manifest[key] for key in ("identity", "memory", "parts")}
expected["identity"] = {key: value for key, value in manifest["identity"].items() if key in RUNTIME_IDENTITY}
if board != expected:
    sys.exit(f"Xmini manifest and runtime parts differ: {board!r}")
