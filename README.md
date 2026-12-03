# Zanders Piano

A **grand-piano instrument** plugin (VST3 / AU / AAX) built with [JUCE](https://juce.com).

Zanders Piano wears the **Zanders Plugins Designs** rack look shared by every Zanders
plug-in: a brushed-aluminium faceplate (black anodised in dark mode) with engraved
legends, knurled knobs, black push keys, LEDs and LED meters. Play it over MIDI or with
the on-screen keybed, blend three mic positions, flip the listening perspective, toggle
sustain/mono, load and save presets, and shape the tone. It loads in Ableton Live or any
VST3/AU host, and in Pro Tools (AAX; see [Pro Tools](#pro-tools)).

It plays the **Salamander Grand Piano** samples, which the macOS installer installs
alongside it, and falls back to a built-in **synthesized piano voice** when no samples are
there. You can also point it at a folder of your own samples (named by note, e.g.
`C4.wav`) — see [Sound source](#sound-source).

The user manual is [`docs/manual/index.html`](docs/manual/index.html): open it in a
browser. It covers installing, the sound source, every control with its range and
default, the meters and the keybed, presets and troubleshooting. When you change a
control or a default, update the manual in the same pull request.

## Parameters

| Control          | What it does                                                              |
|------------------|---------------------------------------------------------------------------|
| **Mic Close/Main/Room** | Blend three mic positions. More open mics = louder, wider, more reverberant. The blend drives the displayed **stereo width**. |
| **Sustain**      | Damper pedal. While on, released notes ring out instead of damping. Also responds to **MIDI CC64**. |
| **Mono**         | Sums the output to mono (and collapses the stereo-image meter to its centre). |
| **Perspective**  | **Player** / **Audience** — flips the stereo field (swaps L/R).           |
| **Reverb**       | Room / space amount.                                                      |
| **Tone**         | Brightness / EQ tilt. Drives the **WARM / NEUTRAL / BRIGHT** voicing read-out. |
| **Dynamics**     | Depth of the velocity → level curve.                                      |
| **Pedal Noise / Key Noise** | Level of the mechanical pedal / key-release noise.             |
| **Preset**       | Concert Grand / Felt Intimate / Pop Upright / Cinematic — the host-automatable way to pick one of the four pianos (smoothed). The editor's preset window loads the same four, and your own. |

`Stereo width` and the `OUTPUT` dB meter are **derived / metered**, not stored controls.

## User interface

The editor follows the **Zanders Plugins Designs** design system, drawn natively in JUCE
(no WebView) with the shared module in [`Source/Zanders/`](Source/Zanders/): the theme
tokens, the faceplate and its parts, the look-and-feel, the theme switch, and the preset
window and panel. The piano's own code ([`Source/PluginEditor.cpp`](Source/PluginEditor.cpp))
only lays the parts out. Top to bottom:

- **Header** — the `ZANDERS Piano` wordmark, the **preset window** (`‹ NAME ›`: the arrows
  step through the library, the name opens the presets panel), the **theme switch**
  (Auto / Light / Dark, saved once for every Zanders plug-in) and the **sound-source key**
  (`SAMPLED` / `SYNTH`, see [Sound source](#sound-source)).
- **Mic blend** — three knurled knobs (Close, Main, Room) over an **LED strip** that names
  each mic and reads out its level; each mic keeps one LED colour (green, blue, red).
- **Push keys** — `SUSTAIN` (its lamp also follows a MIDI pedal), `MONO` and `AUDIENCE`
  (the listening perspective; off is the player's seat).
- **LED meters** — `VOICING`, a live spectrum of the output (30 Hz to 12 kHz, from an FFT)
  with the WARM / NEUTRAL / BRIGHT read-out; `STEREO IMAGE`, lit outward from the centre
  by the mic blend's width; and `OUTPUT`, the level from -42 dB to 0 dB.
- **Faders** — Reverb, Tone, Dynamics, Pedal Noise and Key Noise, under an engraved divider.
- **Keybed** — three octaves (C2 to B4). Keys are physical parts, so they don't glow: a
  held key is drawn pressed in, and the amber lamp above each key shows how loudly its
  note is sounding.

A 30 Hz timer reads the engine's thread-safe telemetry (output level, per-note amplitudes,
FFT bins) to drive the meters and key lamps, repainting only what changed. The two faces
(Barlow Condensed + IBM Plex Mono, both OFL) are embedded as `BinaryData` — see
[`Fonts/`](Fonts/). The face is 800 × 490 at 1× and scales to 2× as one picture.

### Presets

The presets panel lists **Init** (the default sound) and then every preset A–Z; the four
pianos the plug-in comes with are tagged FACTORY. Its keys save the sound under a name,
update or delete the preset in use, import and export `.zanderspiano` files, and show the
presets folder (`~/Library/Audio/Presets/Zanders/Piano` on macOS, the app-data folder
elsewhere). A preset holds the mic blend, the five faders, Mono, Perspective and the
studio chain; it leaves out Sustain, which is the performance rather than the sound. The
name of the preset in use is saved with the project.

## How it works

`Source/PianoEngine.h` is a self-contained, GUI-free polyphonic engine (so it can be
unit-tested headless). Each voice (`Source/PianoVoice.h`) is an inharmonic partial series
generated by recursive phasors (no per-sample `std::sin`) plus a lowpassed hammer knock at
the strike. What makes it read as a piano rather than an organ:

- **Per-partial decay.** Every partial has its own decay rate, rising with partial number,
  so the note darkens as it rings instead of holding a fixed spectrum.
- **Double decay.** Each partial splits into a loud "prompt" component and a quiet
  "aftersound" that rings on — what the coupled unison strings of a real piano do.
- **Pitch-dependent decay.** The fundamental's rate runs from ~0.12/s at the bottom of the
  keyboard to ~14/s at the top: bass notes ring for tens of seconds, treble notes die away
  in under one.
- **Velocity-dependent brightness.** A harder blow tilts the spectral rolloff from `1/k^2.1`
  toward `1/k^1.05` and drives a louder, brighter hammer knock, so velocity is an
  expression control rather than a volume knob.
- **Pitch-dependent inharmonicity** (`f_n = n·f₀·√(1+Bn²)`, B rising into the treble) and a
  detuned, deliberately unbalanced unison twin on the low partials for the slow shimmer.

Anything that could step discontinuously is ramped: a smoothstep attack, a felt-damper
release (faster in the treble than the bass), a short fade before a voice is culled or a
key re-struck, and a ramp-in on the pedal/key mechanical noise. The voices feed a mic blend (stereo width + level from the three knobs), a shared
reverb, a tone-tilt shelf, optional mono sum, the perspective L/R swap, and a `tanh` master
peak limiter. Every parameter is smoothed, so preset changes glide instead of clicking, and
`process()` makes no allocations on the audio thread. Live UI state is published once per
block through `std::atomic` and read lock-free by the editor.

### Sound source

If a library is installed at

    ~/Library/Application Support/Zanders Audio/Zanders Piano/Samples/<name>     (macOS, your own)
    /Library/Application Support/Zanders Audio/Zanders Piano/Samples/<name>      (macOS, the installer's)
    %APPDATA%/Zanders Audio/Zanders Piano/Samples/<name>                          (Windows, your own)
    %PROGRAMDATA%/Zanders Audio/Zanders Piano/Samples/<name>                      (Windows, system-wide)

a fresh plugin instance loads it automatically (a folder named `Salamander` is preferred,
otherwise the first sub-folder containing audio), so a new track is a real piano rather than
the fallback synth. Your own folder is searched first, so a library you put there wins over
the one the [macOS installer](#installing-on-macos) ships. Decoding runs on a background thread — the instance reports
`Synthesized` for the couple of seconds it takes. A saved session always wins over the
auto-load, so choosing **Synthesized** sticks.

Decoded libraries are shared process-wide: several instances pointed at the same folder and
budget share one copy rather than each holding its own gigabyte, and the memory is released
once the last instance drops it.

Click the **sound-source key** in the header (`SAMPLED` / `SYNTH`) to change the sound source:

- **Synthesized (built-in)** — the fallback voice; no assets needed.
- **Load sample folder…** — choose a folder of `.wav` / `.aif` / `.flac` files named by note
  (a MIDI number, or a name like `C4` / `A#3` / `Gb2`; `C4` = MIDI 60), optionally with a
  trailing velocity layer: `A0v1.flac` … `C8v16.flac`. The nearest root note is
  pitch-shifted per note, and the layer is chosen by velocity. Stereo recordings keep their
  own stereo image (the pitch-based pan is not applied on top). The chosen folder and layer
  budget are saved with the plugin state.
- **Velocity layers** — how many layers to hold in memory, for libraries that have them.

If a folder contains any `v<n>` files it is treated as a layered library, and files without
a layer suffix are ignored — so a library's release and string-resonance samples don't get
mistaken for notes.

### Salamander Grand Piano

The recommended library is the **Salamander Grand Piano v3** (Yamaha C5, 48 kHz/24-bit,
30 root notes in minor thirds x 16 velocity layers), by Alexander Holm, under
[CC-BY 3.0](http://creativecommons.org/licenses/by/3.0/) — which permits commercial use
**provided the author is credited**. FLAC build:
<https://github.com/sfzinstruments/SalamanderGrandPiano>; original:
<https://archive.org/details/SalamanderGrandPianoV3>.

Decoded PCM is stored as 16-bit rather than float, halving memory at a quantisation floor
(~-96 dBFS) well below the recordings' own noise floor. Measured footprint:

| Velocity layers | Regions | RAM   | Decode |
|-----------------|---------|-------|--------|
| All 16          | 480     | 1.2 GB | ~3.6 s |
| 8               | 240     | 601 MB | ~1.7 s |
| 4               | 120     | 298 MB | ~0.8 s |

Release/sympathetic-resonance samples and disk streaming are future work; the library is
loaded fully into memory.

### Studio chain

`Source/StudioChain.h` reproduces the processing rack the user built around this
plugin in Ableton (`PresetZandersPiano.adg`), so the piano sounds that way out of
the box. It is on by default and can be switched off from the sound-source menu
(parameter `studioChain`).

The rack was:

    Piano (AU) -> Utility -7.0 dB -> FabFilter Pro-C 2 -> Pro-Q 4 -> Pro-Q 4 -> Utility 0 dB

Those settings were **measured, not parsed**: FabFilter state is proprietary
binary inside the `.adg`, and a misparse would silently produce the wrong curve.
Each plugin was loaded in a small host with the exact state Ableton had saved,
then swept. What it does:

| Stage | Measured |
|---|---|
| Compressor | threshold ~-17 dBFS, ratio ~4:1, wide soft knee, fast attack, ~150 ms release, +2.83 dB makeup |
| EQ | 24 dB/oct high-pass ~126 Hz; broad -1.3 dB scoop near 525 Hz; high shelf to +16.3 dB, half gain ~3.2 kHz |

The reproduction is accurate to **0.29 dB mean (1.5 dB worst)** on the EQ curve
and **0.07 dB mean (0.27 dB worst)** on the compression curve.

One deliberate deviation: their Utility trimmed -7.0 dB into the compressor, but
that trim was set against the plugin's older, hotter output. The level has since
dropped about 3.5 dB, so the chain trims **-3.5 dB** instead — the compressor is
then driven exactly as hard as it was in the original session. Trimming the full
-7 dB would under-drive it and lose the sound it was set up to produce.

### Output stage and levels

The master stage is a gain-riding peak limiter (3 ms attack, 150 ms release,
threshold -1.4 dBFS, linked across channels) followed by a soft clipper that is
exactly linear below -0.7 dBFS and only catches the limiter's attack overshoot.

It used to be a bare `tanh` on every sample. That is nonlinear *everywhere* — at
-6 dBFS it already bent the waveform by half a dB — so ordinary playing was being
waveshaped, and the odd harmonics that produces read as grit on a piano.

Synth partials also start at a random phase per voice. With every partial
starting at zero, voices summed almost coherently (a two-note chord peaked
+5.4 dB over one note, against +3 for incoherent summing), so chords ran out of
headroom far earlier than their loudness warranted. The smoothstep attack still
starts the envelope at zero, so a non-zero first sample cannot click.

Measured, with the default mic blend (single fortissimo note, RMS):

| | 1 note ff | 6 notes f | 10 notes ff |
|---|---|---|---|
| Sampled peak | -8.2 dBFS | -1.7 dBFS | -0.0 dBFS |
| Synth peak   | -10.6 dBFS | -0.0 dBFS | 0.0 dBFS |
| Limiter gain reduction | 0.0 dB | 0.0 dB | 2.0 dB |

The two sources are level-matched (-22.9 vs -23.0 dBFS RMS for a single
fortissimo note), so switching between them doesn't jump. The limiter only
engages on a dense fortissimo chord; anything up to a six-note forte passes
through untouched.

## Building

Requires **CMake ≥ 3.22** and a C++17 compiler. JUCE is pulled automatically via CMake
`FetchContent` (no manual download); the first configure clones JUCE, so it needs network
access to GitHub.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### macOS code signing

Builds are ad-hoc signed. From macOS 26, Gatekeeper refuses to load ad-hoc
signed **VST3** bundles into a host ("library load disallowed by system policy"),
and offers only to move the plugin to the bin; the **AU** build is unaffected and
loads normally. For the same reason `VST3_AUTO_MANIFEST` is off — the manifest
helper has to `dlopen` the bundle it just built, and that fails for the same
reason, taking the build with it.

Use the AU locally. Shipping the VST3 to anyone (including yourself on macOS 26)
requires signing with a Developer ID Application certificate and notarising:

```sh
codesign --force --options runtime --timestamp   --sign "Developer ID Application: <your name> (<team id>)" "Zanders Piano.vst3"
xcrun notarytool submit "Zanders Piano.vst3.zip" --keychain-profile <profile> --wait
xcrun stapler staple "Zanders Piano.vst3"
```

Build products land under `build/ZandersPiano_artefacts/Release/`:

- **Windows:** `VST3/Zanders Piano.vst3` and `AAX/Zanders Piano.aaxplugin`
- **macOS:** `VST3/Zanders Piano.vst3`, `AU/Zanders Piano.component` and `AAX/Zanders Piano.aaxplugin`
- **Linux:** `VST3/Zanders Piano.vst3` (Avid has no AAX for Linux)
- A **Standalone** app is also built for quick testing without a host.

Run the tests (the headless DSP tests, and the editor and presets rendered offscreen) with:

```sh
ctest --test-dir build --build-config Release --output-on-failure
```

### Offline / locked-down builds

If GitHub egress is blocked, point CMake at a local JUCE checkout instead of FetchContent:

```sh
cmake -B build -DJUCE_PATH=/path/to/JUCE -DCMAKE_BUILD_TYPE=Release
```

### macOS universal binary

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
```

### Linux build dependencies

```sh
sudo apt install libasound2-dev libfreetype-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev \
  libxinerama-dev libxrandr-dev libxrender-dev libglu1-mesa-dev mesa-common-dev
```

(webkit and curl are intentionally disabled in `CMakeLists.txt`, so those packages are not
needed.)

## Installing on macOS

The **macOS installer** (`ZandersPiano-macOS-v<version>-Installer.pkg`) installs, for every user:

- the **VST3** in `/Library/Audio/Plug-Ins/VST3` and the **AU** in `/Library/Audio/Plug-Ins/Components`,
- the **AAX** for Pro Tools in `/Library/Application Support/Avid/Audio/Plug-Ins`,
- the **standalone app** in `/Applications`,
- the **Salamander Grand Piano** note samples (480 files, about 700 MB) in
  `/Library/Application Support/Zanders Audio/Zanders Piano/Samples/Salamander`, with their
  credits, so the piano plays sampled from the first note.

Its **Customize** screen deselects any of the five. Restart Ableton (or **Settings →
Plug-Ins → Rescan**) afterwards. If you also have copies in `~/Library/Audio/Plug-Ins`,
remove them so the host doesn't list the plug-in twice.

To remove it, run the **macOS uninstaller** (`ZandersPiano-macOS-v<version>-Uninstaller.pkg`,
on the same release): macOS Installer has no uninstall mode, so it is a second package that
installs nothing and runs `packaging/uninstall.sh`. It removes the VST3, AU, AAX, app and
the installed samples, any copies of the plug-ins in a user's own `~/Library/Audio/Plug-Ins`, and
the installer's receipts. Settings, presets and sample libraries a user added to their own
`~/Library/Application Support/Zanders Audio/Zanders Piano/Samples` are kept.
`sudo packaging/uninstall.sh` does the same without the package, and
`packaging/build_uninstaller.sh` builds the package.

Every merge of `dev` into `main` publishes a GitHub release with the installer
(`.github/workflows/release.yml`). To build it locally, after a Release build:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release
packaging/build_installer.sh
```

The installer lands at `build/installer/ZandersPiano-macOS-v<version>-Installer.pkg`, and
the version is read from `CMakeLists.txt`. The samples come from the folder given as the
script's argument (or `SAMPLES_DIR`), by default your own install under
`~/Library/Application Support/Zanders Audio/Zanders Piano/Samples/Salamander`; any folder
holding Salamander's note files works (CI uses the pinned
[FLAC edition](https://github.com/sfzinstruments/SalamanderGrandPiano)).

The bundles are signed ad-hoc unless `CODESIGN_IDENTITY` names a Developer ID Application
certificate. To sign the installer for distribution, set a Developer ID Installer identity,
and add `NOTARY_PROFILE` (a `notarytool` keychain profile) to notarise it too:

```sh
CODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" \
SIGN_IDENTITY="Developer ID Installer: Your Name (TEAMID)" \
NOTARY_PROFILE=<profile> packaging/build_installer.sh
```

Until it is notarised, macOS blocks a downloaded installer. From macOS Sequoia on,
right-click → **Open** no longer gets past that: open the package once, then go to
**System Settings → Privacy & Security**, click **Open Anyway** next to the message about
Zanders Piano, and confirm (see
[Apple's guide](https://support.apple.com/guide/mac-help/open-a-mac-app-from-an-unknown-developer-mh40616/mac)).
The installer only accepts the Macs its binaries run on: their architectures and minimum
macOS are read from the build (macOS 10.13 or later, set in `CMakeLists.txt`), and
`REQUIRE_UNIVERSAL=1` makes the script refuse a build without both slices.

## Installing on Windows

The **Windows installer** (`ZandersPiano-Windows-x64-Setup.exe`, on each release) installs the
VST3 in `C:\Program Files\Common Files\VST3`, the AAX in
`C:\Program Files\Common Files\Avid\Audio\Plug-Ins` and the standalone app in
`C:\Program Files\ZandersAudio\Zanders Piano`, each one optional (no samples: see
[Sound source](#sound-source)). Settings → Apps, or **Uninstall Zanders Piano** in the Start
menu, removes them. `packaging/windows/build-installer.ps1` builds it after a Release build,
with [Inno Setup](https://jrsoftware.org/isinfo.php) 6.3 or later installed.

### In Ableton

1. Run the installer, or copy `Zanders Piano.vst3` into your VST3 folder, e.g. `C:\Program Files\Common Files\VST3`.
2. In Ableton: **Options → Preferences → Plug-Ins**, enable **VST3** and rescan.
3. Drop **Zanders Piano** onto a MIDI track and play.

## Pro Tools

The AAX is built on macOS and Windows with the AAX SDK that JUCE includes, and the
installers put it in Pro Tools' plug-in folder. It isn't signed with PACE's `wraptool` yet,
so it loads in **Pro Tools Developer** only. The retail Pro Tools skips unsigned plug-ins;
signing needs a PACE developer account and Avid's AAX approval (Pre-Drop's
[release workflow](https://github.com/ZandersAudio/pre-drop/blob/main/.github/workflows/release.yml)
shows the steps).

In Pro Tools, Zanders Piano is a virtual instrument: put it on an instrument track's insert,
where it is listed under **Instrument**. It plays the same samples as the VST3 and AU, so on
Windows it plays its synthesized voice unless you add the samples (see
[Sound source](#sound-source)).

## Design reference

The UI follows the **Zanders Plugins Designs** design system (kept in Claude Design; its
JUCE implementation is [`Source/Zanders/`](Source/Zanders/), shared with the other Zanders
plug-ins).

The plug-in's first look, the "Neon Grand" HTML mock and its reference screenshots, is
kept in [`design/`](design/) for provenance. It still documents the controls and how they
behave, but no longer the look.

## CI

`.github/workflows/build.yml` builds the **Windows** VST3 on pushes to `dev` / `main`
(not on pull requests: it rarely fails and takes the longest), runs the DSP and editor
tests (`ctest`), validates the plugin with **pluginval**, and uploads the binary as a
downloadable artifact. It also builds the Windows installer and tries it out (a silent
install with every part where hosts and Windows look for it, a clean uninstall, then the
VST3 alone), uploading it as `ZandersPiano-Windows-Installer`. The AAX is built and
installed there too, but nothing loads it: pluginval doesn't test AAX. To build a PR on Windows before it merges, start it by hand from
the Actions tab (Build > Run workflow).

The test and performance workflows run on every pull request as well as on pushes:
`.github/workflows/quality.yml` runs the audio thread under clang's **RealtimeSanitizer**
(`Tests/rt_check.cpp`, on both the synthesized and the sampled voices) and a strict
in-process pluginval on Linux, `.github/workflows/perf.yml` times `processBlock` with
**nanobench** (`Tests/perf_bench.cpp`), and the SonarQube workflow below runs every unit
test. The benchmark also builds the commit before (a pull request's base, or the branch's
previous tip on a push) and times both on the same runner, failing at 1.5× the earlier
commit; shared runners differ too much between machines to compare against a stored
result. Pushes to `dev` / `main` also add to the long-term trend on `gh-pages`, which
comments on a jump but doesn't fail the run.

The Windows build matrix is Windows-only to conserve Actions minutes (macOS bills at 10×
per minute, Linux at 1×); cross-platform compilation and the tests on Linux are still
covered by the SonarQube workflow below, and macOS by the release workflow. Re-add the
Linux/macOS legs to the matrix if the minute budget allows.

`.github/workflows/sonarqube.yml` runs **SonarQube Cloud** static analysis over the C++ in
`Source/` and `Tests/` on pushes to `dev` and on pull requests. C/C++ can't use
SonarQube's Automatic Analysis, so the job builds with a CMake compilation database
(`CMAKE_EXPORT_COMPILE_COMMANDS`) and feeds that to the scanner. It also runs the unit
tests under coverage instrumentation (`-DPIANO_ENABLE_COVERAGE=ON`) and converts the
result with `gcovr --sonarqube`, so SonarQube reports real line coverage for the DSP core.
The project key and organization live in `sonar-project.properties`; the `SONAR_TOKEN`
secret authenticates the upload. Following SonarQube's "Clean as You Code" model, the
Quality Gate is enforced on **pull requests** (`sonar.qualitygate.wait=true`, so a red gate
fails the check and can block the merge), while pushes to `dev` publish analysis without
failing CI — the first branch analysis scores the whole existing codebase as "new code",
which would fail on code that is already merged.

`.github/workflows/release.yml` runs when `dev` is merged into `main`: it builds the macOS
installer (with the samples) and uninstaller, a Windows installer and zip and a Linux
tarball (plug-in and standalone, no samples), and publishes them as a GitHub release. Before
that, `packaging/test_installer.sh` installs the macOS package for real on the runner, with
a decoy copy of the piano elsewhere on the disk that it must leave alone, and uninstalls it
with no bundles, samples or receipts left.

The CI-only builds can be reproduced locally:

```sh
# RealtimeSanitizer (needs clang 20 or later)
cmake -B build-rt -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 -DPIANO_RT_SANITIZE=ON
cmake --build build-rt --target rt_check

# Benchmark
cmake -B build-bench -DCMAKE_BUILD_TYPE=Release -DPIANO_BUILD_BENCH=ON
cmake --build build-bench --target perf_bench
```
