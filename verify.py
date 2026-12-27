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
if not rows or errors:
    sys.exit("\n".join(errors) or "Empty manifest")
print(f"PASS: {len(rows)} files")
