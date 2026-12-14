"""Check out the reviewed module commits for the Mortoize core build."""

import json
from pathlib import Path
import subprocess


def git(*args):
    return subprocess.check_output(["git", *args], text=True).strip()


root = Path(__file__).resolve().parents[2]
lock = json.loads((root / "doc/mortoize/paired-modules.json").read_text())
evidence = {"core": git("-C", str(root), "rev-parse", "HEAD"), "modules": []}
for module in lock["modules"]:
    destination = root / "modules" / module["name"]
    if destination.exists():
        raise SystemExit(f"Module path already exists: {destination}")
    git("init", str(destination))
    git("-C", str(destination), "remote", "add", "origin", module["repository"])
    git("-C", str(destination), "fetch", "--depth=1", "origin", module["commit"])
    git("-C", str(destination), "checkout", "--detach", "FETCH_HEAD")
    actual = git("-C", str(destination), "rev-parse", "HEAD")
    if actual != module["commit"]:
        raise SystemExit(f"Source mismatch: {module['name']}")
    evidence["modules"].append({**module, "checked_out_commit": actual})
(root / "paired-sources.json").write_text(json.dumps(evidence, indent=2) + "\n")
