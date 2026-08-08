# Ember — Product Requirements Document

- **Version:** 0.1 (draft)
- **Status:** Working draft
- **Audience:** Development blueprint (primary); also useful for prospective contributors
- **Language:** English

---

## 1. Overview

### 1.1 One-line positioning

> Ember is a free, open-source, Linux-first digital audio workstation for people who make calm, warm music — acoustic instruments, soft electronic textures, and slow, spacious arrangements.

### 1.2 Vision

A modern DAW that treats Linux as a first-class citizen and gives creators of ambient, acoustic and light-electronic music a tool that feels warm and intentional out of the box: honest recording, gentle built-in instruments, and spatial, tape-flavored mixing — without requiring hardware, subscriptions, or fighting the operating system.

### 1.3 Background & motivation

- Desktop DAWs are dominated by proprietary products; serious open-source options exist (e.g. Ardour) but are general-purpose and hard to approach.
- The Linux audio stack (PipeWire, JACK, ALSA) is mature, yet most commercial DAWs still treat Linux as an afterthought.
- There is a large community making meditative, acoustic and "bedroom-calm" electronic music who value a warm, low-pressure tool over a feature-saturated one.
- Ember intentionally scopes v1 to a focused, excellent experience for this aesthetic rather than a general-purpose DAW.

### 1.4 Name

Ember — a warm, glowing remnant; evokes the product's warm, organic character. (Chosen after `Meadowlark` was found to collide with an existing open-source DAW.)

### 1.5 References

- Engine: [Tracktion Engine](https://github.com/Tracktion/tracktion_engine) (GPLv3 / commercial)
- UI framework: [JUCE](https://github.com/juce-framework/JUCE) (GPLv3 / commercial)
- License of this project: GPLv3 (see `LICENSE`)

---

## 2. Target User & Persona

### 2.1 Persona

**Primary persona — "the calm creator".**

A musician or producer making music that is *slow, warm, and spacious*: acoustic guitar or piano recorded at home, layered with soft synth pads, light percussion, field-recorded textures, and generous reverbs. Examples of the vibe: sanctuary-like ambient, lofi-acoustic, soft neo-classical, ambient-house.

Characteristics:

- Comfortable with computers but not necessarily a Linux expert; values software that "just works" on Linux.
- May record a real instrument into the computer; also composes heavily with MIDI and software instruments.
- Prefers few, high-quality choices over endless plugin catalogs.
- Cares about sound quality and latency when playing live takes.
- Wants to finish and publish (Bandcamp, streaming, personal releases) without a mastering engineer.

**Secondary persona — "the tinkerer / open-source enthusiast".**

A developer or power user who contributes to, extends, or builds on Ember. Values open standards, clean architecture, and honest licensing.

### 2.2 Workflow (what "creating with Ember" looks like)

1. Start a new project; set tempo and meter.
2. Record a live acoustic take (guitar, voice, keys) with monitoring; or drag in an existing recording.
3. Compose supporting parts on MIDI tracks using built-in instruments (piano, pads, textures).
4. Add atmosphere: reverbs, delays, tape-style saturation; automate them over the arrangement.
5. Mix quietly to taste; render the master and stems for distribution.

### 2.3 What Ember is *not* for (v1)

- Beat-oriented loop jamming on a clip-launcher (Session view is a later-phase feature).
- Large-scale cinematic scoring workflows.
- Heavy rock/metal production with hundreds of tracks.
- Collaborative/cloud workflows.

---

## 3. Product Principles

1. **Linux is first-class.** Ember is developed on Linux first: deb/AppImage packaging, PipeWire/JACK/ALSA support, Wayland and X11, realtime audio tuning, no webkit dependency. Non-Linux platforms may follow later but never lead.
2. **Open source, honestly.** GPLv3 throughout (JUCE + Tracktion Engine are GPL-compatible). No telemetry, no account required, no cloud lock-in. Works fully offline.
3. **Performance is a feature.** Low monitoring latency, reliable realtime audio, no audible glitches (xruns) during normal use, fast project load and render.
4. **Warmth by default.** Built-in instruments and effects are curated toward a warm, gentle, high-quality sound. Fewer, better choices.
5. **The engine is the model.** The UI and any future automation share one data model and one undo stack — the software stays consistent and scriptable.
6. **Consistency of the edit.** Every modification (UI or otherwise) goes through the same undoable command path, so nothing can corrupt the project state.

---

## 4. Core Scenarios (user stories)

### S1 — Record a live take
As a guitarist at home, I want to arm a track, hear myself with low latency, and record a clean take so I can build a song around my playing.

### S2 — Layer a MIDI part
As a composer, I want a piano/pad MIDI track with built-in instruments, editable in a piano roll, so I can write the supporting arrangement without buying any plugins.

### S3 — Add atmosphere
As a producer, I want big reverbs, delays and gentle saturation on sends, so the track breathes with the calm, spacious character I want.

### S4 — Edit honestly
As a musician, I want to cut, fade, and re-record my takes and quantize MIDI without destroying the human feel, so my music stays warm and organic.

### S5 — Finish and publish
As a creator, I want to render a master WAV and stems at any length/format, so I can upload to my distribution channel without needing another tool.

---

## 5. v1 Scope

v1 is a **timeline-first** DAW. Each epic has a goal, key capabilities, and acceptance criteria.

### In scope

#### E1 — Project & timeline editing
Goal: create, save, and navigate a song project.

Capabilities:
- New/open/save projects (`.ember` — see E12) with undo across sessions.
- Tempo & time signature per project; tempo automation.
- Transport: play, stop, record, loop region, metronome.
- Audio and MIDI tracks; track mute/solo/record-arm; track rename, color, reorder.
- Clips on a timeline with drag, resize, copy, split, and snapping.

Acceptance criteria:
- Create a 4/4 96 BPM project, add 4 tracks (2 audio, 2 MIDI), place clips, play with the metronome — audible and stable on a stock Linux laptop.
- Undo/redo works across create/edit/delete of tracks and clips.

#### E2 — Audio recording & editing
Goal: record and edit real instruments with confidence.

Capabilities:
- Arm track, input monitoring with low latency (see NFR), record on transport.
- Punch-in/out recording; multiple takes with take management.
- Non-destructive clip editing: split, trim, fade in/out, crossfade, mute region, gain envelope on clips.
- Basic comping across takes on a single track.
- Playback of stereo and multi-channel audio; varispeed/tape-style playback not required for v1.

Acceptance criteria:
- Record 3 takes of a guitar part, comp the best sections, apply fades — no audible artifacts at 64-sample buffer.
- Undo restores a mistakenly deleted take.

#### E3 — Audio device & low-latency I/O
Goal: reliable, low-latency audio on Linux.

Capabilities:
- Device selection (PipeWire/JACK via JACK API, ALSA); sample rate 44.1–96 kHz; buffer size selection; device hot-swap handling.
- Input/output routing for multi-channel interfaces; per-track input/output assignment (v1: mono/stereo).
- Realtime thread setup and xrun reporting (see E13).

Acceptance criteria:
- Latency meter shows round-trip latency; monitoring usable at ≤10 ms under typical loads.
- Sample-accurate playhead display.

#### E4 — Built-in instruments
Goal: a curated, warm instrument set, no third-party plugins required.

Capabilities:
- **Warm synthesizer**: pad/keys-oriented subtractive/simple-synthesis engine — oscillators, filter, envelope, LFO, chorus; a curated preset library tuned for ambient/soft tones (e.g. pads, keys, soft leads, evolving textures).
- **Sampler**: map audio samples across the keyboard (piano-like multi-sample, one-shots, sustained textures); pitch-shift/time-stretch playback; ADSR; loop mode; basic round-robin.
- **Light percussion sampler**: one-shot drum/percussion rack for soft percussion (shaker, frame-drum-like hits, mallets), with velocity layers.

Acceptance criteria:
- Ship with default presets that let a user make a warm pad, a piano-ish part, and light percussion using only built-in instruments.
- Instruments appear as standard plugin instances on tracks (see E6 infrastructure).

#### E5 — Built-in effects
Goal: a complete, warm FX chain for mixing.

Capabilities:
- **Full standard suite**: parametric EQ, compressor/limiter, gate, reverb (algorithmic; convolution optional), delay (incl. tape-style), saturation/tone (gentle harmonic coloring), utility (gain, phase, stereo width).
- Sends/returns and insert chains per track (see E9).
- Curated default presets biased toward warm, transparent, gentle settings.

Acceptance criteria:
- Insert EQ → Comp → Saturation and route two tracks into a shared reverb send; sound is clean and musical.
- All effects host-automatable (see E8/E10).

#### E6 — Plugin hosting (VST3)
Goal: use third-party VST3 instruments and effects.

Capabilities:
- Scan VST3 plugins (default Linux search paths + user-specified dirs); rescan and cache; plugin list in a browser.
- Instantiate VST3 on tracks; parameter automation and state save/restore inside projects.
- Plugin GUI hosting (embedding in X11/Wayland-compatible window); fallback generic editor.

Acceptance criteria:
- Install a common open-source VST3 synth, add it to a track, save/reopen project, automation intact.

#### E7 — Sample & preset browser
Goal: fast, pleasant access to built-in and user content.

Capabilities:
- Browse filesystem for audio (wav/flac/ogg/mp3 read), drag & drop onto tracks or into the sampler.
- Built-in content: curated sample pack and instrument presets shipped with Ember.
- Favorites/last-used; search by name/tag (v1: simple name filter).
- User content directories configurable; no telemetry of usage.

Acceptance criteria:
- Drag a wav onto an audio track (creates clip) and into the sampler (becomes a key-mapped zone) in two gestures.

#### E8 — MIDI editing & human feel
Goal: compose and refine MIDI with a warm, human result.

Capabilities:
- Piano roll: note insert/select/move/resize/delete, velocity editing, zoom, snap; MIDI CC automation lanes.
- Quantization (grid) and **humanization** (amount slider, per-note randomization) with swing.
- MIDI learn for external MIDI controllers; simple step entry via on-screen piano; MIDI file import/export.
- Track transposition; per-note and per-clip controls.

Acceptance criteria:
- Record a loose MIDI take from a controller, quantize 50% + slight humanize — groove is tightened without sounding robotic.

#### E9 — Mixer
Goal: a clear, calm mixing surface.

Capabilities:
- Per-track channel strip: fader, pan, mute/solo, meter (peak + integrated RMS-ish), clip indicator.
- Insert FX chain and send/return buses per track; stereo and (v1) simple mono/stereo handling.
- Master bus with FX inserts and meter; per-track output routing to buses.
- Group/sub-mix buses.

Acceptance criteria:
- Route drums->bus, bus->master, insert master limiter; meters move, automation of fader works; rendering reflects the mix (see E11).

#### E10 — Automation
Goal: expressive, easy automation.

Capabilities:
- Automation curves for track fader/pan and plugin parameters; editable breakpoints and bezier-curve smoothing.
- Record automation live from faders; draw/edit lanes.
- Automation survives save/reopen and render.

Acceptance criteria:
- Automate a reverb send to swell across a bar; curve smooth, precise, and reversible via undo.

#### E11 — Render & export
Goal: get finished audio out.

Capabilities:
- Render entire edit or loop region to WAV (mono/stereo), 44.1/48/96 kHz, 16/24/32-bit float.
- Render **stems** (per-track or per-bus files) for archive or external mixing.
- Master-bus processing applied; dither option; interleaved output.
- (Optional, nice-to-have) bounce in place for MIDI/plugin tracks.

Acceptance criteria:
- Render a 3-minute project + 6 stems in under ~30 s on a mid-range laptop; files are sample-accurate at region boundaries.

#### E12 — Project persistence & undo
Goal: nothing lost, everything reversible.

Capabilities:
- Project file format (JSON-based) storing full edit state: tracks, clips, takes, plugins + states, automation, tempo, settings.
- `juce::UndoManager`-backed undo/redo shared by UI and future automation; unlimited-level (bounded memory) history; project autosave + crash recovery (backup file).
- External media referenced by path with missing-file resolution dialog.

Acceptance criteria:
- Close without saving, reopen from autosave with no data loss; undo works across plugin add/remove and full state restore.

#### E13 — Packaging & realtime tuning (Linux-first)
Goal: a proper, first-class Linux product.

Capabilities:
- Packaging: AppImage + `.deb`; static/fetched build artifacts; CI builds on Ubuntu 24.04 (GitHub Actions).
- Realtime: request realtime priority via rtkit/polkit (fallback: user-configured), xrun counter surfaced in UI, audio-device thread diagnostics.
- Wayland and X11 support (JUCE-backed); no webkit dependency (`JUCE_WEB_BROWSER=0`).
- System audio integration: PipeWire (via JACK API) and JACK, plus ALSA fallback.

Acceptance criteria:
- Install from .deb and from AppImage on a clean Ubuntu 24.04 system; realtime priority granted through rtkit; xrun count visible; runs on both Wayland and X11 sessions.

### Out of scope for v1

- Session/clip-launcher view (see roadmap).
- CLAP plugin hosting and CLAP/LV2 export of built-in plugins (see roadmap).
- Video track, notation, score editing.
- Cloud collaboration, mobile, web versions.
- AI/agent features (see roadmap; deliberately deferred).
- Multi-core distributed rendering, cluster.

---

## 6. Non-Functional Requirements

| ID | Requirement | Target |
|----|-------------|--------|
| NFR-1 | Monitoring round-trip latency | ≤ ~10 ms typical on a stock laptop |
| NFR-2 | Glitch-free operation | xruns ≈ 0 under normal mixing loads at 64-sample buffer |
| NFR-3 | Offline | Full functionality with no network |
| NFR-4 | Distribution | Ubuntu 24.04 + (best-effort) Fedora/Arch; AppImage + deb |
| NFR-5 | Display server | Wayland and X11 |
| NFR-6 | Sample rates | 44.1 / 48 / 96 kHz |
| NFR-7 | Startup & load | App cold start < 5 s; project load < 2 s for typical projects |
| NFR-8 | Render performance | Faster than realtime on stock hardware (see E11) |
| NFR-9 | Disk footprint | AppImage/deb < 200 MB base; content packs separate |
| NFR-10 | Stability | No crash on autosave recovery; error dialogs are actionable |
| NFR-11 | Accessibility (basic) | Keyboard-operable transport and editing; sensible focus/contrast |

---

## 7. Technical Constraints

- **Language / standard:** C++20.
- **UI framework:** JUCE (GPLv3). Pin JUCE to the commit referenced by the Tracktion Engine submodule to guarantee compatibility.
- **Engine:** Tracktion Engine **v3.2.0** (released tag), provided as a JUCE module; requires C++20. Pin the exact tag + its pinned JUCE submodule commit.
- **Plugin hosting (v1):** VST3 via JUCE's native plugin-host support (`JUCE_PLUGINHOST_VST3=1`). External plugins flow through the engine's `PluginManager` → `juce::AudioPluginFormatManager` (public member; custom formats can be injected via `addFormat()` — reserved for future CLAP hosting).
- **Built-in instruments/effects:** implemented as engine-native plugins (`PluginManager::BuiltInType`), so they sit inside the audio graph with zero format overhead.
- **Audio I/O:** JUCE `juce_audio_devices` → PipeWire (via JACK API) / JACK / ALSA.
- **Undo/consistency:** all mutations go through `Edit::getUndoManager()` (`juce::UndoManager`) — UI and any future automation share one undo stack.
- **Session view (future):** engine's `ContainerClip` (block/grid/beat containers) is the substrate for a clip-launcher view.
- **Build system:** CMake ≥ 3.15 + Ninja; submodules or CPM to lock dependency versions.
- **Licensing:** GPLv3 for the app; compatible with JUCE GPL and Tracktion Engine GPL. All third-party components licensed accordingly (see `LICENSE` and third-party notices).
- **Linux build dependencies:** `libasound2-dev`, `libjack-jackd2-dev`, `libcurl4-openssl-dev`, `libfreetype-dev`, `libfontconfig1-dev`, `libx11-dev`, `libxcomposite-dev`, `libxcursor-dev`, `libxext-dev`, `libxinerama-dev`, `libxrandr-dev`, `libxrender-dev`, `libxi-dev`; no webkit (`JUCE_WEB_BROWSER=0`).

---

## 8. Milestones

| # | Milestone | Scope | Definition of Done |
|---|-----------|-------|--------------------|
| **M0** | Skeleton | Repo layout, CMake, pinned Tracktion Engine v3.2.0 + pinned JUCE, Linux deps installed, CI (Ubuntu 24.04), `DemoRunner` builds | App builds and runs a demo that makes sound on a stock Linux box |
| **M1** | Timeline + recording core | E1, E2 (basic), E3, E12; minimal built-in synth + sampler on graph; VST3 scan/load (E6 basic) | Record a take, play it back with a MIDI instrument, undo works |
| **M2** | Composition & editing | E4 (full warm synth + sampler + percussion), E5 (effects suite), E7, E8, E2 (comping/fades complete) | Compose a full 3-minute calm song using only built-ins |
| **M3** | Mixing & export | E9, E10, E11, E13 (realtime tuning) | Mix with sends/automation and render master + stems |
| **M4** | Release | E13 packaging (deb/AppImage), docs, contribution guide, polish, xrun UX | Installable on Ubuntu 24.04 (deb + AppImage), Wayland/X11, public repo with README/PRD/contributing guide |

---

## 9. Future Roadmap (v2+)

- **Session / clip-launcher view** built on the engine's `ContainerClip` — for loop-based and live arrangement.
- **CLAP hosting**: custom `juce::AudioPluginFormat` implementation registered via `PluginManager::pluginFormatManager.addFormat()` — the architectural seam already exists.
- **Export built-in plugins as CLAP/LV2/VST3** via `clap-juce-extensions` (MIT), so Ember's instruments/effects can be used in other hosts.
- **AI/agent integration** (deliberately deferred): an undoable agent command layer over `Edit::getUndoManager()`, an in-process MCP server (JSON-RPC 2.0 over stdio; no official C++ MCP SDK exists, so self-implemented on `juce::JSON`), and optionally on-device audio AI (stem separation, audio→MIDI) via a sidecar process.
- **More instruments/presets**: convolution reverb IR library, more warm synth architectures.

---

## 10. Success Metrics & Open Questions

### Success metrics (v1, qualitative + quantitative)

- A new user can go from first launch to a finished 3-minute song using only built-in content, recording live audio, within one session.
- Zero crashes on a 30-minute continuous session; xruns stay ≈ 0 at 64-sample buffer on a stock laptop.
- At least one third-party VST3 instrument works end-to-end (scan → instantiate → automate → render).
- Project files open and render identically across sessions.

### Open questions (to resolve during M0–M1)

1. **Content licensing — resolved for M2**: ship a compact bundled starter pack; project-authored audio is CC0 and every third-party asset has an explicit manifest entry.
2. **Project file format — resolved for M2**: versioned `*.ember` JSON recursively stores the Tracktion `ValueTree`; binary plugin state is Base64 and legacy Tracktion edit files remain importable.
3. **Convolution reverb — resolved for v1**: ship algorithmic reverb only; convolution remains a future enhancement.
4. **Input device scope**: v1 supports mono/stereo recording only — confirm multi-channel interfaces (e.g. 8-in interface) are out of scope for v1.
5. **Interface language — resolved for v1**: English-only with centralized, localization-ready UI strings.
6. **MIDI controller support — resolved for v1**: basic generic CC learn for automatable parameters; device profiles, banking and soft takeover are deferred.
7. **Undo history depth / memory cap** for very long sessions.

---

*This document is a living draft. Decisions recorded above (name, stack, scope, roadmap) supersede earlier exploratory discussions.*
