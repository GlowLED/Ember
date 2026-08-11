#include "TrackComponent.h"
#include "EmberLookAndFeel.h"
#include <array>

TrackComponent::TrackComponent(EditHolder& holder, te::EditItemID id, int index)
    : editHolder(holder), trackID(id), trackIndex(index)
{
    setInterceptsMouseClicks(false, false);
    setWantsKeyboardFocus(false);
    setTitle("Track header");
    startTimerHz(30);
}

TrackComponent::~TrackComponent()
{
    stopTimer();
}

juce::String TrackComponent::roleLabel(TrackRole role)
{
    switch (role)
    {
        case TrackRole::audio:       return "AUDIO";
        case TrackRole::instrument:  return "INSTR";
        case TrackRole::midi:        return "MIDI";
        case TrackRole::group:       return "GROUP";
        case TrackRole::fxChannel:   return "FX";
    }
    return "TRACK";
}

float TrackComponent::meterProportion(float db)
{
    return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

juce::Rectangle<int> TrackComponent::getControlsBounds(juce::Rectangle<int> row)
{
    return row.removeFromBottom(27).removeFromRight(104);
}

void TrackComponent::paint(juce::Graphics& g)
{
    auto* edit = editHolder.getEdit();
    auto* track = edit != nullptr
        ? dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID)) : nullptr;
    if (track == nullptr)
        return;

    const auto row = getLocalBounds();
    const bool selected = editHolder.isTrackSelected(trackID);
    const bool muted = track->isMuted(false);
    const bool solo = track->isSolo(false);
    const bool armed = editHolder.isTrackArmed(trackIndex);
    const auto role = editHolder.getTrackRole(trackID);
    const auto colour = editHolder.getTrackColour(trackID);

    g.setColour(selected ? EmberColours::smoke.brighter(0.09f) : EmberColours::smoke);
    g.fillRect(row);
    if (muted)
    {
        g.setColour(EmberColours::soot.withAlpha(0.42f));
        g.fillRect(row);
    }
    g.setColour(selected ? EmberColours::ember : EmberColours::border.withAlpha(0.72f));
    g.drawRect(row, selected ? 2 : 1);

    // Ember's signature track spine continues visually into the clip top rail.
    g.setColour(colour);
    g.fillRect(0, 0, 5, getHeight());

    auto content = row.reduced(10, 4);
    auto meterBounds = content.removeFromRight(12).reduced(1, 3);
    g.setColour(EmberColours::soot);
    g.fillRoundedRectangle(meterBounds.toFloat(), 2.0f);
    const std::array<float, 2> channelLevels { meter.leftDb, meter.rightDb };
    for (int channel = 0; channel < 2; ++channel)
    {
        auto channelBounds = meterBounds.withWidth(4).translated(channel * 6, 0);
        auto active = channelBounds.withTop(channelBounds.getBottom()
            - juce::roundToInt(static_cast<float>(channelBounds.getHeight())
                               * meterProportion(channelLevels[static_cast<size_t>(channel)])));
        g.setColour(meter.clipped ? EmberColours::record
                                  : channelLevels[static_cast<size_t>(channel)] > -12.0f
                                      ? EmberColours::meterHigh : EmberColours::meterLow);
        g.fillRoundedRectangle(active.toFloat(), 1.5f);
    }

    auto top = content.removeFromTop(22);
    auto badge = top.removeFromRight(getWidth() >= 220 ? 58 : 46).reduced(2, 3);
    g.setColour(colour.withAlpha(0.18f));
    g.fillRoundedRectangle(badge.toFloat(), 2.0f);
    g.setColour(colour.brighter(0.25f));
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", getWidth() >= 220 ? 8.5f : 7.5f,
                                           juce::Font::bold)));
    g.drawText(roleLabel(role), badge, juce::Justification::centred);
    g.setColour(muted ? EmberColours::mutedBone : EmberColours::bone);
    g.setFont(juce::Font(juce::FontOptions("Atkinson Hyperlegible", 12.0f, juce::Font::bold)));
    g.drawFittedText(track->getName(), top.reduced(2, 0), juce::Justification::centredLeft, 1);

    if (getHeight() >= 48)
    {
        auto controls = getControlsBounds(row).translated(-14, 0);
        const std::array<juce::String, 3> labels { "M", "S", "R" };
        const std::array<bool, 3> states { muted, solo, armed };
        for (int index = 0; index < 3; ++index)
        {
            if (index == 2 && (role == TrackRole::group || role == TrackRole::fxChannel))
                break;
            auto button = controls.removeFromLeft(28).reduced(2);
            const auto activeColour = index == 2 ? EmberColours::record : EmberColours::ember;
            g.setColour(states[static_cast<size_t>(index)] ? activeColour : EmberColours::coal);
            g.fillRoundedRectangle(button.toFloat(), 2.0f);
            g.setColour(states[static_cast<size_t>(index)] ? EmberColours::soot : EmberColours::bone);
            g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::bold)));
            g.drawText(labels[static_cast<size_t>(index)], button, juce::Justification::centred);
        }
    }
}

void TrackComponent::timerCallback()
{
    if (!isShowing())
        return;
    meter = editHolder.getMeterSnapshot(trackID);
    repaint(getLocalBounds().removeFromRight(22));
}
