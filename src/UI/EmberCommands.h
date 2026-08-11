#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace EmberCommand
{
    enum ID : juce::CommandID
    {
        newProject = 0x454d4200,
        openProject,
        saveProject,
        saveProjectAs,
        undo,
        redo,
        playPause,
        stop,
        record,
        toggleLoop,
        toggleMetronome,
        cutSelection,
        copySelection,
        pasteSelection,
        selectAll,
        deleteSelection,
        splitClip,
        duplicateClip,
        toolObject,
        toolRange,
        toolSplit,
        toolGlue,
        toolErase,
        toolZoom,
        toolMute,
        toolDraw,
        toolPlay,
        toolColour,
        previousTool,
        nextTool,
        zoomIn,
        zoomOut,
        showProject,
        showEditor,
        showBrowser,
        showMixer,
        toggleInspector,
        toggleLowerZone,
        maximiseFocusedZone,
        exportAudio,
        audioSettings,
        pluginManager,
        toggleSnap
    };
}
