#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>
#include "Engine/EmberEngine.h"
#include "Engine/EditHolder.h"
#include "UI/TitleBarComponent.h"
#include "UI/TransportBar.h"
#include "UI/TimelineComponent.h"
#include "UI/TrackComponent.h"
#include "UI/EmberLookAndFeel.h"
#include "UI/ContentBrowser.h"
#include "UI/InspectorComponent.h"
#include "UI/PianoRollComponent.h"

namespace te = tracktion::engine;

class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      private EditHolder::Listener
{
public:
    explicit MainComponent(juce::DocumentWindow* ownerWindow);
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex(int topLevelMenuIndex, const juce::String& menuName) override;
    void menuItemSelected(int menuItemID, int topLevelMenuIndex) override;

private:
    EmberLookAndFeel emberLookAndFeel;
    EmberEngine engine;
    EditHolder editHolder;

    TitleBarComponent titleBar;
    TransportBar transportBar;
    ContentBrowser contentBrowser;
    TimelineComponent timelineComponent;
    InspectorComponent inspectorComponent;
    PianoRollComponent pianoRollComponent;
    std::vector<juce::PluginDescription> pluginMenuItems;
    std::unique_ptr<juce::PropertiesFile> pluginSettings;

    void editChanged() override { repaint(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
