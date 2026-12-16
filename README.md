# Voxman & Voxboy

Give a vocal or drum loop the sound of a ’70s string vocoder, or feed it your own bass or synth from another MPC track.

[![MPC Plugins](https://mpcplugins.github.io/badge/voxman.svg)](https://thediskking.com/plugins/voxman/)
[![MPC Plugins](https://mpcplugins.github.io/badge/voxboy.svg)](https://thediskking.com/plugins/voxboy/)
[![CI](https://github.com/stampman3000-jpg/voxman/actions/workflows/ci.yml/badge.svg)](https://github.com/stampman3000-jpg/voxman/actions/workflows/ci.yml)

![Voxman](screenshots/voxman.png)
![Voxboy](screenshots/voxboy.png)

**Voxman** is the 8-, 12-, 16- or 20-band vocoder. **Voxboy** sends the carrier from another track over one of four float32 buses.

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
  - Uses direct `/dev/shm` (Linux/MPC) or `/tmp` (macOS) lock-free float32 slots with exact 1-block `samplePos` lock during playback plus automatic live fallback when stopped or looping.
- **1979 Walnut-Cheek Hardware UI (`1280 × 628`) + Desktop Popout (`GUI-Popout.json`)**:
  - Live 12-band glowing LED Formant Spectrum Analyzer, tactile vertical faders, silver-cap fluted knobs, one Q-Link page per screen (`Voxman` on Key 1, `CARRIER` on Key 2), MPC desktop popout windows, and MPC Sample Knob FX mappings.

## Install and patch it up

On **MPC OS 3.10.1 or later**, turn on **Enable Enhancements** and **External Plugin Support** in **Preferences → Enhancements**. Install Voxman and, if you want a carrier send, Voxboy from the OpenMPC Plugin Manager. [Voxman catalogue page](https://open-mpc.github.io/p/voxman.html) · [Voxboy catalogue page](https://open-mpc.github.io/p/voxboy.html) · [Plugin Manager setup](https://open-mpc.github.io/install.html)

For a manual install, download **1.1.0**. Choose the `-mpc-armv7.zip` assets for **Gen1** or the `-mpc-aarch64.zip` assets for **Gen2**. Copy the whole Voxman and Voxboy folders you want from `portable/` into `VST2 Plugins` at the root of the drive. [Voxman & Voxboy 1.1.0](https://github.com/stampman3000-jpg/voxman/releases/tag/v1.1.0)

1. Put **Voxman** on the vocal or drum track. Set **Source** to **Auto** to hear the internal carrier.
2. To use a separate carrier, put **Voxboy** on the synth or audio track and choose the same **Send Bus** on both plugins. **Track Out → Mute** lets you hear just the vocoded result.

Both effects also include **MPC Sample Knob FX** mappings (`knobs` and `shiftKnobs`) for MPC Sample firmware v1.4.0 or later.

## Mac desktop (advanced)

Requires **MPC desktop software 3.10.2 or later**. Copy the `Stampman3000 - VST - Voxman` folder (and `Stampman3000 - VST - Voxboy` if you want the external carrier send) from `portable/` in the release zip — or from the combined SDK zip — into `MPC 3/VST2 Plugins` inside your Documents folder.

The macOS desktop bundles are **unsigned / unnotarized** (the Apple silicon bundles carry only a linker ad-hoc signature, and the Intel bundles are unsigned). Only do this for plugins you trust — remove the macOS quarantine attribute in Terminal before opening MPC Desktop:

```sh
xattr -dr com.apple.quarantine "<your Documents folder>/MPC 3/VST2 Plugins/Stampman3000 - VST - Voxman"
xattr -dr com.apple.quarantine "<your Documents folder>/MPC 3/VST2 Plugins/Stampman3000 - VST - Voxboy"
```

If Apple silicon ever rejects a local copy for a missing code signature, apply an ad-hoc signature to the trusted copy:

```sh
codesign --force --sign - "<your Documents folder>/MPC 3/VST2 Plugins/Stampman3000 - VST - Voxman/VST/macOS-arm64/Voxman.vst"
codesign --force --sign - "<your Documents folder>/MPC 3/VST2 Plugins/Stampman3000 - VST - Voxboy/VST/macOS-arm64/Voxboy.vst"
```

On macOS, `CarrierLink.h` maps `/tmp/mpc_vocoder_carrier_v2` via POSIX `mmap(MAP_SHARED)` so **Voxboy → Voxman** carrier linking works across both plugins; when no Voxboy is sending, **Auto** falls back seamlessly to the internal carrier. Factory presets are shipped as `.xpl` files in each plugin's `Presets/` folder (16 for Voxman, 4 for Voxboy). Existing projects saved with a VST state chunk recall their exact settings.

### Compatibility

Both **1.0.0** plugins were tested on a Gen1 **MPC One running MPC OS 3.10.1**. The **1.0.1** update rearranged Q-Links, and **1.1.0** migrates to MPC Plugin Builder SDK 1.2 (Factory `.xpl` presets, Mac desktop builds and popout UIs, MPC Sample Knob FX mappings). Hardware and MPC Desktop runs for 1.1.0 are pending. [Hardware test log](tested.json)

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

Set `MPC_SDK` to a checkout of the Akai MPC Plugin Builder SDK **1.2** (`v1.2`). [SDK source](https://github.com/inmusic-software/mpc-plugin-builder-sdk)

```bash
export MPC_SDK=/path/to/mpc-plugin-builder-sdk-1.2
bash tools/build_all.sh
bash tools/run_tests.sh
```

## Credits

Vocoder, carrier link and MPC skins by Stampman3000. The plugins use the official Akai SDK and Open MPC catalogue tooling. [Attribution](NOTICE.md)

If you get a good robot voice out of it, you can [buy me a coffee](https://paypal.me/johnnybarter1).

## More from Stampman3000

- **Instruments** — [Twenty](https://github.com/stampman3000-jpg/twenty) ([catalogue](https://open-mpc.github.io/p/twenty.html)), [Phase](https://github.com/stampman3000-jpg/phase) ([catalogue](https://open-mpc.github.io/p/phase.html)), [OP3000](https://github.com/stampman3000-jpg/op3000) ([catalogue](https://open-mpc.github.io/p/op3000.html)), [Sidboy](https://github.com/stampman3000-jpg/sidboy) ([catalogue](https://open-mpc.github.io/p/sidboy.html)), [Resonator](https://github.com/stampman3000-jpg/mpc-resonator) ([catalogue](https://open-mpc.github.io/p/resonator.html))
- **Effects and recording** — [Twenty FX](https://github.com/stampman3000-jpg/twenty) ([catalogue](https://open-mpc.github.io/p/twenty-fx.html)), [Tributary](https://github.com/stampman3000-jpg/mpc-tributary) ([catalogue](https://open-mpc.github.io/p/tributary.html)), [Stream](https://github.com/stampman3000-jpg/mpc-stream) ([catalogue](https://open-mpc.github.io/p/stream.html)), [Recorder](https://github.com/stampman3000-jpg/mpc-recorder) ([catalogue](https://open-mpc.github.io/p/recorder.html))
- **Sequencing and clips** — [TrackBoy](https://github.com/stampman3000-jpg/trackboy) ([catalogue](https://open-mpc.github.io/p/trackboy.html)), [Groover](https://github.com/stampman3000-jpg/groover) ([catalogue](https://open-mpc.github.io/p/groover.html)), [MPC Clip Bridge](https://github.com/stampman3000-jpg/mpc-clip-bridge) ([catalogue](https://open-mpc.github.io/p/clip-bridge.html))
