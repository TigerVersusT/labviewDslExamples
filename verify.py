"""Verify the downloaded files without LabVIEW or third-party packages."""
from pathlib import Path
from hashlib import sha256
import sys

root = Path(__file__).resolve().parent
rows = (root / "SHA256SUMS.txt").read_text(encoding="utf-8").splitlines()
errors = []
for row in rows:
    digest, name = row.split("  ", 1)
    path = (root / name).resolve()
    if not path.is_relative_to(root) or not path.is_file():
        errors.append(f"Missing or invalid path: {name}")
    elif sha256(path.read_bytes()).hexdigest() != digest:
        errors.append(f"Changed: {name}")
listed = [row.split("  ", 1)[1] for row in rows]
if len(set(listed)) != len(listed):
    errors.append("Duplicate entries")
for case in ("state-machine", "producer-consumer", "qmh", "jki-style", "csm-style", "dqmh-style"):
    for item in ("main.cdsl.c", "panel.lvqml", "app.project.json", "README.md"):
        if "frameworks/" + case + "/" + item not in listed:
            errors.append("Incomplete " + case)
for item in ("af/One.lvasm", "af/Family.lvasm", "af/Recover6.lvasm", "af/offset/Recover6.lvasm",
             "dqmh-existing/Twins.lvasm", "dqmh-existing/Twins.json", "ENGLISH.md", "README.md"):
    if "frameworks/" + item not in listed:
        errors.append("Missing " + item)
if not rows or errors:
    sys.exit("\n".join(errors) or "Empty manifest")
print(f"PASS: {len(rows)} files")
