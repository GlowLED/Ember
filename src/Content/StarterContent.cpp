#include "StarterContent.h"

namespace
{
    constexpr double sampleRate = 44100.0;

    juce::File contentDirectory()
    {
        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("Ember").getChildFile("Content").getChildFile("Starter");
    }
}

juce::File StarterContent::ensureInstalled()
{
    auto directory = contentDirectory();
    directory.createDirectory();
    const int notes[] { 36, 48, 60, 72, 84 };
    for (int index = 0; index < 5; ++index)
    {
        auto file = directory.getChildFile("felt_" + juce::String(notes[index]) + ".wav");
        if (!file.existsAsFile())
            writeFeltKey(file, notes[index], 0.42f + 0.08f * static_cast<float>(index));
    }
    for (int index = 0; index < 12; ++index)
    {
        auto file = directory.getChildFile("soft_percussion_" + juce::String(index + 1).paddedLeft('0', 2) + ".wav");
        if (!file.existsAsFile())
            writePercussion(file, index);
    }
    return directory;
}

juce::Array<juce::File> StarterContent::getFeltKeySamples()
{
    auto directory = ensureInstalled();
    juce::Array<juce::File> result;
    for (int note : { 36, 48, 60, 72, 84 })
        result.add(directory.getChildFile("felt_" + juce::String(note) + ".wav"));
    return result;
}

juce::Array<juce::File> StarterContent::getPercussionSamples()
{
    auto directory = ensureInstalled();
    juce::Array<juce::File> result;
    for (int index = 0; index < 12; ++index)
        result.add(directory.getChildFile("soft_percussion_" + juce::String(index + 1).paddedLeft('0', 2) + ".wav"));
    return result;
}

bool StarterContent::writeFeltKey(const juce::File& file, int midiNote, float brightness)
{
    constexpr double duration = 3.0;
    const int samples = static_cast<int>(duration * sampleRate);
    juce::AudioBuffer<float> buffer(1, samples);
    const double fundamental = juce::MidiMessage::getMidiNoteInHertz(midiNote);
    const double partials[] { 1.0, 2.005, 3.98, 5.96, 8.02 };
    const float levels[] { 1.0f, 0.34f, 0.17f, 0.09f, 0.045f };
    for (int sample = 0; sample < samples; ++sample)
    {
        const double time = sample / sampleRate;
        const double felt = std::exp(-time * 34.0) * std::sin(juce::MathConstants<double>::twoPi * fundamental * 0.5 * time);
        double value = felt * 0.12;
        for (int partial = 0; partial < 5; ++partial)
        {
            const double decay = std::exp(-time * (1.25 + partial * (1.35 - brightness)));
            value += std::sin(juce::MathConstants<double>::twoPi * fundamental * partials[partial] * time) * levels[partial] * decay;
        }
        const double attack = juce::jmin(1.0, time / 0.006);
        buffer.setSample(0, sample, static_cast<float>(std::tanh(value * 0.58) * attack * 0.72));
    }
    return writeWave(file, buffer, sampleRate);
}

bool StarterContent::writePercussion(const juce::File& file, int index)
{
    const double duration = 0.35 + 0.08 * static_cast<double>(index % 5);
    const int samples = static_cast<int>(duration * sampleRate);
    juce::AudioBuffer<float> buffer(1, samples);
    juce::Random random(0x454d4200 + index);
    const double base = 75.0 + index * 31.0;
    float filteredNoise = 0.0f;
    for (int sample = 0; sample < samples; ++sample)
    {
        const double time = sample / sampleRate;
        const float noise = random.nextFloat() * 2.0f - 1.0f;
        filteredNoise += (0.08f + 0.025f * static_cast<float>(index % 4)) * (noise - filteredNoise);
        const double body = std::sin(juce::MathConstants<double>::twoPi * base * time * (1.0 + 0.7 * std::exp(-time * 18.0)));
        const double envelope = std::exp(-time * (5.5 + 1.1 * static_cast<double>(index % 6)));
        const double shaker = index % 3 == 0 ? filteredNoise * 0.9 : filteredNoise * 0.24;
        buffer.setSample(0, sample, static_cast<float>(std::tanh((body * 0.72 + shaker) * envelope) * 0.75));
    }
    return writeWave(file, buffer, sampleRate);
}

bool StarterContent::writeWave(const juce::File& file, const juce::AudioBuffer<float>& buffer, double rate)
{
    auto stream = file.createOutputStream();
    if (stream == nullptr)
        return false;
    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.release(), rate,
        static_cast<unsigned int>(buffer.getNumChannels()), 16, {}, 0));
    return writer != nullptr && writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples());
}
