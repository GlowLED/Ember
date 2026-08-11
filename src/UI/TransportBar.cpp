#include "TransportBar.h"
#include "EmberLookAndFeel.h"

namespace
{
juce::String snapTypeName(TimelineSnapType type)
{
    switch (type)
    {
        case TimelineSnapType::grid:             return "Grid";
        case TimelineSnapType::gridRelative:     return "Grid Relative";
        case TimelineSnapType::events:           return "Events";
        case TimelineSnapType::shuffle:          return "Shuffle";
        case TimelineSnapType::cursor:           return "Cursor";
        case TimelineSnapType::gridCursor:       return "Grid + Cursor";
        case TimelineSnapType::eventsCursor:     return "Events + Cursor";
        case TimelineSnapType::eventsGridCursor: return "Events + Grid + Cursor";
    }
    return "Grid";
}

juce::String musicalGridName(MusicalGrid grid)
{
    switch (grid)
    {
        case MusicalGrid::adaptToZoom: return "Auto";
        case MusicalGrid::bar:         return "Bar";
        case MusicalGrid::beat:        return "Beat";
        case MusicalGrid::halfNote:    return "1/2";
        case MusicalGrid::quarterNote: return "1/4";
        case MusicalGrid::eighthNote:  return "1/8";
        case MusicalGrid::sixteenthNote:return "1/16";
    }
    return "Auto";
}

juce::String timeGridName(TimeGrid grid)
{
    switch (grid)
    {
        case TimeGrid::adaptToZoom:       return "Auto";
        case TimeGrid::oneSecond:         return "1 s";
        case TimeGrid::fiveHundredMs:     return "500 ms";
        case TimeGrid::twoHundredFiftyMs: return "250 ms";
        case TimeGrid::oneHundredMs:      return "100 ms";
        case TimeGrid::fiftyMs:           return "50 ms";
        case TimeGrid::tenMs:             return "10 ms";
    }
    return "Auto";
}
}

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
    punchButton.addListener(this);
    inspectorButton.addListener(this);
    editorButton.addListener(this);
    browserButton.addListener(this);
    mixerButton.addListener(this);
    snapButton.addListener(this);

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
    snapButton.getProperties().set("emberIcon", "magnet");
    snapButton.setClickingTogglesState(false);

    addAndMakeVisible(playButton);
    addAndMakeVisible(stopButton);
    addAndMakeVisible(recordButton);
    addAndMakeVisible(loopButton);
    addAndMakeVisible(undoButton);
    addAndMakeVisible(redoButton);
    addAndMakeVisible(metronomeButton);
    addAndMakeVisible(punchButton);
    addAndMakeVisible(inspectorButton);
    addAndMakeVisible(editorButton);
    addAndMakeVisible(browserButton);
    addAndMakeVisible(mixerButton);
    addAndMakeVisible(snapButton);
    addAndMakeVisible(snapMenuButton);
    addAndMakeVisible(timeFormat);
    addAndMakeVisible(positionLabel);
    addAndMakeVisible(leftLocatorLabel);
    addAndMakeVisible(rightLocatorLabel);
    addAndMakeVisible(tempoLabel);
    addAndMakeVisible(tempoSlider);

    editHolder.addListener(this);

    positionLabel.setText("0:00.000", juce::dontSendNotification);
    positionLabel.setJustificationType(juce::Justification::centred);
    positionLabel.setFont(juce::Font(juce::FontOptions(16.0f)));
    positionLabel.setTooltip("Playhead position");
    for (auto* label : { &leftLocatorLabel, &rightLocatorLabel })
    {
        label->setJustificationType(juce::Justification::centred);
        label->setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::plain)));
        label->setColour(juce::Label::textColourId, EmberColours::mutedBone);
    }

    timeFormat.addItem("Bars + Beats", 1);
    timeFormat.addItem("Minutes + Seconds", 2);
    timeFormat.setSelectedId(1, juce::dontSendNotification);
    timeFormat.setTooltip("Timeline time display format");
    timeFormat.onChange = [this]
    {
        auto settings = editHolder.getTimelineSettings();
        settings.timeFormat = timeFormat.getSelectedId() == 2
            ? TimelineTimeFormat::minutesSeconds : TimelineTimeFormat::barsBeats;
        editHolder.setTimelineSettings(settings);
    };

    snapButton.setTooltip("Timeline snap on or off (J)");
    snapButton.setTitle("Timeline snap");
    snapMenuButton.setTooltip("Choose timeline snap type and grid resolution");
    snapMenuButton.setTitle("Snap settings");
    snapMenuButton.onClick = [this] { showSnapMenu(); };

    playButton.setTooltip("Play / pause (Space)");
    stopButton.setTooltip("Stop (Num 0)");
    recordButton.setTooltip("Record (Num *)");
    loopButton.setTooltip("Toggle loop playback");
    punchButton.setTooltip("Punch recording between the left and right locators");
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
    updateTimelineControls();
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
    punchButton.removeListener(this);
    inspectorButton.removeListener(this);
    editorButton.removeListener(this);
    browserButton.removeListener(this);
    mixerButton.removeListener(this);
    snapButton.removeListener(this);
}

void TransportBar::transportChanged()
{
    updateButtons();
    updatePosition();
}

void TransportBar::timelineSettingsChanged()
{
    updateTimelineControls();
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
    timeFormat.setVisible(!compact);
    inspectorButton.setVisible(!compact);
    browserButton.setVisible(!compact);
    leftLocatorLabel.setVisible(!compact);
    rightLocatorLabel.setVisible(!compact);
    punchButton.setVisible(!compact);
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
        punchButton.setBounds(area.removeFromLeft(62).removeFromTop(buttonHeight));
    }
    area.removeFromLeft(spacing);
    snapButton.setBounds(area.removeFromLeft(32).removeFromTop(buttonHeight));
    area.removeFromLeft(spacing);
    snapMenuButton.setButtonText(compact ? "Snap" : snapMenuButton.getProperties()["fullText"].toString());
    snapMenuButton.setBounds(area.removeFromLeft(compact ? 54 : 118).removeFromTop(buttonHeight));

    auto zones = area.removeFromRight(compact ? 144 : 292);
    if (!compact)
        inspectorButton.setBounds(zones.removeFromLeft(72).reduced(2, 0));
    editorButton.setBounds(zones.removeFromLeft(72).reduced(2, 0));
    if (!compact)
        browserButton.setBounds(zones.removeFromLeft(72).reduced(2, 0));
    mixerButton.setBounds(zones.removeFromLeft(72).reduced(2, 0));
    if (!compact)
        timeFormat.setBounds(area.removeFromRight(116).removeFromTop(buttonHeight));
    if (!compact)
    {
        auto locators = area.removeFromLeft(132);
        leftLocatorLabel.setBounds(locators.removeFromTop(15));
        rightLocatorLabel.setBounds(locators);
    }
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
    else if (button == &punchButton)
        editHolder.setPunchEnabled(punchButton.getToggleState());
    else if (button == &inspectorButton)
        invoke(EmberCommand::toggleInspector);
    else if (button == &editorButton)
        invoke(EmberCommand::showEditor);
    else if (button == &browserButton)
        invoke(EmberCommand::showBrowser);
    else if (button == &mixerButton)
        invoke(EmberCommand::showMixer);
    else if (button == &snapButton)
        editHolder.toggleTimelineSnap();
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
    punchButton.setToggleState(editHolder.isPunchEnabled(), juce::dontSendNotification);
    const auto locators = editHolder.getLoopRange();
    leftLocatorLabel.setText("L  " + juce::String(locators.getStart().inSeconds(), 2), juce::dontSendNotification);
    rightLocatorLabel.setText("R  " + juce::String(locators.getEnd().inSeconds(), 2), juce::dontSendNotification);
    tempoSlider.setValue(editHolder.getTempo(), juce::dontSendNotification);

    if (editHolder.isRecording())
        recordButton.setColour(juce::TextButton::buttonColourId, juce::Colours::red);
    else
        recordButton.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
}

void TransportBar::updateTimelineControls()
{
    const auto& settings = editHolder.getTimelineSettings();
    snapButton.setToggleState(settings.snapEnabled, juce::dontSendNotification);
    timeFormat.setSelectedId(settings.timeFormat == TimelineTimeFormat::barsBeats ? 1 : 2,
                             juce::dontSendNotification);
    const auto grid = settings.timeFormat == TimelineTimeFormat::barsBeats
        ? musicalGridName(settings.musicalGrid) : timeGridName(settings.timeGrid);
    const auto summary = snapTypeName(settings.snapType) + " · " + grid;
    snapMenuButton.getProperties().set("fullText", summary);
    snapMenuButton.setButtonText(getWidth() < 1080 ? "Snap" : summary);
    repaint();
}

void TransportBar::showSnapMenu()
{
    const auto settings = editHolder.getTimelineSettings();
    juce::PopupMenu menu;
    menu.addSectionHeader("Snap type");
    for (int index = 0; index < 8; ++index)
    {
        const auto type = static_cast<TimelineSnapType>(index);
        menu.addItem(100 + index, snapTypeName(type), true, settings.snapType == type);
    }
    menu.addSeparator();
    menu.addSectionHeader(settings.timeFormat == TimelineTimeFormat::barsBeats
                              ? "Musical grid" : "Time grid");
    for (int index = 0; index < 7; ++index)
    {
        const auto selected = settings.timeFormat == TimelineTimeFormat::barsBeats
            ? static_cast<int>(settings.musicalGrid) == index
            : static_cast<int>(settings.timeGrid) == index;
        const auto label = settings.timeFormat == TimelineTimeFormat::barsBeats
            ? musicalGridName(static_cast<MusicalGrid>(index))
            : timeGridName(static_cast<TimeGrid>(index));
        menu.addItem(200 + index, label, true, selected);
    }

    juce::Component::SafePointer<TransportBar> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&snapMenuButton),
        [safeThis](int result)
        {
            if (safeThis == nullptr || result == 0)
                return;
            auto next = safeThis->editHolder.getTimelineSettings();
            if (result >= 100 && result < 108)
                next.snapType = static_cast<TimelineSnapType>(result - 100);
            else if (result >= 200 && result < 207)
            {
                if (next.timeFormat == TimelineTimeFormat::barsBeats)
                    next.musicalGrid = static_cast<MusicalGrid>(result - 200);
                else
                    next.timeGrid = static_cast<TimeGrid>(result - 200);
            }
            safeThis->editHolder.setTimelineSettings(next);
        });
}

void TransportBar::updatePosition()
{
    auto pos = editHolder.getPosition();
    auto seconds = pos.inSeconds();
    if (timeFormat.getSelectedId() == 1)
    {
        auto* edit = editHolder.getEdit();
        if (edit == nullptr)
            return;
        const auto barsBeats = edit->tempoSequence.toBarsAndBeats(pos);
        const int bar = barsBeats.bars + 1;
        const int beat = barsBeats.getWholeBeats() + 1;
        const int ticks = juce::jlimit(0, te::Edit::ticksPerQuarterNote - 1,
            juce::roundToInt(barsBeats.getFractionalBeats().inBeats() * te::Edit::ticksPerQuarterNote));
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
