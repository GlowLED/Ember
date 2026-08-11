#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "AudioEditorComponent.h"
#include "AudioPartEditorComponent.h"
#include "MixerComponent.h"
#include "PianoRollComponent.h"

class LowerZoneComponent : public juce::Component,
                           private EditHolder::Listener
{
public:
    enum class Tab { editor, mixer };

    explicit LowerZoneComponent(EditHolder&);
    ~LowerZoneComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void showTab(Tab);
    Tab getActiveTab() const { return activeTab; }
    void setMaximised(bool);
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    { return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group); }
    bool isMaximised() const { return maximised; }

    std::function<void(bool)> onMaximiseChanged;
    std::function<void()> onClose;

private:
    EditHolder& editHolder;
    PianoRollComponent pianoRoll;
    AudioEditorComponent audioEditor;
    AudioPartEditorComponent audioPartEditor;
    MixerComponent mixer;
    juce::TextButton editorTab { "Editor" };
    juce::TextButton mixerTab { "MixConsole" };
    juce::TextButton maximiseButton { "Maximise" };
    juce::TextButton closeButton { "Close" };
    Tab activeTab = Tab::editor;
    bool maximised = false;

    void updateEditorType();
    void selectionChanged() override { updateEditorType(); }
    void editChanged() override { updateEditorType(); }
};
