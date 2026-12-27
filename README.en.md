# Aoi YUME

[한국어](README.md) | **English**

Aoi YUME (*Blue Dream*) is a polyphonic SoundFont 2 (`.sf2`) rompler instrument by **EON Audio**. It pairs sample-accurate SF2 playback with per-voice nonlinear saturation, an oversampled master bus (tape drive, wavefolder, and resonant low-pass filter), a zero-latency post-bus compressor, and stereo modulation/time effects.

![Aoi YUME interface](docs/aoi-yume-ui.png)

*Screenshot rendered by the repository's headless `ui_shot --demo` tool from the actual JUCE editor with live DSP metering.*

## Download

**[Download the latest release](https://github.com/EEF-SOWA/aoi-yume/releases/latest)**

| Platform | File | Formats |
| --- | --- | --- |
| macOS (Apple silicon, macOS 15 or later) | `Aoi-YUME-macOS.zip` | VST3, AU, Standalone |
| Windows x64 | `Aoi-YUME-Windows-x64.zip` | VST3, Standalone |

See `INSTALL.txt` in the ZIP for install steps. The macOS build is ad-hoc signed and not notarized, so macOS may block it the first time. The Windows build comes from GitHub Actions and has not been tested in a DAW.

The ZIPs contain no SoundFonts. After installing, load an `.sf2` file with the **LOAD** button. The Windows build also ships without the factory profiles.

```text
MIDI + SF2 Voices (band-limited playback, ADSR, per-voice drive & filter)
  → CC7/CC11 Gain & CC10 Pan
  → Oversampled Bus (1x–8x: Tape Drive → Wavefolder → Resonant LPF)
  → Post-Bus Stereo-Linked Compressor (parallel Mix)
  → Host-Rate FX (Chorus → Reverb → Tempo-Synced 1/8D Ping-Pong Delay)
  → Output Trim / Mix → Zero-Latency Soft Safety Ceiling
```

The audio callback (`processBlock`) runs without heap allocation, locks, file I/O, or logging; SoundFont loading and preset switching happen on the message thread with atomic handoff to the audio thread.

## Formats and requirements

- **Formats**: VST3, Audio Unit (`aumu`, subtype `AoYu`, manufacturer `EonL`), and Standalone
- **Platform**: macOS (primary target; ad-hoc signed during build). Core C++20 libraries and plugin targets also build and pass tests on Ubuntu 24.04 in CI.
- **Build tools**: CMake 3.22+, Ninja, C++20 compiler (Xcode Command Line Tools on macOS)
- **Dependencies**: JUCE `8.0.14`, Catch2 `v3.7.1`, and `melatonin_inspector` (Debug inspector) are fetched automatically via CMake `FetchContent`.

## Controls and features

### Voice (`SATURATION, FILTER & POLY`)

| Control | Range / Options | Function |
| --- | --- | --- |
| **DRIVE** | `0–100%` (default `0%`) | Per-voice nonlinear saturation amount (`0%` is clean bypass) |
| **CURVE** | `Tanh`, `Tube`, `Transformer` (`XFMR` on panel) | Per-voice waveshaping curve |
| **VELOCITY > DRIVE** | `-100%` to `+100%` | Scales per-voice drive from MIDI note velocity |
| **FILTER OFFSET** | `-4800` to `+4800 cents` | Per-voice filter cutoff offset (also mapped to MIDI CC71) |
| **FILTER ROUTE** | `Pre`, `Post` | Places per-voice filter before or after the voice saturation stage |
| **POLYPHONY** | `1–128` voices (default `32`) | Maximum simultaneous voices |
| **LEGATO** | `Off`, `Legato` | Monophonic legato phrasing (also mapped to MIDI CC65) |

### Bus (`TAPE, FOLD & OUT`)

| Control | Range / Options | Function |
| --- | --- | --- |
| **OS** | `1x`, `2x`, `4x` (default), `8x` | Master bus oversampling factor; reports halfband filter latency to the host |
| **TAPE DRIVE** | `0–100%` | Master bus tape-style saturation |
| **FOLD** | `0–100%` | Master bus wavefolder |
| **FILTER CUTOFF** | `20 Hz–20 kHz` (default `20 kHz`) | Nonlinear resonant low-pass filter cutoff (also mapped to MIDI CC74) |
| **RESONANCE** | `0–100%` | Bus low-pass filter resonance |
| **OUTPUT TRIM** | `-24` to `+24 dB` (default `-3 dB`) | Post-FX output gain trim |
| **OUTPUT MIX** | `0–100%` (default `100%`) | Linear output level scaling ahead of the soft safety ceiling |

### Post-Bus Compressor (`COMP`)

Zero-latency stereo-linked feed-forward compressor with a 6-segment **GR** meter (peak hold) and parallel wet/dry blend:

| Control | Range | Default |
| --- | --- | --- |
| **THRESHOLD** | `-48.0` to `0.0 dB` | `-18.0 dB` |
| **RATIO** | `1.0:1` to `12.0:1` | `3.0:1` |
| **ATTACK** | `0.1` to `100.0 ms` | `15.0 ms` |
| **RELEASE** | `20` to `1000 ms` | `180 ms` |
| **MAKEUP** | `-12.0` to `+18.0 dB` | `0.0 dB` |
| **COMP MIX** | `0–100%` | `0%` (dry bypass by default) |

### Envelope (`ADSR`)

Interactive ADSR graph with draggable stage handles synced to four knobs: **ATTACK** (`0–100 ms`), **DECAY** (`0–100 ms`), **SUSTAIN** (`0–100%`), and **RELEASE** (`0–100 ms`).

### Effects (`FX`)

Runs at host sample rate after the compressor:

- **Chorus**: Rate (`0.05–5.0 Hz`), Depth (`0–100%`), Mix (`0–100%`)
- **Reverb**: Room (`0–100%`), Damp (`0–100%`), Mix (`0–100%`)
- **Ping-Pong Delay**: Tempo-synced dotted-eighth (`1/8D`) stereo delay with Feedback (`0–95%`) and Mix (`0–100%`)

### SoundFont loader, presets, and performance

- **SF2 Presets browser**: Left-side bank selector and program list for the loaded `.sf2` file, plus a bottom **SOUNDFONT** dock with `LOAD` button, `BB : PPP` readout, and 16-segment peak-hold **OUT** meter (top segment latches red on ceiling engagement; click to reset).
- **Preset Library overlay (`PRESETS`)**: Searchable JSON preset browser (`.eonpreset`) with category filter, unsaved-change indicator (`*`), and save/discard/cancel prompt. User presets are stored in `~/Library/EON SF2/Presets` on macOS (`~/.config/EON SF2/Presets` on Linux).
- **Factory profiles**: Ships two read-only factory profiles in `Contents/Resources/Presets/`:
  - `Aoi Clear` — clean, focused default reference (`Drive`/`Tape`/`Fold` at `0%`, subtle chorus/reverb, `-3 dB` trim; oversampling stays an engine-level setting).
  - `Aoi Character` — warm, coloured profile (moderate voice drive, tape saturation, bus resonance, parallel compression, and deeper ambience, level-matched at `0 dB` trim).
- **Performance & MIDI**: Interactive 53-key on-screen keyboard (`C2–E6`), spring-loaded **PITCH** wheel (`±2 semitones`), **MOD** wheel (vibrato up to `50 cents`), plus host MIDI support for Pitch Bend, CC1 (Mod), CC7 (Volume), CC10 (Pan), CC11 (Expression), CC64 (Sustain), CC65 (Legato), CC71 (Voice Filter Offset), CC74 (Bus Filter Cutoff), and All Notes/Sound Off.

## Build and test

CMake presets are defined in `CMakePresets.json` (`dev`, `asan`, `plugin`). All presets use Ninja.

### Core DSP & SF2 libraries (fast cycle, no JUCE fetch)

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

### Full plugin targets (VST3, AU, Standalone) and tests

```sh
cmake --preset plugin
cmake --build --preset plugin
ctest --preset plugin --output-on-failure
```

Notes:
- Real-world SoundFont fixtures live in the untracked `testdata/sf2/` directory and are not committed to Git. A fresh clone builds and runs all synthetic-bank, DSP, UI, and allocation-guard tests without `testdata/sf2/`; tests requiring real `.sf2` files are skipped when that directory is absent.
- When `Crystal Legacy.sf2`, `Natural Stage.sf2`, and `Studio Essentials.sf2` are present in `testdata/sf2/`, the macOS post-build step bundles them into `Contents/Resources/SoundFonts/` alongside the factory presets in `Contents/Resources/Presets/`, then ad-hoc signs each bundle.
- To render the UI offscreen without a host window:

```sh
./build-plugin/plugins/rompler/ui_shot --demo docs/aoi-yume-ui.png 1040 670
```

## Packaging notes (macOS)

Packaging and installation scripts live in `tools/`:

- `tools/package_aoi_yume_macos.sh` — verifies bundle identities, canonical bundled SoundFonts, and code signatures, then builds `dist/Aoi-YUME-macOS.zip` and a manifest.
- `tools/package_aoi_yume_pkg_macos.sh` — builds a macOS `.pkg` installer (`dist/Aoi-YUME-macOS.pkg`) installing to `/Library/Audio/Plug-Ins/VST3`, `/Library/Audio/Plug-Ins/Components`, and `/Applications`. Set `PKG_SIGN_IDENTITY` for Developer ID Installer signing; without it, the package is unsigned.
- `tools/install_aoi_yume_macos.sh` — backs up existing user bundles and installs the built VST3 and AU into `~/Library/Audio/Plug-Ins/`.
- `tools/test_aoi_yume_packaging.sh` — runs an isolated fixture test in a temporary directory without modifying system directories.

## Validation

Results below were run directly on this revision (macOS arm64, `build-plugin`, local `testdata/sf2/` corpus present):

| Check | Target | Result |
| --- | --- | --- |
| `cmake --build --preset plugin` | VST3, AU, Standalone, `rompler_tests`, `ui_shot` | Pass (exit `0`, 0 compiler warnings) |
| `ctest --preset plugin --output-on-failure` | All 217 tests (DSP, instrument, SF2, rompler, `pluginval_vst3_strictness10`) | Pass (`217/217` passed, `0` skipped) |
| `pluginval --strictness-level 10` (VST3) | `build-plugin/.../VST3/Aoi YUME.vst3` (`EON Audio: Aoi YUME v0.1.0`) | Pass (exit `0`, run via CTest `pluginval_vst3_strictness10`) |
| `codesign --verify --deep --strict` | Built VST3, AU, Standalone bundles | Pass (exit `0`, ad-hoc signed) |
| `./tools/test_aoi_yume_packaging.sh` | Temporary ZIP / `.pkg` / install fixture | Pass (exit `0`) |
| `ui_shot --demo docs/aoi-yume-ui.png 1040 670` | Offscreen editor render (`1040×670`) | Pass (exit `0`) |
| `pluginval` (AU) & `auval -v aumu AoYu EonL` | Newly built AU (`EON Audio: Aoi YUME`) | **Unverified** — macOS `AudioComponentRegistrar` resolves the previously installed AU in `~/Library/Audio/Plug-Ins/Components/` until the new build is installed |
| DAW host load & listening (REAPER) | VST3 / AU in host | **Unverified** — requires manual DAW confirmation |

## Known limitations

- **Code signing & notarization**: Bundles are ad-hoc signed (`codesign --sign -`) and `.pkg` installers are unsigned by default. No Apple Developer ID signature or notarization is included.
- **Bundled SoundFonts**: The three SoundFont banks expected by the macOS packaging scripts live in untracked `testdata/sf2/` because third-party SF2 sample packs generally do not allow redistribution. Fresh clones build cleanly without bundled SoundFonts; load any local `.sf2` file via the **LOAD** button.
- **System typefaces**: The UI renders using macOS system fonts (`Avenir Next`, `DIN Alternate`, `Snell Roundhand`) rather than embedded font binaries.
- **Host / OS coverage**: AAX and CLAP formats are not built. The Windows build is untested. Audio Unit validation (`auval`) and REAPER host listening remain unverified on the updated bundle until installed locally.

## License

Aoi YUME is licensed under the GNU Affero General Public License v3.0 (AGPLv3). See [LICENSE](LICENSE) for details.

- **JUCE (`8.0.14`)**: Fetched via CMake when `X10_BUILD_PLUGINS=ON`, used under the GNU AGPLv3 license.
- **Optional font documentation**: `docs/fonts/licenses/` includes SIL Open Font License 1.1 texts for user-installed candidate fonts (`IBM Plex Mono`, `IBM Plex Sans Condensed`, `Space Grotesk`), which are not bundled into the plugin binaries.
