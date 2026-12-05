# Swell Balance

Adaptive spectral balancer by Swell Audio — VST3 / AU, built with JUCE 8 for macOS (Apple Silicon).

![Swell Balance](docs/images/swell-balance-ui.png)

## Build

```bash
git clone --recurse-submodules https://github.com/sevYOnDaTracks/Swell-Balance.git
cd Swell-Balance
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The plugin is copied to `~/Library/Audio/Plug-Ins` (VST3 and Components) after the build.

## Tests

- `SwellBalanceTests <music.wav> <outdir>` — offline DSP tests
- `SwellBalanceHostTest <music.wav> <report>` — loads the built VST3 / AU like a host
- `SwellBalancePresetTests check | zoom | tutorial ...` — preset bank and interface tests
- `SwellBalanceUISnapshot <music.wav> <out.png> [scale] [preset] [density]` — interface capture with audio

Design notes: [docs/DESIGN.md](docs/DESIGN.md).
