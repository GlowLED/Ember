# Ember

Linux-first DAW for calm, warm music.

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
cmake --build build -j$(nproc)
```

### Run

```bash
./build/src/Ember
```

## Milestones

- **M0** ✅ Skeleton - Repo layout, CMake, Tracktion Engine v3.2.0, CI
- **M1** 🚧 Timeline + recording core
- **M2** 📋 Composition & editing
- **M3** 📋 Mixing & export
- **M4** 📋 Release

## License

GPLv3 - see [LICENSE](LICENSE)
