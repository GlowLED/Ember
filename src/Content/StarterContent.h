#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

class StarterContent
{
public:
    static juce::File ensureInstalled();
    static juce::Array<juce::File> getFeltKeySamples();
    static juce::Array<juce::File> getPercussionSamples();

private:
    static bool writeFeltKey(const juce::File&, int midiNote, float brightness);
    static bool writePercussion(const juce::File&, int index);
    static bool writeWave(const juce::File&, const juce::AudioBuffer<float>&, double sampleRate);
};
