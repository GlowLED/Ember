# AGENTS.md

Linux-first DAW (C++20, CMake, JUCE + Tracktion Engine v3.2.0). GPLv3. In active M1 development (timeline + recording core); the working tree frequently holds uncommitted work-in-progress.

## Build

Dependencies (Ubuntu/Debian): the `apt-get install` list in `README.md`. No webkit (`JUCE_WEB_BROWSER=0`).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Ember -j$(nproc)
```

- **Always pass `--target Ember`.** A plain `cmake --build build` also compiles Tracktion's `examples/` targets (Benchmarks, TestRunner, DemoRunner) because `third_party/tracktion_engine/CMakeLists.txt` calls `add_subdirectory(examples)` unconditionally. The `Benchmarks` target needs `ladspa.h` (not in the README dep list) and fails to compile. The `Ember` target itself does not need LADSPA.
- Build is slow (full JUCE + Tracktion compile); incremental rebuilds are fine.
- The built binary is `build/src/Ember_artefacts/Release/Ember`. The `./build/src/Ember` path in `README.md` is stale.
- There is no app test framework, lint, or formatter config. Verification for app code = a successful `--target Ember` build.

## Submodule

`third_party/tracktion_engine` is a submodule pinned to `v3.2.0`; it vendors JUCE as its own nested submodule.

- After clone: `git submodule update --init --recursive`.
- Do not edit files under `third_party/` — treat the whole subtree as pinned upstream.
- Check `git submodule status` if a "modified submodule" appears in `git status` before assuming worktree is clean.

## Architecture

- `src/Engine/` owns the Tracktion model: `EmberEngine` wraps `te::Engine` (+ device manager); `EditHolder` owns the `te::Edit`, is a `juce::Timer` driving the transport, and is the single hub UI components talk to (callbacks `onEditChanged` / `onTransportChanged`).
- `src/UI/` (`TransportBar`, `TimelineComponent`, `TrackComponent`) is dumb UI that reads the edit through `EditHolder`; UI is rebuilt from the model, not the other way around.
- Per `docs/PRD.md`: all mutations must go through `Edit::getUndoManager()` (shared undo stack). Keep the `Engine`-owns-model / UI-reads-model split; don't let UI mutate the edit directly.

## Source-file registration

`src/CMakeLists.txt` lists every source file explicitly in `target_sources` — new `.h`/`.cpp` files under `src/` must be added there or they won't compile. The JUCE module compile definitions (`JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`, `JUCE_PLUGINHOST_VST3=1`, `JUCE_MODAL_LOOPS_PERMITTED=1`) are set once at the target level; keep them.

## Project files

`.ember` files are Tracktion edit files. A fresh "new project" writes a throwaway `Ember_temp.ember` in the system temp dir (see `EmberEngine::createNewEdit`). `docs/PRD.md` is the authoritative product/architecture spec; `README.md` milestones track progress.
