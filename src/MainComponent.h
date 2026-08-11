#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>
#include "Engine/EmberEngine.h"
#include "Engine/EditHolder.h"
#include "UI/ContentBrowser.h"
#include "UI/EmberCommands.h"
#include "UI/EmberLookAndFeel.h"
#include "UI/ExportDialogComponent.h"
#include "UI/InspectorComponent.h"
#include "UI/LowerZoneComponent.h"
#include "UI/StatusBarComponent.h"
#include "UI/TimelineComponent.h"
#include "UI/TitleBarComponent.h"
#include "UI/TransportBar.h"

namespace te = tracktion::engine;

class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      public juce::ApplicationCommandTarget,
                      private EditHolder::Listener
{
public:
    explicit MainComponent(juce::DocumentWindow* ownerWindow);
    ~MainComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex(int, const juce::String&) override;
    void menuItemSelected(int, int) override;

    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
    void getAllCommands(juce::Array<juce::CommandID>&) override;
    void getCommandInfo(juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform(const InvocationInfo&) override;

private:
    class SplitterBar : public juce::Component
    {
    public:
        enum class Orientation { vertical, horizontal };
        SplitterBar(Orientation, std::function<void(int)>, std::function<void()>);
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseDoubleClick(const juce::MouseEvent&) override;

    private:
        Orientation orientation;
        std::function<void(int)> onResize;
        std::function<void()> onToggle;
        juce::Point<int> lastScreenPosition;
    };

    static constexpr int titleBarHeight = 30;
    static constexpr int transportBarHeight = 48;
    static constexpr int statusBarHeight = 24;
    static constexpr int splitterSize = 6;
    static constexpr int minSideWidth = 180;
    static constexpr int maxSideWidth = 520;
    static constexpr int minLowerHeight = 140;
    static constexpr int maxLowerHeight = 680;
    static constexpr int minProjectWidth = 480;

    EmberLookAndFeel emberLookAndFeel;
    EmberEngine engine;
    EditHolder editHolder;
    juce::ApplicationCommandManager commandManager;

    TitleBarComponent titleBar;
    TransportBar transportBar;
    InspectorComponent inspectorComponent;
    TimelineComponent timelineComponent;
    ContentBrowser contentBrowser;
    LowerZoneComponent lowerZone;
    StatusBarComponent statusBar;
    SplitterBar leftSplitter;
    SplitterBar rightSplitter;
    SplitterBar lowerSplitter;

    int leftWidth = 260;
    int rightWidth = 280;
    int lowerHeight = 300;
    int savedLeftWidth = 260;
    int savedRightWidth = 280;
    int savedLowerHeight = 300;
    bool leftVisible = true;
    bool rightVisible = true;
    bool lowerVisible = true;
    bool lowerMaximised = false;
    bool layoutInitialised = false;

    std::vector<juce::PluginDescription> pluginMenuItems;
    std::unique_ptr<juce::PropertiesFile> settings;
    ToolPreferences toolPreferences;

    void loadWorkspaceLayout();
    void saveWorkspaceLayout();
    void clampWorkspaceLayout();
    void setLeftVisible(bool);
    void setRightVisible(bool);
    void setLowerVisible(bool);
    void setLowerMaximised(bool);
    void showAudioSettings();
    void showPluginManager();
    void showKeyCommands();
    void loadKeyMappings();
    void saveKeyMappings();
    void openProject();
    void importMidi();
    void exportMidi();
    void editChanged() override;
    void selectionChanged() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
