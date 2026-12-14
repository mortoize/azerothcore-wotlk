"""Reject absent, failed or skipped mandatory regressions in GoogleTest XML."""

import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[2]
required = set((root / "apps/ci/mortoize-required-regressions.txt").read_text().splitlines())
cases = ET.parse(sys.argv[1]).getroot().findall(".//testcase")
executed = set()
failed = []
skipped = []
disabled = []
for case in cases:
    name = case.attrib["classname"] + "." + case.attrib["name"]
    if case.find("failure") is not None or case.find("error") is not None:
        failed.append(name)
    elif case.find("skipped") is not None:
        skipped.append(name)
    elif case.attrib.get("status") == "notrun":
        disabled.append(name)
    elif case.attrib.get("status") == "run":
        executed.add(name)
missing = sorted(required - executed)
print(json.dumps({"reported": len(cases), "passed": len(executed),
                  "failed": failed, "skipped_count": len(skipped), "disabled_count": len(disabled),
                  "mandatory_count": len(required), "mandatory_not_passed": missing}, indent=2))
if not cases or not required or missing or failed:
    raise SystemExit(1)
