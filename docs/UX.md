# Ember workspace UX specification

Ember uses one docked production window with an Inspector on the left, Project timeline in the centre, Browser on the right, and a contextual Editor/MixConsole lower zone. The arrangement borrows the predictable zoning of traditional linear DAWs and the immediacy of tool-first pattern DAWs without copying their artwork, proprietary assets, or window behaviour.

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
| Undo / redo | Ctrl/Cmd+Z / Shift+Ctrl/Cmd+Z |
| Duplicate clip | Ctrl/Cmd+D |
| Split at playhead | Ctrl/Cmd+B |
| Project / Editor / Browser / MixConsole | F5 / F7 / F8 / F9 or F3 |
| Maximise current zone | Ctrl/Cmd+Space |

The Project timeline provides Select, Range, Draw, Split, and Mute tools. The track-header divider owns a dedicated 6 px hit area: left-drag resizes the header, while clicking or dragging the ruler to its right positions the playhead. The gesture is fixed by its mouse-down location and does not switch if the pointer crosses the divider. Ctrl/Cmd+wheel zooms around the pointer; Alt+wheel changes track height; Shift+wheel pans horizontally; plain wheel scrolls tracks. Audio clip edges trim, Alt-dragged edges adjust fades, and the overview indicates the visible time window.

## Semantic state

Tracks persist an optional `emberRole` (`audio`, `instrument`, `bus`, `return`) and an `emberColour`. Older projects infer roles from instruments, MIDI content, and Aux Return plugins until next save. Role, name, colour, selection, order, mute/solo/arm state, routing, and mixer state are shared by the timeline, Inspector, and MixConsole.

Meters read Tracktion `LevelMeterPlugin` clients on the UI timer. Peak, smoothed average, hold, and clip latch state are presentation data and never touch components from the audio thread.

## Export

Export is an asynchronous, cancellable Tracktion render. It supports project/loop/selection ranges; master, selected track, or all-track stems; WAV at 44.1/48/96 kHz; 16/24/32-bit; mono/stereo; dither; tail allowance; and optional master effects. Failed output is removed, cancelled partial output is cleaned up, and completed output can be revealed in the file manager.

## Accessibility and performance

Buttons retain visible text labels or tooltips, keyboard focus, and standard JUCE accessibility handlers. Custom Project, Piano Roll, Audio Editor, lower-zone, and MixConsole canvases expose named group handlers. Record, mute, clip type, and overload states use text/shape as well as colour.

Transport, playhead, meters, and render progress update at no more than 30 Hz. Meter repainting is restricted to meter bounds, the timeline only repaints continuously during playback, and dock sizing does not use animated whole-window redraws.

## Bundled asset licensing

Font and icon license texts ship in `assets/licenses/`. Atkinson Hyperlegible and IBM Plex use the SIL Open Font License 1.1; the Lucide icon subset uses the ISC License.
