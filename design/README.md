# Handoff: ZandersPiano — Neon Grand Piano Instrument Plugin

> **Superseded look.** The plugin's editor now follows the **Zanders Plugins Designs**
> design system (the rack-hardware look shared by every Zanders plug-in; see
> `Source/Zanders/` and the root README). This handoff is kept for provenance: its
> parameters, presets and behaviour notes still hold, its colours, type and layout do not.

## Overview
ZandersPiano is a virtual **grand piano instrument plugin** for Ableton Live (and any
VST3/AU/CLAP host). This package documents the **"Neon Grand" UI** — a dark, landscape
plugin panel with a spectrum-gradient accent palette — and the behavior every control
must drive. The goal is a loadable native plugin whose UI is a pixel-accurate recreation
of the bundled design and whose controls actually affect a sampled grand-piano sound.

## About the Design Files
The files in this bundle are **design references created in HTML** (a streaming "Design
Component" prototype). They show the intended **look and behavior** — they are **not**
production code to ship. Your job is to **recreate this UI in a real audio-plugin
codebase** and wire the controls to a working synthesis/sampling engine.

A browser/HTML layer cannot run as an Ableton plugin — Ableton loads native plugin
binaries. Recommended target stack:

- **JUCE (C++)** → builds VST3 + AU (+ CLAP via clap-juce-extensions) from one project.
  This is the standard, best-supported path and what the rest of this doc assumes.
- Alternatives: **iPlug2** (C++), or **nih-plug** (Rust) if the team prefers Rust.

If you want to keep the HTML UI verbatim, JUCE supports a `WebBrowserComponent`/WebView
UI — but a **native juce::Component recreation** is strongly recommended for performance,
DPI handling, and parameter automation. The values in this doc are exact enough to
rebuild it natively.

## ⚠️ The sound: samples are required
A convincing grand piano is **recorded audio**, not procedural code. The engine
(velocity layers, note decay, sustain/pedal behavior, mic mixing) can all be built from
this spec, but it needs a **multi-sampled grand piano library** to load:

- **Salamander Grand Piano** (Yamaha C5, CC-BY, free, 16 velocity layers) — great default.
- Any commercial/again-licensed SFZ or per-note WAV set.

Without samples, fall back to a synthesized tone for development, but the shipping
product needs real samples. Budget for sourcing/licensing them.

## Fidelity
**High-fidelity (hifi).** Final colors, typography, spacing, and interactions are all
specified below. Recreate the UI pixel-accurately. Exact hex values, fonts, sizes, and
radii are given in **Design Tokens**.

---

## The single screen / view

### Plugin Editor — "Neon Grand"
- **Purpose**: the plugin's editor window. The musician plays via MIDI (or the on-screen
  keyboard), blends three mic positions, toggles sustain/mono, switches presets, and
  shapes tone. All of it feeds one sampled grand-piano voice engine.
- **Target editor size**: design the panel at **852 × ~470 px** (the inner dark card).
  The HTML mock draws it inside a 900px-wide outer frame with 24px horizontal / 26px
  vertical padding; the gray page background and the outer "Neon — grand piano" label are
  **mock scaffolding only — do not reproduce them.** Only the dark rounded card is the plugin.
  Make the editor resizable if practical, but a fixed ~852×470 is acceptable for v1.
- **Overall layout** (inside the card, top→bottom):
  1. **Header row** (`margin-bottom:20px`): left = wordmark + "GRAND" pill; right = preset
     label + 4 preset chips.
  2. **Main row** (`display:flex; gap:26px`): a **left column** (`flex:1.25`) and a
     **right column** (`flex:1`).
     - Left column: MIC BLEND header (+ STEREO readout + VIEW flip button), three mic
       knobs, a MONO checkbox, the STEREO IMAGE meter, the OUTPUT meter.
     - Right column: the big SUSTAIN button, the VOICING spectrum, then a 2-column grid
       of 5 sliders.
  3. **Keyboard** (`margin-top:22px`, separated by a 1px top border): label "C2 — C5"
     then a 3-octave on-screen keyboard, 96px tall.

---

## Components (exact spec)

### Header
- **Wordmark**: text `ZandersPiano` written as one word. `Zanders` in `#e8ecf3`
  (inherits card color), `Piano` wrapped in a span colored `#5e93ff`.
  Font: Space Grotesk, 17px, weight 600, letter-spacing −0.01em.
- **GRAND pill**: text "GRAND", 10px/600, letter-spacing 0.14em, color `#5e93ff`,
  background `rgba(94,147,255,0.12)`, border-radius 20px, padding 4px 11px.
- **PRESET label**: "PRESET", 9px, letter-spacing 0.18em, color `#7e8794`, JetBrains Mono.
- **Active preset name**: 11px/600, color `#cfd4dc`, min-width 92px. Shows the current
  preset's full name ("Concert Grand", "Felt Intimate", "Pop Upright", "Cinematic").
- **Preset chips** (4): labels shown are short — "Concert", "Felt", "Pop", "Cinematic".
  10px/600, padding 7px 13px, border-radius 8px. Row uses `display:flex; gap:6px`.
  - **Inactive chip**: background `rgba(255,255,255,0.05)`, color `#8a93a3`, no shadow.
  - **Active chip**: background `linear-gradient(90deg,#34d8ff,#8b7bff)`, color `#081019`,
    box-shadow `0 0 16px rgba(94,147,255,0.45)`.
  - Clicking a chip makes it active (others revert), updates the preset name label, and
    loads that preset's parameter values (see **Presets** table).

### Mic knobs (×3: CLOSE, MAIN, ROOM)
- Laid out in a row: `display:flex; align-items:center; justify-content:space-around; gap:14px`.
- Each knob cell: `display:flex; flex-direction:column; align-items:center; gap:12px`.
- **Knob graphic**: 104×104px hit area. A circular **270° arc gauge** (gap at the bottom):
  - Track ring: radius 28 (in an 80×80 viewBox), stroke-width 4, color `rgba(255,255,255,0.12)`,
    270° of arc. (The SVG is rotated 135° so the gap sits bottom-center.)
  - Value ring: same geometry, stroke = the mic's color, arc length = `level × 270°`,
    with a colored glow (`drop-shadow(0 0 (3 + level×9)px <color>)`).
  - Center dot: filled circle, radius `4 + level×5`, mic color, same glow.
- **Mic colors**: CLOSE = `#34d8ff` (cyan), MAIN = `#8b7bff` (purple), ROOM = `#ff5fa8` (pink).
- **Label**: mic name, 11px/600, letter-spacing 0.12em, color `#cfd4dc`.
- **Value**: `<n>%`, JetBrains Mono 11px, colored in the mic's color, margin-top 3px.
- **Interaction**: drag **up/down** to set level 0–100% (vertical drag; up = increase).
  Sensitivity in the mock = `0.005 per px` of vertical movement. Map to a host parameter.
- **MONO override**: when MONO is on, all three knobs (rings, dots, value text) render in
  grey `#8a93a3` with a reduced fixed glow (2.5px). When MONO is off, restore mic colors.

### MONO checkbox
- A clickable row: 15×15px box + label "MONO" (10px/600, letter-spacing 0.12em).
- **Unchecked**: box background transparent, border `1.5px solid rgba(255,255,255,0.25)`,
  no glow; label color `#7e8794`; no checkmark.
- **Checked**: box background `#5e93ff`, border `#5e93ff`, glow `0 0 10px rgba(94,147,255,0.6)`;
  a `#081019` checkmark shows; label color `#cfd4dc`.
- Sits directly above the STEREO IMAGE meter.

### STEREO IMAGE meter
- Label row: "STEREO IMAGE" (10px, `#7e8794`) + value (JetBrains Mono, `#cfd4dc`).
- Track: 10px tall, border-radius 5px, background `rgba(255,255,255,0.07)`.
- Fill: an absolutely-positioned band centered on the track; its **width = stereo spread**.
  Background `linear-gradient(90deg,#34d8ff,#8b7bff,#ff5fa8)`, glow `0 0 8px rgba(94,147,255,0.45)`,
  transitions `left .12s, width .12s`. A 1px center tick sits at 50%.
- Below: L / R channel labels (JetBrains Mono 8px, `#5b6470`).
- **Derived value** (not a separate control): stereo width is computed from the mic blend —
  `stereoW = (close×0.18 + main×0.62 + room×1.0) / (close+main+room)`, range 0..1.
  The displayed percentage = `round(stereoW×100)`. The fill half-width % = `8 + stereoW×38`.
- **MONO on**: value text shows `MONO`, fill collapses to a thin centered sliver
  (left 49.2%, width 1.6%), fill color flat grey `#7e8794`, track opacity 0.55.
- **Perspective flip** swaps the L and R labels (see VIEW button).

### VIEW (perspective flip) button
- Top-right of the MIC BLEND header. Pill: JetBrains Mono 9px, color `#cfd4dc`,
  background `rgba(255,255,255,0.05)`, border `1px solid rgba(94,147,255,0.3)`,
  border-radius 7px, padding 5px 10px. Contains "VIEW" (in `#7e8794`), the current label,
  and a `⇕` glyph (`#5e93ff`).
- Toggles between **PLAYER** and **AUDIENCE**. Effect: swaps the stereo L/R channel
  orientation (i.e., flips the stereo field) and the L/R labels under the meter.

### OUTPUT meter
- Label "OUTPUT" + a dB readout (JetBrains Mono, `#cfd4dc`).
- Track: 6px tall, border-radius 3px, `rgba(255,255,255,0.1)`.
- Fill width = current output level; background
  `linear-gradient(90deg,#34d8ff,#8b7bff,#ff5fa8,#ffc24b)`, glow `0 0 8px rgba(255,130,90,0.4)`.
- In the mock this is a live level meter driven by summed note energy; dB readout maps
  roughly `-42 dB … 0 dB`. In the plugin, drive it from the real output RMS/peak.

### SUSTAIN button
- Full-width, 48px tall, border-radius 12px, weight 700, letter-spacing 0.16em, 14px.
  Contains a 9×9px square indicator + label.
- **Off ("SUSTAIN")**: background `rgba(255,255,255,0.06)`, color `#e8ecf3`,
  inset shadow `inset 0 1px 0 rgba(255,255,255,0.06)`, border `1px solid rgba(255,255,255,0.12)`.
  Indicator color `#e8ecf3`, glow `rgba(94,147,255,0.8)`.
- **On ("PEDAL DOWN")**: background `linear-gradient(180deg,#5e93ff,#8b7bff)`, color `#fff`,
  shadow `0 0 22px rgba(94,147,255,0.5), inset 0 1px 0 rgba(255,255,255,0.3)`,
  border `1px solid rgba(150,170,255,0.6)`. Indicator white, glow white.
- Behaves like the sustain (damper) pedal: while on, released notes ring out instead of
  damping. **Must also respond to MIDI CC64 (sustain pedal)** and reflect that state.

### VOICING spectrum
- Label "VOICING" + a word readout (`WARM` / `NEUTRAL` / `BRIGHT`) in `#ffc24b`.
  The word derives from the TONE value: `<0.34 WARM`, `>0.66 BRIGHT`, else `NEUTRAL`.
- A row of **40 bars** (`display:flex; gap:2px; height:60px; align-items:flex-end`),
  each colored along the cyan→purple→pink→amber spectrum by its index. In the mock the
  bar heights animate from live note energy + a wobble + the TONE tilt. In the plugin,
  drive from a real FFT of the output (preferred) or keep the energy-driven animation.

### Sliders (×5) — 2-column grid
- Grid: `grid-template-columns:1fr 1fr; gap:14px 22px`, with an 18px top padding and a
  1px top border `rgba(255,255,255,0.06)` above it.
- Order & labels: **REVERB, TONE, DYNAMICS** (these three use the cyan→purple gradient
  `linear-gradient(90deg,#34d8ff,#8b7bff)`), **PEDAL NOISE, KEY NOISE** (these two use the
  pink→amber gradient `linear-gradient(90deg,#ff5fa8,#ffc24b)`). 5 items → last grid cell empty.
- Each slider: label (10px, `#7e8794`, letter-spacing 0.08em) + value `<n>%` (JetBrains
  Mono, `#cfd4dc`). Track 4px tall, `rgba(255,255,255,0.1)`. Filled portion uses the
  group gradient. Thumb: 13×13px circle, `#e8ecf3`, shadow `0 1px 4px rgba(0,0,0,0.5)`.
- **Interaction**: horizontal drag sets 0–100%. Map each to a host parameter.

### On-screen keyboard
- Label "C2 — C5" (JetBrains Mono 9px, `#7e8794`, letter-spacing 0.18em).
- **21 white keys** spanning 3 octaves (C2–C5), with black keys (sharps) in the standard
  pattern (after white indices 0,1,3,4,5 within each 7-white octave).
- White keys: `flex:1` columns, fill `#e9edf1`, 1px right border `rgba(0,0,0,0.35)`,
  border-radius `0 0 4px 4px`, inset bottom shadow for depth.
- Black keys: absolutely positioned, width ≈ 62% of a white key, height 61% of the
  keyboard, fill `#11151b`, border-radius `0 0 3px 3px`.
- **Press state**: white → `#bdeeff`, black → `#1f6f8f`; both gain a glow
  `0 0 16px <accent>, inset 0 0 10px <accent>` (accent `#34d8ff`) and translateY(2px).
- Pressing a key (mouse/touch **and** incoming MIDI note-on) must **trigger the voice
  engine** and light the key; note-off releases it. Velocity should come from MIDI; for
  mouse, use a fixed velocity (e.g. 100) or derive from click position.

---

## Interactions & Behavior
- **Smoothing**: in the mock, every parameter (`cur[k]`) eases toward its target at
  `min(1, dt×8)` per frame. Implement equivalent parameter smoothing in the audio thread
  to avoid zipper noise (e.g. `juce::SmoothedValue`, ~20–40ms ramp).
- **Note envelope model** (mock approximation of piano behavior):
  - Held note: slow amplitude decay, rate `k = 0.45/s`.
  - Released, **sustain on**: keeps ringing, rate `k = 0.7/s`.
  - Released, **sustain off**: damps fast, rate `k = 7.5/s`.
  - Voice culled when amplitude < 0.012.
  These are visual placeholders — the **real decay comes from the samples**; use the
  sustain logic to decide whether to let a sample ring or apply a fast release envelope.
- **Sustain** responds to both the on-screen button and **MIDI CC64**.
- **Preset chip** click: load preset values (with smoothing), update active styling +
  name label.
- **Mic knob** drag (vertical) and **slider** drag (horizontal) update parameters live.
- **MONO** collapses the stereo image and greys the knobs (visual), and should sum the
  output to mono in the engine.
- **VIEW** toggles PLAYER/AUDIENCE → flips stereo L/R.
- Transitions: stereo-image fill animates `left/width` over 120ms; sustain button over 150ms.

## State Management → Plugin Parameters
Expose these as automatable host parameters (all 0..1 unless noted). Defaults below are
the "Concert Grand" preset.

| Parameter      | Type            | Default | Notes |
|----------------|-----------------|---------|-------|
| `reverb`       | float 0..1      | 0.55    | room/space amount |
| `tone`         | float 0..1      | 0.60    | brightness/EQ tilt; drives VOICING word |
| `dynamics`     | float 0..1      | 0.70    | velocity→level curve depth |
| `pedalNoise`   | float 0..1      | 0.35    | mechanical pedal noise level |
| `keyNoise`     | float 0..1      | 0.25    | key-release/mechanical noise level |
| `micClose`     | float 0..1      | 0.35    | close-mic blend |
| `micMain`      | float 0..1      | 0.85    | main-mic blend |
| `micRoom`      | float 0..1      | 0.45    | room-mic blend |
| `sustain`      | bool            | false   | also bound to MIDI CC64 |
| `mono`         | bool            | false   | sum output to mono; greys knobs |
| `perspective`  | enum 2 (player/audience) | player | flips stereo L/R |
| `preset`       | enum 4          | Concert Grand | loads the rows below |

`stereoWidth` and the `OUTPUT` dB readout are **derived/metered**, not stored controls.

## Presets
| Preset         | reverb | tone | dynamics | pedalNoise | keyNoise | micClose | micMain | micRoom |
|----------------|:-----:|:----:|:--------:|:----------:|:--------:|:--------:|:-------:|:-------:|
| Concert Grand  | 0.55  | 0.60 | 0.70     | 0.35       | 0.25     | 0.35     | 0.85    | 0.45    |
| Felt Intimate  | 0.40  | 0.30 | 0.50     | 0.20       | 0.15     | 0.70     | 0.50    | 0.20    |
| Pop Upright    | 0.30  | 0.72 | 0.55     | 0.30       | 0.40     | 0.80     | 0.55    | 0.15    |
| Cinematic      | 0.82  | 0.50 | 0.82     | 0.50       | 0.30     | 0.25     | 0.60    | 0.90    |

## Design Tokens
**Colors**
- Card background: `radial-gradient(120% 90% at 50% -20%, #1a2030 0%, #0a0b12 60%)`
- Card border: `rgba(255,255,255,0.06)`; card shadow `0 18px 50px rgba(0,0,0,0.4)`
- Text primary `#e8ecf3`; secondary `#cfd4dc`; muted `#7e8794`; faint `#5b6470` / `#8a93a3`
- Brand blue `#5e93ff`
- Spectrum accents: cyan `#34d8ff`, purple `#8b7bff`, pink `#ff5fa8`, amber `#ffc24b`
- Active-on text/ink `#081019`
- Spectrum gradient (4-stop): `#34d8ff → #8b7bff → #ff5fa8 → #ffc24b`
- Cool gradient (2-stop): `#34d8ff → #8b7bff`; warm gradient: `#ff5fa8 → #ffc24b`
- Keyboard: white `#e9edf1` / pressed `#bdeeff`; black `#11151b` / pressed `#1f6f8f`

**Typography**
- UI sans: **Space Grotesk** (400/500/600/700)
- Mono/readouts: **JetBrains Mono** (400/500/700)
- Sizes used: 8, 9, 10, 11, 14 (sustain), 17 (wordmark) px. (The 30px H1 and 12–15px
  intro text are mock-page scaffolding, not part of the plugin.)

**Radii**: card 16px; sustain 12px; preset chip 8px; VIEW pill 7px; mono box 4px;
slider track 2px; meters 3–5px.

**Spacing**: card padding 24px 26px; main-row gap 26px; section margins 14–22px;
slider grid gap 14px×22px; mic row gap 14px.

**Shadows / glows**: see each component above (all glows are colored `drop-shadow` /
`box-shadow` using the accent palette).

## Assets
- **Fonts**: Space Grotesk + JetBrains Mono (Google Fonts). Bundle the font files with the
  plugin rather than fetching at runtime.
- **No bitmap/icon assets** — every graphic (knob gauges, checkmark, keyboard, meters,
  spectrum) is drawn with vectors/CSS. Recreate with the framework's vector drawing.
- **Piano samples**: NOT included — must be sourced (see "The sound" above).

## Reference screenshots (`screenshots/`)
High-resolution captures of the actual UI — the **source of truth for layout and color**.
Match these pixel-for-pixel. (Each shows only the plugin card; the gray page in the live
prototype is mock scaffolding.)

- `01-default-concert-grand.png` — default state: Concert Grand preset, stereo, sustain
  off, mics in color (Close 35 / Main 85 / Room 45).
- `02-sustain-pedal-down.png` — SUSTAIN engaged: button shows "PEDAL DOWN" with the blue
  gradient + glow; output meter lifts.
- `03-mono-on.png` — MONO checked: knobs and values render grey, STEREO reads "MONO",
  stereo-image band collapses to center.
- `04-audience-view-keys-playing.png` — AUDIENCE perspective (L/R labels swapped) with
  four keys held: pressed keys glow cyan, voicing spectrum and output respond.
- `05-cinematic-preset.png` — Cinematic preset loaded: note the repositioned mic knobs
  (Close 25 / Main 60 / Room 90) and the updated slider values + stereo width (75%).

## Files in this bundle (design references)
- `Zanders Piano Neon.dc.html` — the full Neon Grand UI + the behavior logic (the
  `class Component` script block documents every derived value and interaction).
- `Keyboard.dc.html` — the reusable on-screen keyboard component (note-index mapping,
  press/release glow, `whites` count, `on-press`/`on-release` callbacks).
- `support.js` — runtime for the HTML prototype only. **Not needed** for the native
  plugin; included so the HTML files open and run for reference.

### How to preview the reference
Open `Zanders Piano Neon.dc.html` in a browser (it loads `support.js` from the same
folder). Everything is interactive: drag knobs/sliders, click presets, toggle sustain/
mono, flip the view, and play the keyboard.
