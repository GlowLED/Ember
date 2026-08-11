#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>
#include "../Engine/EditHolder.h"

class TrackComponent : public juce::Component,
                       private juce::Timer
{
public:
    TrackComponent(EditHolder&, tracktion::engine::EditItemID, int trackIndex);
    ~TrackComponent() override;

    void paint(juce::Graphics&) override;
    void setTrackIndex(int index) { trackIndex = index; }
    tracktion::engine::EditItemID getTrackID() const { return trackID; }

    static juce::Rectangle<int> getControlsBounds(juce::Rectangle<int> row);

private:
    EditHolder& editHolder;
    tracktion::engine::EditItemID trackID;
    int trackIndex = 0;
    MeterSnapshot meter;

    void timerCallback() override;
    static juce::String roleLabel(TrackRole);
    static float meterProportion(float db);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TrackComponent)
};
