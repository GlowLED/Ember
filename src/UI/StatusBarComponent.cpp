#include "StatusBarComponent.h"
#include "EmberLookAndFeel.h"

StatusBarComponent::StatusBarComponent(EditHolder& holder)
    : editHolder(holder)
{
    setInterceptsMouseClicks(false, false);
    startTimerHz(4);
    timerCallback();
}

void StatusBarComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::coal);
    g.setColour(EmberColours::border);
    g.drawHorizontalLine(0, 0.0f, static_cast<float>(getWidth()));
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 11.0f, juce::Font::plain)));
    g.setColour(EmberColours::mutedBone);
    auto area = getLocalBounds().reduced(8, 0);
    auto right = area.removeFromRight(juce::jmin(430, area.getWidth() / 2));
    g.drawText(contextMessage, area, juce::Justification::centredLeft, true);
    g.setColour(EmberColours::bone);
    g.drawText(engineMessage, right, juce::Justification::centredRight, true);
}

void StatusBarComponent::setContextMessage(juce::String message)
{
    contextMessage = message.isNotEmpty() ? std::move(message)
                                          : "Space  Play/Pause    F3  Mixer    F8  Browser";
    repaint();
}

void StatusBarComponent::timerCallback()
{
    auto& manager = editHolder.getEngine().getDeviceManager().deviceManager;
    if (auto* device = manager.getCurrentAudioDevice())
    {
        const auto rate = device->getCurrentSampleRate();
        const auto buffer = device->getCurrentBufferSizeSamples();
        const auto latencyMs = rate > 0.0
            ? 1000.0 * (device->getInputLatencyInSamples() + device->getOutputLatencyInSamples()) / rate
            : 0.0;
        engineMessage = juce::String(static_cast<int>(std::round(rate))) + " Hz  |  "
                      + juce::String(buffer) + " smp  |  "
                      + juce::String(latencyMs, 1) + " ms  |  CPU "
                      + juce::String(static_cast<double>(manager.getCpuUsage()) * 100.0, 0) + "%  |  XRUN "
                      + juce::String(manager.getXRunCount());
    }
    else
    {
        engineMessage = "Audio device offline";
    }
    const auto render = editHolder.getRenderProgress();
    if (render.running)
        engineMessage << "  |  RENDER " << juce::String(render.proportion * 100.0f, 0) << "%";
    repaint();
}
