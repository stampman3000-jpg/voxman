#!/bin/bash
# Build & package MPC Vocoder (Vcod) and Carrier Send (CSnd) via official Akai MPC Plugin SDK.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MPC_SDK="${MPC_SDK:-}"

if [ ! -f "$MPC_SDK/tools/build.py" ]; then
  echo "ERROR: Set MPC_SDK to a checkout of https://github.com/inmusic-software/mpc-plugin-builder-sdk" >&2
  exit 1
fi
echo "== 1/4: Generating UI artwork & MPC skins =="
python3 "$ROOT/tools/gen_ui_assets.py"
python3 "$ROOT/tools/gen_skins.py"
python3 "$ROOT/tools/render_preview.py"

echo "== 2/4: Building Vocoder (native + ARM32 + ARM64 + validate) =="
python3 "$MPC_SDK/tools/build.py" "$ROOT/plugins/vocoder"

echo "== 3/4: Building Carrier Send (native + ARM32 + ARM64 + validate) =="
python3 "$MPC_SDK/tools/build.py" "$ROOT/plugins/carrier_send"

echo "== 4/4: Packaging deployable ZIPs =="
mkdir -p "$ROOT/dist"
python3 "$MPC_SDK/tools/package.py" "$ROOT/plugins/vocoder" --out "$ROOT/dist"
python3 "$MPC_SDK/tools/package.py" "$ROOT/plugins/carrier_send" --out "$ROOT/dist"

ls -lh "$ROOT/dist"/*.zip
