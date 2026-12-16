# Changelog

All notable changes to **Voxman** (`VXMN`) and **Voxboy** (`VXBY`) are documented in this file.

## 1.1.0 — 2026-12-16

### Added
- **MPC Plugin Builder SDK 1.2 migration** (`"sdk-version": "1.2"` on both plugins).
- **MPC Desktop (macOS) support:** unsigned `macOS-arm64` and `macOS-intel64` VST2 bundles packaged inside both the Open MPC catalogue zips and combined SDK zips, with dedicated `GUI-Popout.json` layouts (Voxman tabbed `Voxman` / `CARRIER`; Voxboy single-canvas) and sized art.
- **Factory `.xpl` presets:** migrated all 16 Voxman and 4 Voxboy built-in programs into `presets/presets.json` (`Presets/001-Factory-*.xpl` …) and removed `addProgram` calls per SDK 1.2 rules.
- **MPC Sample Knob FX mappings:** added `shortName`, `knobs`, and `shiftKnobs` to both `plugin.json` manifests for MPC Sample firmware v1.4.0+.

### Changed
- **Touch UI accessibility cleanup:** widened Voxman vertical faders from 44 px to 48 px (`>= 48 × 48` touch target minimum), bumped status readout labels from 17/19/21 px to 22 px, and fixed the Page 1 Output knob strip frame size mismatch (`72 × 72`).
- Preserved all parameter IDs, indices, ranges, defaults, choices, `Q-Links.json` mappings, DSP math, and legacy VST2 state chunk recall byte-for-byte.

## 1.0.1 — 2026-12-02

### Changed
- Reordered Voxman Key 1 Screen Mode Q-Links to match the panel layout and gave Voxman one Q-Link page per screen.
- Grouped Voxman and Voxboy Program Mode Q-Links by column.

## 1.0.0 — 2026-11-20

### Added
- Initial public release of **Voxman** (8/12/16/20-band 4-pole TPT vocoder with internal carrier and BBD chorus) and **Voxboy** (4-bus lock-free float32 sidechain carrier sender).
