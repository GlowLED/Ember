#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion::engine;

class SimpleSynth
{
public:
    SimpleSynth() = default;
    ~SimpleSynth() = default;

    static bool addMidiClip(te::AudioTrack& track, te::Edit& edit)
    {
        auto timeRange = tracktion::TimeRange(
            tracktion::TimePosition::fromSeconds(0.0),
            tracktion::TimeDuration::fromSeconds(4.0));

        auto midiClip = track.insertMIDIClip("Test MIDI", timeRange, nullptr);
        if (midiClip != nullptr)
        {
            juce::MidiMessageSequence seq;
            seq.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0.0);
            seq.addEvent(juce::MidiMessage::noteOff(1, 60), 0.5);
            seq.addEvent(juce::MidiMessage::noteOn(1, 64, 0.8f), 0.5);
            seq.addEvent(juce::MidiMessage::noteOff(1, 64), 1.0);
            seq.addEvent(juce::MidiMessage::noteOn(1, 67, 0.8f), 1.0);
            seq.addEvent(juce::MidiMessage::noteOff(1, 67), 1.5);

            midiClip->mergeInMidiSequence(seq, te::MidiList::NoteAutomationType::none);
            return true;
        }
        return false;
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SimpleSynth)
};
