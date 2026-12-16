# AGENTS.md

Voxman and Voxboy are a public MPC vocoder pair. MIT. `README.md` is the page for people. This file is the map and the rules.

- Voxman, UID `VXMN`, effect. The vocoder. `plugins/vocoder/`.
- Voxboy, UID `VXBY`, effect. It sends a carrier into Voxman. `plugins/carrier_send/`.

Each plugin's `plugin.json` holds its identity and the arm32 and arm64 filenames. Keep the two versions in step.

## Layout

- `dsp/VocoderEngine.h` — the band vocoder, sibilance path, internal carrier, chorus.
- `dsp/CarrierLink.h` — the lock-free float32 sidechain. Voxboy writes, Voxman reads. Buses are 1–4.
- `plugins/vocoder/`, `plugins/carrier_send/` — SDK 1.2 projects, skins (`TUI.json`, `Q-Links.json`, `GUI-Popout.json`), and Factory preset manifests (`presets/presets.json`).
- `tests/test_vocoder_dsp.cpp`, `tests/bench_vocoder.cpp`, `tests/test_vst_link.cpp`, `tests/test_qlinks.py`.
- `tools/build_all.sh`, `tools/run_tests.sh`, `tools/ci_release_check.py`, `tools/desktop.py`, and the Python art/skin scripts.
- `screenshots/`, `tested.json`, `LICENSE`, `NOTICE.md`.

## Build and test

Set `MPC_SDK` to a checkout of `inmusic-software/mpc-plugin-builder-sdk` **v1.2**. Both scripts stop if `$MPC_SDK/tools/build.py` is missing.

```bash
export MPC_SDK=/path/to/mpc-plugin-builder-sdk-1.2
bash tools/build_all.sh
bash tools/run_tests.sh
```

`build_all.sh` draws the touch skins, builds native libraries, generates `GUI-Popout.json` via `tools/desktop.py`, builds both plugins for native + ARM32 + ARM64 + unsigned `macOS-arm64`/`macOS-intel64` with Factory `.xpl` presets, runs `validate.py --strict`, `presets.py check`, and `preview_ui.py`, and writes combined SDK zips (`--allow-unsigned-desktop`) under `dist/`. The MPC folder names are `Stampman3000 - VST - Voxman` and `Stampman3000 - VST - Voxboy`.

Effects have no Program Edit panel (no `GUI-ProgramEdit.json`) and do not use Sounds mode tiles or Track Edit icons (no `browser_images/`). Factory presets live in `plugins/*/presets/presets.json` and build into `Presets/*.xpl`; do not reintroduce `addProgram` calls.

`run_tests.sh` compiles the DSP test and the bench with `clang++` into `build_tests/`. The two-plugin link test and host_sim run only when `$MPC_SDK/.sdk-tools/host_sim` exists, and they need `plugins/vocoder/build/native/voxman.dylib` and `plugins/carrier_send/build/native/voxboy.dylib`. Without those, a green script has not checked the packaged plugins.

## Gotchas

- Leave UIDs `VXMN` and `VXBY` and the `.so` names alone. Saved MPC tracks find the plugin by uid.
- `CarrierLink.h` is the sidechain. Do not add a lock, a malloc, or a file read on that path. The two plugins have to keep agreeing on the slot layout.
- Voxman's `Auto` carrier falls back to the internal carrier when no Voxboy is sending. That fallback is the feature. Do not make `Auto` go silent.
- Do not allocate, lock, or print inside the audio render.
- `.gitignore` ignores `*.png` except `screenshots/*.png`. Skin PNGs under `plugins/` are build output.

## Release

- Build both plugins with `tools/build_all.sh`. To produce the per-arch Open MPC catalogue zips (with unsigned `macOS-arm64` and `macOS-intel64` bundles injected into `portable/<plugin folder>/` and `SHA256SUMS` refreshed) and run `catalog_check.py --catalog --require-portable`, point `OPEN_MPC` at the Open MPC checkout and run `python3 tools/ci_release_check.py --repo stampman3000-jpg/voxman --license MIT plugins/vocoder plugins/carrier_send`.
- Effects do not ship `browser_images/soundsmode.png` or `trackedit.png`.
- For folder-only MPC deploy zips, package each built SDK plugin folder separately for Gen1 with `file32` only and Gen2 with `file64` only. Keep numeric `X.Y.Z` and the original four-character UID in `plugin.json`. Keep `.sh` and `.DS_Store` out of the zips.
- Do not commit `dist/`, `build/`, `build_tests/`, `*.zip`, `*.so`, or `*.dylib`.
- Never delete, replace, or re-upload a published release zip. A fix is a new version beside the old one, tagged on the commit that built it.
- Catalogue releases need public source, documented build flags and both architectures. Use `pluginList-arm-64bit` for Gen2 legacy registration.
- Ask Johnny before MPC access, pushes, remote changes, tags, releases, PRs or any public action.
- This repo is public. No home address, no personal email, no private files. Commits are `Stampman3000 <stampman3000@gmail.com>`. Do not rewrite history.
