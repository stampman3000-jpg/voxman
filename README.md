# Voxman & Voxboy — Vocoder Suite for Akai MPC (v1.0.1)

[![MPC Plugins](https://mpcplugins.github.io/badge/voxman.svg)](https://thediskking.com/plugins/voxman/)
[![MPC Plugins](https://mpcplugins.github.io/badge/voxboy.svg)](https://thediskking.com/plugins/voxboy/)
[![CI](https://github.com/stampman3000-jpg/voxman/actions/workflows/ci.yml/badge.svg)](https://github.com/stampman3000-jpg/voxman/actions/workflows/ci.yml)

![Voxman](screenshots/voxman.png)
![Voxboy](screenshots/voxboy.png)

**Voxman** (`UID: VXMN`) is an **8 / 12 / 16 / 20-band 4-pole TPT vocoder**, paired with **Voxboy** (`UID: VXBY`), a lock-free **float32 sidechain carrier transmitter** for Akai MPC Standalone (32-bit ARM32 & 64-bit ARM64, MPC OS 3.10.1+), built on the official Akai MPC Plugin Builder SDK.

Licensed under the **MIT License** — see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md).

## Package Contents
- **`Stampman3000 - VST - Voxman`**: Insert effect on your vocal, drum loop, or modulator track (42 parameters, 16 factory presets, one Q-Link page per screen).
- **`Stampman3000 - VST - Voxboy`**: Insert effect on your external synth, pad, or audio carrier track — streams float32 audio over 4 selectable buses directly into **Voxman**, with a hardware **`Track Out: Thru | Mute`** send-only rocker switch.

## Key Features
- **True Tonal Formant Separation (36–55 dB adjacent-band isolation):**
  - Cascaded **4-pole (`24 dB/oct`) zero-delay TPT SVF bandpass banks** with alternating band polarity, live **Formant Shift (`-12..+12 st`)**, **Focus / Q**, and **Spectral Tilt**.
  - **Vocal Pre-Emphasis + Auto-Level AGC + Noise Gate + Unvoiced Sibilance Detector (`S/T/F/K/SH`)** so vocals and percussion transients cut right through.
  - **16 Factory Presets** + **Dual-BBD Ensemble Chorus** + **Stereo Band Spread**.
- **Built-In Internal Carrier (`Auto | External | Internal | Both`):**
  - **`Auto` (default):** Automatically locks onto **Voxboy** on matching bus (`1–4`), and seamlessly falls back to the built-in **Saw Stack / VP Strings / Major 7th / Minor 9th / Pitch-Tracked Robot** carrier when no send is active.
- **Lock-Free Float32 Shared-Memory Sidechain (`CarrierLink.h`):**
  - Uses direct `/dev/shm` lock-free float32 slots with exact 1-block `samplePos` lock during playback plus automatic live fallback when stopped or looping.
- **1979 Walnut-Cheek Hardware UI (`1280 × 628`)**:
  - Live 12-band glowing LED Formant Spectrum Analyzer, tactile vertical faders, silver-cap fluted knobs, and one Q-Link page per screen (`Voxman` on Key 1, `CARRIER` on Key 2).

## Measured MPC One (Gen1 ARMv7 Cortex-A17) CPU Usage (`44.1 kHz / 128 frames`)
| Mode | Avg (µs) | MPC One Core % |
|---|---:|---:|
| 8-Band External | 141.5 µs | **4.9%** |
| 12-Band External + Ensemble Chorus | 221.8 µs | **7.6%** |
| 16-Band External + Ensemble Chorus (Default) | 271.8 µs | **9.4%** |
| 20-Band External + Ensemble Chorus | 320.8 µs | **11.1%** |
| 16-Band Internal VP Strings + Chorus | 291.6 µs | **10.1%** |
| 20-Band Both (Ext + Int Chord) + Chorus | 342.7 µs | **11.8%** |

## Q-Links

On the MPC One, the Q-Link button cycles four columns. In Program Mode, the four knobs follow the listed order within each bank.

### Voxman Program Mode

1. **Voice** — Wet/Dry, Formant, Focus/Q, Sibilance
2. **Shape** — Ensemble, Tilt, Attack, Release
3. **Routing** — Source, Send Bus, Bands, Mod Drive
4. **Carrier / Output** — Int Carrier Mode, Root Note, Stereo, Output

### Voxboy Program Mode

1. **Send** — Send Gain, Send Bus, Track Out (Thru/Mute), Brighten (Tilt)
2. **Drive** — Harmonics on the first knob
3. **Unassigned**
4. **Unassigned**

### Voxman Screen Mode

1. **Voxman** — Source, Send Bus, Mod Drive, Auto Level; Bands, Formant, Focus/Q, Tilt; Attack, Release, Mod Gate, Stereo; Sibilance, Ensemble, Output, Wet/Dry (Balance)
2. **CARRIER** — Int Mode, Detune; Root Note, Brightness; Octave, Int Level; LoCut, Car Drive, HiCut, Vocal Air

### Voxboy Screen Mode

1. **Send** — Send Bus, Track Out (Thru/Mute), Send Gain, Brighten (Tilt)
2. **Drive** — Harmonics on the first knob
3. **Unassigned**
4. **Unassigned**

Screen Mode follows the active tab. Each tab has one Q-Link page: the 16 Voxman knobs fit on Key 1, and the 10 carrier knobs fit on Key 2 with six slots left empty. Version 1.0.1 preserves parameter indices and the sound of existing presets and projects.

## Building & Testing
```bash
bash tools/build_all.sh
bash tools/run_tests.sh
```

☕ If this saves you time, you can [buy me a coffee](https://paypal.me/johnnybarter1).
