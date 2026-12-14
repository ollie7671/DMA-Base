"""Verify the vendored subset against its pinned per-file SHA-256 manifest."""
from pathlib import Path
import hashlib
import json

root = Path(__file__).resolve().parents[1] / "vendor" / "abcurves"
manifest = json.loads((root / "SOURCE.json").read_text())
for name, expected in manifest["files"].items():
    path = root / name
    if root.resolve() not in path.resolve().parents:
        raise SystemExit(f"Invalid manifest path: {name}")
    actual = hashlib.sha256(path.read_bytes()).hexdigest()
    if actual != expected:
        raise SystemExit(f"ABCurves hash mismatch: {name}")
print(f'PASS: {len(manifest["files"])} upstream files at {manifest["commit"]}')
