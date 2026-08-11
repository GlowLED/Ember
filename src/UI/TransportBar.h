#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Engine/EditHolder.h"
#include "EmberCommands.h"

class TransportBar : public juce::Component,
                     public juce::Button::Listener,
                     private EditHolder::Listener
{
public:
    TransportBar(EditHolder& editHolder, juce::ApplicationCommandManager&);
    ~TransportBar() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void buttonClicked(juce::Button* button) override;

private:
    EditHolder& editHolder;
    juce::ApplicationCommandManager& commandManager;

    juce::TextButton playButton { "Play" };
    juce::TextButton stopButton { "Stop" };
    juce::TextButton recordButton { "Record" };
    juce::TextButton loopButton { "Loop" };
    juce::TextButton undoButton { "Undo" };
    juce::TextButton redoButton { "Redo" };
    juce::ToggleButton metronomeButton { "Click" };
    juce::ToggleButton punchButton { "Punch" };
    juce::TextButton inspectorButton { "Inspector" };
    juce::TextButton editorButton { "Editor" };
    juce::TextButton browserButton { "Browser" };
    juce::TextButton mixerButton { "Mixer" };
    juce::TextButton snapButton;
    juce::TextButton snapMenuButton { "Grid · Auto" };
    juce::ComboBox timeFormat;

    juce::Label positionLabel;
    juce::Label leftLocatorLabel;
    juce::Label rightLocatorLabel;
    juce::Label tempoLabel { {}, "BPM" };
    juce::Slider tempoSlider;

    void updateButtons();
    void updatePosition();
    void updateTimelineControls();
    void showSnapMenu();
    void transportChanged() override;
    void timelineSettingsChanged() override;
    void invoke(juce::CommandID);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TransportBar)
};
