#include "MainComponent.h"

MainComponent::MainComponent()
{
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.sampleRate = 44100.0;
    setup.bufferSize = 512;
    setup.outputChannels = 2;

    auto error = audioDeviceManager.initialise(0, 2, nullptr, true, "", &setup);
    if (error.isNotEmpty())
        DBG("Audio device error: " + error);

    audioDeviceManager.addAudioCallback(this);

    setSize(600, 400);
}

MainComponent::~MainComponent()
{
    audioDeviceManager.removeAudioCallback(this);
    audioDeviceManager.closeAudioDevice();
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff1a1a2e));
    g.setColour(juce::Colour(0xffe0e0e0));
    g.setFont(juce::Font(juce::FontOptions(24.0f)));
    g.drawText("Ember DAW - M0 Skeleton", getLocalBounds(), juce::Justification::centred, true);
    g.setFont(juce::Font(juce::FontOptions(14.0f)));
    g.drawText("Audio output active - 440Hz sine wave", getLocalBounds().reduced(0, 60), juce::Justification::centred, true);
}

void MainComponent::resized()
{
}

void MainComponent::audioDeviceIOCallbackWithContext(const float* const* /*inputChannelData*/,
                                                    int /*numInputChannels*/,
                                                    float* const* outputChannelData,
                                                    int numOutputChannels,
                                                    int numSamples,
                                                    const juce::AudioIODeviceCallbackContext& /*context*/)
{
    for (int sample = 0; sample < numSamples; ++sample)
    {
        float value = static_cast<float>(std::sin(phase));
        for (int channel = 0; channel < numOutputChannels; ++channel)
            outputChannelData[channel][sample] = value * 0.3f;

        phase += phaseIncrement;
        if (phase >= 2.0 * juce::MathConstants<double>::pi)
            phase -= 2.0 * juce::MathConstants<double>::pi;
    }
}

void MainComponent::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    currentSampleRate = device->getCurrentSampleRate();
    currentBufferSize = device->getCurrentBufferSizeSamples();
    phaseIncrement = 2.0 * juce::MathConstants<double>::pi * 440.0 / currentSampleRate;
}

void MainComponent::audioDeviceStopped()
{
}
