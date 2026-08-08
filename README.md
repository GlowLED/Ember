# Ember

Linux-first DAW for calm, warm music.

## M2 highlights

- Warm synth presets, felt-key multisamples, soft percussion, and a searchable user sample library.
- EQ, compression, gate, algorithmic reverb, tape delay, saturation/tone, stereo utility, inserts, and a shared reverb send.
- Piano-roll note editing, velocity, CC1 lane, 50% quantise, humanise, MIDI import/export, and persistent generic CC learn.
- Waveform timeline editing with trim, split, duplicate, fades, crossfades, take selection, and section-based comping.
- VST3 scan/load/UI hosting, audio/MIDI device settings, versioned JSON projects, autosave, and shared undo.

## Building

### Prerequisites

Install Linux dependencies (Ubuntu/Debian):

```bash
sudo apt-get update
sudo apt-get install -y \
  libasound2-dev \
  libjack-jackd2-dev \
  libcurl4-openssl-dev \
  libfreetype-dev \
  libfontconfig1-dev \
  libx11-dev \
  libxcomposite-dev \
  libxcursor-dev \
  libxext-dev \
  libxinerama-dev \
  libxrandr-dev \
  libxrender-dev \
  libxi-dev \
  libgl1-mesa-dev
```

### Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Ember -j$(nproc)

# Optional automated model/DSP checks
cmake --build build --target EmberTests -j$(nproc)
ctest --test-dir build --output-on-failure
```

### Run

```bash
./build/src/Ember_artefacts/Release/Ember
```

## Milestones

- **M0** ✅ Skeleton - Repo layout, CMake, Tracktion Engine v3.2.0, CI
- **M1** ✅ Timeline + recording core
- **M2** ✅ Composition & editing
- **M3** 📋 Mixing & export
- **M4** 📋 Release

## License

GPLv3 - see [LICENSE](LICENSE)
