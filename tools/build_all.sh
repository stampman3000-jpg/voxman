#!/bin/bash
# Build & package Voxman (VXMN) and Voxboy (VXBY) via Akai MPC Plugin Builder SDK 1.2.
# Builds native + ARM32 + ARM64 + unsigned macOS-arm64/macOS-intel64 desktop bundles + Factory XPLs.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
export MPC_SDK="${MPC_SDK:-}"
export PYTHONDONTWRITEBYTECODE=1

if [ ! -f "$MPC_SDK/tools/build.py" ]; then
  echo "ERROR: Set MPC_SDK to a checkout of https://github.com/inmusic-software/mpc-plugin-builder-sdk (v1.2)" >&2
  exit 1
fi

TOOLS="$MPC_SDK/tools"
DESKTOP="macOS-arm64,macOS-intel64"
PROJECTS=("$ROOT/plugins/vocoder" "$ROOT/plugins/carrier_send")

echo "== 1/6: Generating UI artwork & MPC touch skins =="
python3 "$ROOT/tools/gen_ui_assets.py"
python3 "$ROOT/tools/gen_skins.py"

echo "== 2/6: Building native libraries for parameter maps & desktop layouts =="
for proj in "${PROJECTS[@]}"; do
  python3 "$TOOLS/build.py" "$proj" --target native --no-presets --no-validate
done

echo "== 3/6: Generating MPC desktop popout layouts (GUI-Popout.json) =="
python3 "$ROOT/tools/desktop.py"

echo "== 4/6: Building Voxman & Voxboy (native + ARM32 + ARM64 + macOS arm64/intel64 + Factory XPLs) =="
for proj in "${PROJECTS[@]}"; do
  python3 "$TOOLS/build.py" "$proj" --desktop --desktop-platforms "$DESKTOP" --mac-sign none --no-validate
done

# Verify all four libraries exist, are plugin-relative, and have no symlinks.
for proj in "${PROJECTS[@]}"; do
  python3 - "$proj" "$DESKTOP" <<'PY'
import json
from pathlib import Path
import sys

project = Path(sys.argv[1])
source = json.loads((project / "plugin.json").read_text(encoding="utf-8"))
bundle = project / "build" / f"{source['manufacturer']} - VST - {source['name']}"
manifest = json.loads((bundle / "plugin.json").read_text(encoding="utf-8"))
for key in ("file32", "file64", *sys.argv[2].split(",")):
    if not manifest.get(key):
        raise SystemExit(f"{bundle.name}: missing {key} in built plugin.json")
    path = Path(manifest[key])
    if (path.is_absolute() or ".." in path.parts or not (bundle / path).exists()
            or any((bundle / member).is_symlink() for member in (path, *path.parents))):
        raise SystemExit(f"{bundle.name}: {key} must refer to a real plugin-relative library")
if any(path.is_symlink() for path in bundle.rglob("*")):
    raise SystemExit(f"{bundle.name}: symlink in shared plugin folder")
print(f"OK: verified {', '.join(('file32', 'file64', *sys.argv[2].split(',')))} in {bundle.name}")
PY
done

echo "== 5/6: Validating skins, presets & previews =="
for proj in "${PROJECTS[@]}"; do
  python3 "$TOOLS/validate.py" "$proj" --strict
  python3 "$TOOLS/presets.py" check "$proj"
  python3 "$TOOLS/preview_ui.py" "$proj"
done

echo "== 6/6: Packaging combined SDK ZIPs (--allow-unsigned-desktop) =="
mkdir -p "$ROOT/dist"
for proj in "${PROJECTS[@]}"; do
  python3 "$TOOLS/package.py" "$proj" --allow-unsigned-desktop --out "$ROOT/dist"
done

ls -lh "$ROOT/dist"/*.zip
