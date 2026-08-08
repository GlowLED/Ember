#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <tracktion_engine/tracktion_engine.h>
#include "../Engine/EditHolder.h"

namespace te = tracktion::engine;

class TrackComponent : public juce::Component,
                       public juce::Button::Listener,
                       public juce::Slider::Listener
{
public:
    TrackComponent(EditHolder& editHolder, te::AudioTrack& track, te::Edit& edit, int trackIndex);
    ~TrackComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void buttonClicked(juce::Button* button) override;
    void sliderValueChanged(juce::Slider* slider) override;

private:
    EditHolder& editHolder;
    te::AudioTrack& track;
    te::Edit& edit;
    int trackIndex;

    juce::TextButton muteButton { "M" };
    juce::TextButton soloButton { "S" };
    juce::TextButton recordButton { "R" };
    juce::Slider volumeSlider;

    juce::Colour trackColour;

    void updateTrackState();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TrackComponent)
};
