#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Engine/EditHolder.h"

class TransportBar : public juce::Component,
                     public juce::Button::Listener,
                     private EditHolder::Listener
{
public:
    TransportBar(EditHolder& editHolder);
    ~TransportBar() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void buttonClicked(juce::Button* button) override;

private:
    EditHolder& editHolder;

    juce::TextButton playButton { "Play" };
    juce::TextButton stopButton { "Stop" };
    juce::TextButton recordButton { "Record" };
    juce::TextButton loopButton { "Loop" };
    juce::TextButton undoButton { "Undo" };
    juce::TextButton redoButton { "Redo" };
    juce::ToggleButton metronomeButton { "Click" };

    juce::Label positionLabel;
    juce::Label tempoLabel { {}, "BPM" };
    juce::Slider tempoSlider;

    void updateButtons();
    void updatePosition();
    void transportChanged() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TransportBar)
};
