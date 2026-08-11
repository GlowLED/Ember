#include "TransportBar.h"
#include "EmberLookAndFeel.h"

TransportBar::TransportBar(EditHolder& eh, juce::ApplicationCommandManager& manager)
    : editHolder(eh), commandManager(manager)
{
    playButton.addListener(this);
    stopButton.addListener(this);
    recordButton.addListener(this);
    loopButton.addListener(this);
    undoButton.addListener(this);
    redoButton.addListener(this);
    metronomeButton.addListener(this);
    inspectorButton.addListener(this);
    editorButton.addListener(this);
    browserButton.addListener(this);
    mixerButton.addListener(this);

    playButton.getProperties().set("emberIcon", "play");
    stopButton.getProperties().set("emberIcon", "stop");
    recordButton.getProperties().set("emberIcon", "record");
    loopButton.getProperties().set("emberIcon", "loop");
    undoButton.getProperties().set("emberIcon", "undo");
    redoButton.getProperties().set("emberIcon", "redo");
    inspectorButton.getProperties().set("emberIcon", "left-zone");
    editorButton.getProperties().set("emberIcon", "lower-zone");
    browserButton.getProperties().set("emberIcon", "right-zone");
    mixerButton.getProperties().set("emberIcon", "mixer");

    addAndMakeVisible(playButton);
    addAndMakeVisible(stopButton);
    addAndMakeVisible(recordButton);
    addAndMakeVisible(loopButton);
    addAndMakeVisible(undoButton);
    addAndMakeVisible(redoButton);
    addAndMakeVisible(metronomeButton);
    addAndMakeVisible(inspectorButton);
    addAndMakeVisible(editorButton);
    addAndMakeVisible(browserButton);
    addAndMakeVisible(mixerButton);
    addAndMakeVisible(timeFormat);
    addAndMakeVisible(snapGrid);
    addAndMakeVisible(positionLabel);
    addAndMakeVisible(tempoLabel);
    addAndMakeVisible(tempoSlider);

    editHolder.addListener(this);

    positionLabel.setText("0:00.000", juce::dontSendNotification);
    positionLabel.setJustificationType(juce::Justification::centred);
    positionLabel.setFont(juce::Font(juce::FontOptions(16.0f)));
    positionLabel.setTooltip("Playhead position");

    timeFormat.addItem("Bars + Beats", 1);
    timeFormat.addItem("Minutes + Seconds", 2);
    timeFormat.setSelectedId(1, juce::dontSendNotification);
    timeFormat.setTooltip("Timeline time display format");
    snapGrid.addItem("Snap 1/4", 1);
    snapGrid.addItem("Snap 1/8", 2);
    snapGrid.addItem("Snap 1/16", 3);
    snapGrid.addItem("Snap Off", 4);
    snapGrid.setSelectedId(2, juce::dontSendNotification);
    snapGrid.setTooltip("Timeline and editor snap grid");

    playButton.setTooltip("Play / pause (Space)");
    stopButton.setTooltip("Stop (Num 0)");
    recordButton.setTooltip("Record (Num *)");
    loopButton.setTooltip("Toggle loop playback");
    inspectorButton.setTooltip("Show or hide Inspector");
    editorButton.setTooltip("Open lower Editor (F7)");
    browserButton.setTooltip("Show or hide Browser (F8)");
    mixerButton.setTooltip("Open MixConsole (F9)");

    tempoSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    tempoSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 54, 22);
    tempoSlider.setRange(te::TempoSetting::minBPM, te::TempoSetting::maxBPM, 0.1);
    tempoSlider.setValue(editHolder.getTempo(), juce::dontSendNotification);
    tempoSlider.onValueChange = [this] { editHolder.setTempo(tempoSlider.getValue()); };

    updateButtons();
    updatePosition();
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
    inspectorButton.removeListener(this);
    editorButton.removeListener(this);
    browserButton.removeListener(this);
    mixerButton.removeListener(this);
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
    const bool compact = getWidth() < 1080;
    const bool medium = getWidth() < 1260;
    undoButton.setVisible(!medium);
    redoButton.setVisible(!medium);
    snapGrid.setVisible(!compact);
    timeFormat.setVisible(!compact);
    inspectorButton.setVisible(!compact);
    browserButton.setVisible(!compact);
    auto area = getLocalBounds().reduced(6, 8);
    const auto buttonWidth = 48;
    const auto buttonHeight = 30;
    const auto spacing = 4;

    playButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    stopButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    recordButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    loopButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));

    if (!medium)
    {
        area.removeFromLeft(spacing);
        undoButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
        area.removeFromLeft(spacing);
        redoButton.setBounds(area.removeFromLeft(buttonWidth).removeFromTop(buttonHeight));
    }

    area.removeFromLeft(spacing * 2);
    tempoLabel.setBounds(area.removeFromLeft(36).removeFromTop(buttonHeight));
    tempoSlider.setBounds(area.removeFromLeft(120).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    metronomeButton.setBounds(area.removeFromLeft(58).removeFromTop(buttonHeight));
    if (!compact)
    {
        area.removeFromLeft(spacing);
        snapGrid.setBounds(area.removeFromLeft(92).removeFromTop(buttonHeight));
    }

    auto zones = area.removeFromRight(compact ? 144 : 292);
    if (!compact)
        inspectorButton.setBounds(zones.removeFromLeft(72).reduced(2, 0));
    editorButton.setBounds(zones.removeFromLeft(72).reduced(2, 0));
    if (!compact)
        browserButton.setBounds(zones.removeFromLeft(72).reduced(2, 0));
    mixerButton.setBounds(zones.removeFromLeft(72).reduced(2, 0));
    if (!compact)
        timeFormat.setBounds(area.removeFromRight(116).removeFromTop(buttonHeight));
    positionLabel.setBounds(area.reduced(8, 0));
}

void TransportBar::buttonClicked(juce::Button* button)
{
    if (button == &playButton)
        invoke(EmberCommand::playPause);
    else if (button == &stopButton)
        invoke(EmberCommand::stop);
    else if (button == &recordButton)
        invoke(EmberCommand::record);
    else if (button == &loopButton)
        invoke(EmberCommand::toggleLoop);
    else if (button == &undoButton)
        invoke(EmberCommand::undo);
    else if (button == &redoButton)
        invoke(EmberCommand::redo);
    else if (button == &metronomeButton)
        editHolder.setMetronomeEnabled(metronomeButton.getToggleState());
    else if (button == &inspectorButton)
        invoke(EmberCommand::toggleInspector);
    else if (button == &editorButton)
        invoke(EmberCommand::showEditor);
    else if (button == &browserButton)
        invoke(EmberCommand::showBrowser);
    else if (button == &mixerButton)
        invoke(EmberCommand::showMixer);
}

void TransportBar::invoke(juce::CommandID command)
{
    commandManager.invokeDirectly(command, true);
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
    if (timeFormat.getSelectedId() == 1)
    {
        const auto totalBeats = seconds * editHolder.getTempo() / 60.0;
        const int bar = static_cast<int>(totalBeats / 4.0) + 1;
        const int beat = static_cast<int>(std::fmod(totalBeats, 4.0)) + 1;
        const int ticks = static_cast<int>(std::fmod(totalBeats, 1.0) * 960.0);
        positionLabel.setText(juce::String(bar) + "." + juce::String(beat) + "." + juce::String(ticks).paddedLeft('0', 3),
                              juce::dontSendNotification);
        return;
    }
    auto minutes = static_cast<int>(seconds / 60.0);
    seconds = std::fmod(seconds, 60.0);

    juce::String text;
    text << juce::String(minutes) << ":";
    text << juce::String(seconds, 3).paddedLeft('0', 6);
    positionLabel.setText(text, juce::dontSendNotification);
}
