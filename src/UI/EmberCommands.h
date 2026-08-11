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
        deleteSelection,
        splitClip,
        duplicateClip,
        toolSelect,
        toolRange,
        toolDraw,
        toolSplit,
        toolMute,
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
