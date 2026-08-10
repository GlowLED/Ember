#include "TransportBar.h"
#include "EmberLookAndFeel.h"

TransportBar::TransportBar(EditHolder& eh)
    : editHolder(eh)
{
    playButton.addListener(this);
    stopButton.addListener(this);
    recordButton.addListener(this);
    loopButton.addListener(this);
    undoButton.addListener(this);
    redoButton.addListener(this);
    metronomeButton.addListener(this);

    addAndMakeVisible(playButton);
    addAndMakeVisible(stopButton);
    addAndMakeVisible(recordButton);
    addAndMakeVisible(loopButton);
    addAndMakeVisible(undoButton);
    addAndMakeVisible(redoButton);
    addAndMakeVisible(metronomeButton);
    addAndMakeVisible(positionLabel);
    addAndMakeVisible(tempoLabel);
    addAndMakeVisible(tempoSlider);

    editHolder.addListener(this);

    positionLabel.setText("0:00.000", juce::dontSendNotification);
    positionLabel.setJustificationType(juce::Justification::centred);
    positionLabel.setFont(juce::Font(juce::FontOptions(16.0f)));

    tempoSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    tempoSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 54, 22);
    tempoSlider.setRange(te::TempoSetting::minBPM, te::TempoSetting::maxBPM, 0.1);
    tempoSlider.setValue(editHolder.getTempo(), juce::dontSendNotification);
    tempoSlider.onValueChange = [this] { editHolder.setTempo(tempoSlider.getValue()); };

    updateButtons();
}

TransportBar::~TransportBar()
{
    editHolder.removeListener(this);
    playButton.removeListener(this);
    stopButton.removeListener(this);
    recordButton.removeListener(this);
    loopButton.removeListener(this);
    undoButton.removeListener(this);
    redoButton.removeListener(this);
    metronomeButton.removeListener(this);
}

void TransportBar::transportChanged()
{
    updateButtons();
    updatePosition();
}

void TransportBar::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::graphite);
    g.setColour(EmberColours::smoke);
    g.drawRect(getLocalBounds(), 1);
}

void TransportBar::resized()
{
    auto area = getLocalBounds().reduced(5);
    auto buttonWidth = 60;
    auto buttonHeight = 30;
    auto spacing = 5;

    playButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    stopButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    recordButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    loopButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));

    area.removeFromLeft(spacing * 2);

    undoButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    redoButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));

    area.removeFromLeft(spacing * 2);
    tempoLabel.setBounds(area.removeFromLeft(34).removeFromTop(buttonHeight));
    tempoSlider.setBounds(area.removeFromLeft(135).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    metronomeButton.setBounds(area.removeFromLeft(58).removeFromTop(buttonHeight));

    positionLabel.setBounds(area.reduced(10, 0));
}

void TransportBar::buttonClicked(juce::Button* button)
{
    if (button == &playButton)
        editHolder.play();
    else if (button == &stopButton)
        editHolder.stop();
    else if (button == &recordButton)
        editHolder.record();
    else if (button == &loopButton)
        editHolder.toggleLoop();
    else if (button == &undoButton)
        editHolder.undo();
    else if (button == &redoButton)
        editHolder.redo();
    else if (button == &metronomeButton)
        editHolder.setMetronomeEnabled(metronomeButton.getToggleState());
}

void TransportBar::updateButtons()
{
    playButton.setToggleState(editHolder.isPlaying(), juce::dontSendNotification);
    recordButton.setToggleState(editHolder.isRecording(), juce::dontSendNotification);
    loopButton.setToggleState(editHolder.isLooping(), juce::dontSendNotification);
    metronomeButton.setToggleState(editHolder.isMetronomeEnabled(), juce::dontSendNotification);
    tempoSlider.setValue(editHolder.getTempo(), juce::dontSendNotification);

    if (editHolder.isRecording())
        recordButton.setColour(juce::TextButton::buttonColourId, juce::Colours::red);
    else
        recordButton.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
}

void TransportBar::updatePosition()
{
    auto pos = editHolder.getPosition();
    auto seconds = pos.inSeconds();
    auto minutes = static_cast<int>(seconds / 60.0);
    seconds = std::fmod(seconds, 60.0);

    juce::String text;
    text << juce::String(minutes) << ":";
    text << juce::String(seconds, 3).paddedLeft('0', 6);
    positionLabel.setText(text, juce::dontSendNotification);
}
