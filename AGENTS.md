Global rules: also follow ~/agents/AGENTS.md (Johnny's shared rules for all agents).

# AGENTS.md

Voxman and Voxboy are a public MPC vocoder pair. MIT. `README.md` is the page for people. This file is the map and the rules.

- Voxman, UID `VXMN`, effect. The vocoder. `plugins/vocoder/`.
- Voxboy, UID `VXBY`, effect. It sends a carrier into Voxman. `plugins/carrier_send/`.

`plugin.json` in each plugin folder is the identity, including the arm32 and arm64 filenames. Version in both files is `1.0.0`.

## Layout

- `dsp/VocoderEngine.h` — the band vocoder, sibilance path, internal carrier, chorus.
- `dsp/CarrierLink.h` — the lock-free float32 sidechain. Voxboy writes, Voxman reads. Buses are 1–4.
- `plugins/vocoder/`, `plugins/carrier_send/` — SDK projects and skins.
- `tests/test_vocoder_dsp.cpp`, `tests/bench_vocoder.cpp`, `tests/test_vst_link.cpp`.
- `tools/build_all.sh`, `tools/run_tests.sh`, and the three Python art scripts.
- `screenshots/`, `docs/previews/`, `tested.json`, `LICENSE`, `NOTICE.md`.

## Build and test

Set `MPC_SDK` to a checkout of `inmusic-software/mpc-plugin-builder-sdk`. Both scripts stop if `$MPC_SDK/tools/build.py` is missing.

```bash
bash tools/build_all.sh
bash tools/run_tests.sh
```

`build_all.sh` draws the skins, builds both plugins native plus ARM32 plus ARM64, and writes one zip per plugin under `dist/`. The MPC folder names are `Stampman3000 - VST - Voxman` and `Stampman3000 - VST - Voxboy`.

`run_tests.sh` compiles the DSP test and the bench with `clang++` into `build_tests/`. The two-plugin link test and host_sim run only when `$MPC_SDK/.sdk-tools/host_sim` exists, and they need `plugins/vocoder/build/native/voxman.dylib` and `plugins/carrier_send/build/native/voxboy.dylib`. Without those, a green script has not checked the packaged plugins.

## Gotchas

- Leave UIDs `VXMN` and `VXBY` and the `.so` names alone. Saved MPC tracks find the plugin by uid.
- `CarrierLink.h` is the sidechain. Do not add a lock, a malloc, or a file read on that path. The two plugins have to keep agreeing on the slot layout.
- Voxman's `Auto` carrier falls back to the internal carrier when no Voxboy is sending. That fallback is the feature. Do not make `Auto` go silent.
- Do not allocate, lock, or print inside the audio render.
- `.gitignore` ignores `*.png` except `screenshots/*.png`. Skin PNGs under `plugins/` are build output.

## Release

Tag `v1.0.0` is already published.

- Ship both plugins, each with arm32 and arm64, from `tools/build_all.sh`.
- Do not commit `dist/`, `build/`, `build_tests/`, `*.zip`, `*.so`, or `*.dylib`.
- Never delete, replace, or re-upload a published release zip. A fix is a new version beside the old one, tagged on the commit that built it.
- A catalogue listing also follows the shared rules, including Gen2 in `pluginList-arm-64bit`.
- This repo is public. No home address, no personal email, no private files. Commits are `Stampman3000 <stampman3000@gmail.com>`. Do not rewrite history.
