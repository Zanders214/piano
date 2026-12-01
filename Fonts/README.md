# Bundled fonts

These TrueType fonts are embedded into the plugin binary via `juce_add_binary_data`
(see the root `CMakeLists.txt`) and loaded at runtime by `Zanders::Fonts`
(`Source/Zanders/ZandersTheme.cpp`). They are the two faces of the Zanders Plugins
Designs system: the condensed sans for every engraved legend, the mono for every
number that changes.

| File                            | Family / weight         | Used for                                   |
|---------------------------------|-------------------------|--------------------------------------------|
| `BarlowCondensed-SemiBold.ttf`  | Barlow Condensed 600    | key legends (SUSTAIN, MONO, AUDIENCE)      |
| `BarlowCondensed-Bold.ttf`      | Barlow Condensed 700    | wordmark, section and LED legends          |
| `IBMPlexMono-Medium.ttf`        | IBM Plex Mono 500       | all numeric read-outs and meter axes       |

## Licensing

Both families are licensed under the **SIL Open Font License, Version 1.1**, which
permits bundling and redistribution inside an application. The full license texts
are included here and must travel with the fonts:

- `OFL-BarlowCondensed.txt` — Barlow © 2017 The Barlow Project Authors
  (https://github.com/jpt/barlow)
- `OFL-IBMPlexMono.txt` — IBM Plex © 2017 IBM Corp.
  (https://github.com/IBM/plex)
