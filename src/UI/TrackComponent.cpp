#include "TrackComponent.h"
#include "EmberLookAndFeel.h"

TrackComponent::TrackComponent(EditHolder& eh, te::AudioTrack& t, te::Edit& e, int index)
    : editHolder(eh), track(t), edit(e), trackIndex(index)
{
    muteButton.addListener(this);
    soloButton.addListener(this);
    recordButton.addListener(this);
    volumeSlider.addListener(this);

    addAndMakeVisible(muteButton);
    addAndMakeVisible(soloButton);
    addAndMakeVisible(recordButton);
    addAndMakeVisible(volumeSlider);

    volumeSlider.setRange(-60.0, 12.0, 0.1);
    volumeSlider.setValue(track.getVolumePlugin() != nullptr ? track.getVolumePlugin()->getVolumeDb() : 0.0f,
                         juce::dontSendNotification);
    volumeSlider.setTextValueSuffix(" dB");
    volumeSlider.setDoubleClickReturnValue(true, 0.0);
    volumeSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    volumeSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 20);

    auto hash = static_cast<unsigned int>(track.getName().hashCode());
    trackColour = juce::Colour::fromHSL(
        static_cast<float>(hash % 360) / 360.0f,
        0.6f, 0.5f, 1.0f);

    updateTrackState();
}

TrackComponent::~TrackComponent()
{
    muteButton.removeListener(this);
    soloButton.removeListener(this);
    recordButton.removeListener(this);
    volumeSlider.removeListener(this);
}

void TrackComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    g.setColour(EmberColours::graphite);
    g.fillRect(bounds);

    g.setColour(trackColour);
    g.fillRect(bounds.getX(), bounds.getY(), 3, bounds.getHeight());

    g.setColour(EmberColours::bone);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText(track.getName(), bounds.reduced(5, 0).removeFromTop(20), juce::Justification::centredLeft);
}

void TrackComponent::resized()
{
    auto bounds = getLocalBounds().reduced(5);
    bounds.removeFromTop(20);

    auto buttonWidth = 25;
    auto buttonHeight = 20;
    auto spacing = 3;

    muteButton.setBounds(bounds.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    bounds.removeFromLeft(spacing);
    soloButton.setBounds(bounds.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    bounds.removeFromLeft(spacing);
    recordButton.setBounds(bounds.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));

    bounds.removeFromLeft(spacing * 2);
    volumeSlider.setBounds(bounds.removeFromTop(buttonHeight));
}

void TrackComponent::buttonClicked(juce::Button* button)
{
    if (button == &muteButton)
    {
        editHolder.selectTrack(track.itemID);
        editHolder.toggleSelectedTrackMute();
    }
    else if (button == &soloButton)
    {
        editHolder.selectTrack(track.itemID);
        editHolder.toggleSelectedTrackSolo();
    }
    else if (button == &recordButton)
    {
        editHolder.selectTrack(track.itemID);
        editHolder.toggleSelectedTrackArm();
    }

    updateTrackState();
}

void TrackComponent::sliderValueChanged(juce::Slider* slider)
{
    if (slider == &volumeSlider)
    {
        editHolder.setTrackVolumeDb(track.itemID, static_cast<float>(slider->getValue()));
    }
}

void TrackComponent::updateTrackState()
{
    muteButton.setToggleState(track.isMuted(false), juce::dontSendNotification);
    soloButton.setToggleState(track.isSolo(false), juce::dontSendNotification);

    if (track.isMuted(false))
        muteButton.setColour(juce::TextButton::buttonColourId, juce::Colours::grey);
    else
        muteButton.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);

    if (track.isSolo(false))
        soloButton.setColour(juce::TextButton::buttonColourId, juce::Colours::yellow);
    else
        soloButton.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);

    auto armed = editHolder.isTrackArmed(trackIndex);
    recordButton.setToggleState(armed, juce::dontSendNotification);
    recordButton.setColour(juce::TextButton::buttonColourId,
                           armed ? juce::Colours::red : juce::Colours::transparentBlack);
}
