# Ember workspace UX specification

Ember uses the Cubase Pro 15 project-window operating model: Inspector on the left, Project in the centre, Media Browser on the right, and contextual Editor/MixConsole in the lower zone. Cubase terminology and gesture semantics are authoritative; Ember keeps its own artwork, colours and identity.

## Visual system

- Surfaces: soot `#151417`, graphite `#222027`, smoke `#312c36`, coal for recessed controls.
- Accents: ember `#d88a4b`, sage `#7fa79a`, danger/record `#e86f6f`, bone `#e6ded3`.
- Spacing is based on 4 px. Desktop controls have a minimum 28×28 px hit area.
- Atkinson Hyperlegible is bundled for interface text and IBM Plex Mono is bundled for time, values, roles, and status data, keeping metrics consistent across Linux distributions.
- Toolbar symbols are a bundled, consistently stroked Lucide subset. Their text names remain available to accessibility clients and their shortcuts remain visible in tooltips/status help.
- Motion is functional only. Hover and pressed feedback is immediate; dock resizing and audio metering do not animate layout.

## Responsive workspace

- Default zones are 260 px Inspector, 280 px Browser, and 300 px lower zone.
- The Project area keeps at least 480 px. Below 1100 px only one side zone can be open.
- The supported minimum window is 900×600. The transport bar progressively hides low-priority controls at narrow widths while preserving transport, BPM, position, Editor, and Mixer access.
- `workspaceLayoutVersion=2` persists widths, visibility, lower-zone tab, and maximised state. Version 1 Browser/Inspector/detail values are migrated.
- Double-click a splitter to collapse its adjacent zone. The lower zone can be closed or maximised from its header.
- The Project track-header column can be resized from 160 to 320 px by dragging its right edge; its width is persisted with the workspace layout.

## Input model

All menu items, toolbar buttons, and keyboard shortcuts invoke central application commands. Editing operations enter the Edit's shared `UndoManager` through `EditHolder`; UI components never mutate Tracktion track, clip, or plugin state directly.

Default shortcuts:

| Action | Shortcut |
| --- | --- |
| Play/pause | Space |
| Stop | Num 0 |
| Record | Num * |
| Cycle / metronome | Num / / C |
| Undo / redo | Ctrl/Cmd+Z / Shift+Ctrl/Cmd+Z |
| Cut / copy / paste | Ctrl/Cmd+X / C / V |
| Select all clips | Ctrl/Cmd+A |
| Duplicate selection | Ctrl/Cmd+D |
| Split selection at playhead | Ctrl/Cmd+B |
| Delete selection | Delete |
| Object / Range / Split / Glue / Erase | 1 / 2 / 3 / 4 / 5 |
| Zoom / Mute / Draw / Play | 6 / 7 / 8 / 9 |
| Previous / next tool | F9 / F10 |
| Toggle snap | J |
| Horizontal zoom in / out | H / G |
| Project / Editor / Browser / MixConsole | F5 / F7 / F8 / F3 |
| Maximise current zone | Ctrl/Cmd+Space |

The Project toolbar provides Object, Range, Split, Glue, Erase, Zoom, Mute, Draw, Play and Color in the same order as Cubase. The Info Line underneath reports the primary Event/Part or independent Range Selection. Click replaces the object selection, Shift-click adds/removes Events and Parts, Shift-click on track headers extends the ordered track selection, and dragging empty canvas with Object creates a marquee. The most recently interacted item is the primary selection used by Inspector and editors.

Object moves all selected Events/Parts while preserving relative time and track offsets. Alt/Option-drag copies, Alt/Option+Shift creates shared MIDI/Audio Part copies, and Ctrl/Cmd constrains the drag to time or track. Ctrl/Cmd bypasses snap while sizing. Cross-track placement remains all-or-nothing. Object double-clicking empty Audio space creates an Audio Part; double-clicking Instrument/MIDI space creates a MIDI Part. Draw drags a Part of explicit length on those tracks. Group and FX Channel tracks reject Parts.

Dragging the left or right edge of an Event/Part performs non-destructive Normal Sizing. If several items are selected, the same edge delta is applied to all of them while preserving their relative positions and length differences; the primary item supplies the snap target. With snap enabled, the group stops together when any item reaches time zero, the maximum edit end, or one current grid unit, including when the snap type itself targets only Events or Cursor. Ctrl/Cmd bypasses snap and allows sizing down to the one-sample physical minimum. Clips shorter than six screen pixels retain a six-pixel visible and interactive boundary anchored at their real start without changing their stored time range. Escape restores the state from before the sizing gesture. Resize cursors and highlighted edges identify the active handles.

Range is content selection, not the Locator/Cycle range. It stores a time interval and ordered track span and supports range Delete and Duplicate while splitting partially covered Events at the boundaries. Split obeys snap and Alt repeats the interval; Glue joins the next compatible item and Alt includes following items; Erase removes the target and Alt includes following items; Mute supports click and drag-brush; Zoom supports click, Alt-click and drag rectangle; Play auditions from the pointer; Color applies the track color.

`Show Toolbox on Right-Click` follows the Cubase preference. When enabled, plain right-click opens the floating tool set and modified right-click opens the contextual menu; disabling it reverses those gestures. Key Commands are editable and persist in application settings. Ctrl/Cmd+wheel zooms horizontally around the pointer, Ctrl/Cmd+Shift+wheel changes the shared 36–140 px track height, Shift+wheel pans horizontally, and plain wheel scrolls tracks.

These rules follow the Cubase Pro 15 [Project Toolbox](https://www.steinberg.help/r/cubase-pro/15.0/en/cubase_nuendo/topics/project_window/project_window_toolbox_c.html), [Project Toolbar](https://www.steinberg.help/r/cubase-pro/15.0/en/cubase_nuendo/topics/project_window/project_window_toolbar_r.html), and [Tool key commands](https://www.steinberg.help/r/cubase-pro/15.0/en/cubase_nuendo/topics/key_commands/key_commands_tool_category_c.html).

## Semantic state

Tracks persist `emberRole` as `audio`, `instrument`, `midi`, `group`, or `fx`. Legacy `bus` and `return` values load as Group and FX Channel. Audio accepts Wave Audio Events and ContainerClip-backed Audio Parts; Instrument and MIDI accept MIDI Parts; Group and FX Channel accept no Events or Parts. Existing mismatched legacy content remains editable and is never deleted automatically.

Track headers are ID-driven and show a continuous track-colour spine, role, name, M/S/R state, and stereo level. Group and FX Channel omit record-arm. Audio Parts contain absolute-positioned Audio Events and support Events to Part, Dissolve Part, recursive clipboard state and a dedicated lower-zone Audio Part Editor. Double-clicking a MIDI Part opens Key Editor, a Wave Audio Event opens Sample Editor, and an Audio Part opens Audio Part Editor. Shared Part copies carry `emberSharedPart` and propagate MIDI note or contained Audio Event edits to their siblings.

MixConsole mirrors Project selection, supports Shift range selection, channel-setting copy/paste/reset and Ctrl/Cmd-wheel channel-width zoom. Transport keeps left/right Locators separate from Range Selection and exposes Cycle, Punch, Click and the main time display.

Meters read Tracktion `LevelMeterPlugin` clients on the UI timer. Peak, smoothed average, hold, and clip latch state are presentation data and never touch components from the audio thread.

## Export

Export is an asynchronous, cancellable Tracktion render. It supports project/loop/selection ranges; master, selected track, or all-track stems; WAV at 44.1/48/96 kHz; 16/24/32-bit; mono/stereo; dither; tail allowance; and optional master effects. Failed output is removed, cancelled partial output is cleaned up, and completed output can be revealed in the file manager.

## Accessibility and performance

Buttons retain visible text labels or tooltips, keyboard focus, and standard JUCE accessibility handlers. Custom Project, Piano Roll, Audio Editor, lower-zone, and MixConsole canvases expose named group handlers. Record, mute, clip type, and overload states use text/shape as well as colour.

Transport, playhead, meters, and render progress update at no more than 30 Hz. Meter repainting is restricted to meter bounds, the timeline only repaints continuously during playback, and dock sizing does not use animated whole-window redraws.

## Bundled asset licensing

Font and icon license texts ship in `assets/licenses/`. Atkinson Hyperlegible and IBM Plex use the SIL Open Font License 1.1; the Lucide icon subset uses the ISC License.
