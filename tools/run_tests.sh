#!/bin/bash
# Full validation suite for MPC Vocoder + Carrier Send: DSP tonal selectivity, sidechain link, benchmark, host_sim.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MPC_SDK="${MPC_SDK:-}"
TMP="$ROOT/build_tests"
mkdir -p "$TMP"

echo "== Q-Link map validation =="
python3 "$ROOT/tests/test_qlinks.py"

echo "== 1/4: DSP Tonal Selectivity, Sibilance, Internal Carrier & Ring Link Suite =="
clang++ -std=c++17 -O2 -Wall -Wextra "$ROOT/tests/test_vocoder_dsp.cpp" -o "$TMP/test_vocoder_dsp"
"$TMP/test_vocoder_dsp"

echo ""
echo "== 2/4: Desktop CPU Benchmark =="
clang++ -std=c++17 -O3 -Wall -Wextra "$ROOT/tests/bench_vocoder.cpp" -o "$TMP/bench_vocoder"
"$TMP/bench_vocoder"

if [ -x "$MPC_SDK/.sdk-tools/host_sim" ]; then
  echo ""
  echo "== 3/5: End-to-End Two-Plugin VST2 Sidechain Link Test =="
  clang++ -std=c++17 -O2 -Wall -Wextra -I"$MPC_SDK/framework" "$ROOT/tests/test_vst_link.cpp" -o "$TMP/test_vst_link"
  "$TMP/test_vst_link" \
    "$ROOT/plugins/vocoder/build/native/voxman.dylib" \
    "$ROOT/plugins/carrier_send/build/native/voxboy.dylib"

  echo ""
  echo "== 4/5: Official Akai SDK host_sim — Voxman =="
  "$MPC_SDK/.sdk-tools/host_sim" "$ROOT/plugins/vocoder/build/native/voxman.dylib" test \
    --wav "$TMP/vocoder_test.wav"

  echo ""
  echo "== 5/5: Official Akai SDK host_sim — Voxboy =="
  "$MPC_SDK/.sdk-tools/host_sim" "$ROOT/plugins/carrier_send/build/native/voxboy.dylib" test \
    --wav "$TMP/carrier_send_test.wav"
fi
