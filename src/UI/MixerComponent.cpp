#include "MixerComponent.h"
#include "EmberLookAndFeel.h"
#include <algorithm>

namespace
{
    juce::String roleLabel(TrackRole role)
    {
        switch (role)
        {
            case TrackRole::audio:       return "AUDIO";
            case TrackRole::instrument:  return "INSTRUMENT";
            case TrackRole::midi:        return "MIDI";
            case TrackRole::group:       return "GROUP";
            case TrackRole::fxChannel:   return "FX CHANNEL";
        }
        return "TRACK";
    }

    float meterProportion(float db)
    {
        return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
    }
}

class MixerComponent::ChannelStrip : public juce::Component,
                                     private juce::Timer
{
public:
    ChannelStrip(EditHolder& holder, TrackUiState state_)
        : editHolder(holder), state(std::move(state_))
    {
        nameLabel.setText(state.name, juce::dontSendNotification);
        nameLabel.setJustificationType(juce::Justification::centred);
        nameLabel.setTooltip(state.name);
        role.setText(roleLabel(state.role), juce::dontSendNotification);
        role.setJustificationType(juce::Justification::centred);
        role.setColour(juce::Label::textColourId, EmberColours::mutedBone);

        for (auto* button : { &mute, &solo, &arm })
        {
            button->setClickingTogglesState(false);
            button->setWantsKeyboardFocus(true);
            addAndMakeVisible(*button);
        }
        mute.setTooltip("Mute track");
        solo.setTooltip("Solo track");
        arm.setTooltip("Arm track for recording");
        arm.setVisible(state.role != TrackRole::group && state.role != TrackRole::fxChannel);
        mute.onClick = [this] { select(); editHolder.toggleSelectedTrackMute(); };
        solo.onClick = [this] { select(); editHolder.toggleSelectedTrackSolo(); };
        arm.onClick = [this] { select(); editHolder.toggleSelectedTrackArm(); };

        pan.setSliderStyle(juce::Slider::LinearHorizontal);
        pan.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 58, 18);
        pan.setRange(-1.0, 1.0, 0.01);
        pan.setValue(state.pan, juce::dontSendNotification);
        pan.setDoubleClickReturnValue(true, 0.0);
        pan.setTooltip("Pan");
        pan.onDragStart = [this] { select(); };
        pan.onValueChange = [this]
        {
            if (!refreshing)
                editHolder.setTrackPan(state.id, static_cast<float>(pan.getValue()));
        };

        fader.setSliderStyle(juce::Slider::LinearVertical);
        fader.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 58, 20);
        fader.setRange(-60.0, 12.0, 0.1);
        fader.setTextValueSuffix(" dB");
        fader.setValue(state.volumeDb, juce::dontSendNotification);
        fader.setDoubleClickReturnValue(true, 0.0);
        fader.setTooltip("Channel volume");
        fader.onDragStart = [this] { select(); };
        fader.onValueChange = [this]
        {
            if (!refreshing)
                editHolder.setTrackVolumeDb(state.id, static_cast<float>(fader.getValue()));
        };

        output.setButtonText(state.outputName.isNotEmpty() ? state.outputName : "Master");
        output.setTooltip("Output routing");
        output.onClick = [this] { showRoutingMenu(); };
        inserts.setButtonText("Inserts");
        inserts.setTooltip("Select this track and edit inserts in the Inspector");
        inserts.onClick = [this] { select(); };

        addAndMakeVisible(nameLabel);
        addAndMakeVisible(role);
        addAndMakeVisible(pan);
        addAndMakeVisible(fader);
        addAndMakeVisible(output);
        addAndMakeVisible(inserts);
        refresh();
        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override
    {
        const bool selected = editHolder.isTrackSelected(state.id);
        g.fillAll(selected ? EmberColours::smoke.withMultipliedBrightness(0.92f) : EmberColours::coal);
        g.setColour(state.colour);
        g.fillRect(0, 0, getWidth(), 4);
        g.setColour(selected ? EmberColours::ember : EmberColours::border);
        g.drawRect(getLocalBounds(), selected ? 2 : 1);

        auto meterBounds = getMeterBounds();
        g.setColour(EmberColours::soot);
        g.fillRoundedRectangle(meterBounds.toFloat(), 2.0f);
        auto left = meterBounds.removeFromLeft(meterBounds.getWidth() / 2).reduced(1);
        auto right = meterBounds.reduced(1);
        drawMeter(g, left, meter.leftDb);
        drawMeter(g, right, meter.rightDb);
        if (meter.clipped)
        {
            g.setColour(EmberColours::record);
            g.fillRoundedRectangle(static_cast<float>(getWidth() - 18), 8.0f, 10.0f, 5.0f, 2.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(7, 8);
        area.removeFromTop(2);
        nameLabel.setBounds(area.removeFromTop(22));
        role.setBounds(area.removeFromTop(16));
        output.setBounds(area.removeFromTop(24));
        area.removeFromTop(4);
        inserts.setBounds(area.removeFromTop(24));
        area.removeFromTop(6);
        pan.setBounds(area.removeFromTop(44));
        auto buttons = area.removeFromBottom(28);
        const auto third = buttons.getWidth() / 3;
        mute.setBounds(buttons.removeFromLeft(third).reduced(1));
        solo.setBounds(buttons.removeFromLeft(third).reduced(1));
        arm.setBounds(buttons.reduced(1));
        fader.setBounds(area.removeFromLeft(area.getWidth() - 22));
    }

    void refresh()
    {
        const juce::ScopedValueSetter<bool> setter(refreshing, true);
        const auto states = editHolder.getTrackUiStates();
        const auto found = std::find_if(states.begin(), states.end(), [this](const auto& candidate)
        {
            return candidate.id == state.id;
        });
        if (found == states.end())
            return;
        state = *found;
        nameLabel.setText(state.name, juce::dontSendNotification);
        role.setText(roleLabel(state.role), juce::dontSendNotification);
        output.setButtonText(state.outputName.isNotEmpty() ? state.outputName : "Master");
        mute.setToggleState(state.muted, juce::dontSendNotification);
        solo.setToggleState(state.solo, juce::dontSendNotification);
        arm.setToggleState(state.armed, juce::dontSendNotification);
        fader.setValue(state.volumeDb, juce::dontSendNotification);
        pan.setValue(state.pan, juce::dontSendNotification);
        repaint();
    }

private:
    EditHolder& editHolder;
    TrackUiState state;
    juce::Label nameLabel;
    juce::Label role;
    juce::TextButton mute { "M" }, solo { "S" }, arm { "R" };
    juce::TextButton output, inserts;
    juce::Slider pan, fader;
    MeterSnapshot meter;
    bool refreshing = false;

    void select(SelectionMode mode = SelectionMode::replace) { editHolder.selectTrack(state.id, mode); }

    juce::Rectangle<int> getMeterBounds() const
    {
        return { getWidth() - 25, 152, 14, juce::jmax(20, getHeight() - 196) };
    }

    static void drawMeter(juce::Graphics& g, juce::Rectangle<int> bounds, float db)
    {
        const auto proportion = meterProportion(db);
        auto active = bounds.withTop(bounds.getBottom() - juce::roundToInt(bounds.getHeight() * proportion));
        g.setColour(db > -3.0f ? EmberColours::record : db > -12.0f ? EmberColours::meterHigh
                                                                  : EmberColours::meterLow);
        g.fillRect(active);
    }

    void timerCallback() override
    {
        meter = editHolder.getMeterSnapshot(state.id);
        repaint(getMeterBounds().expanded(4));
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu())
        {
            select();
            static std::optional<TrackUiState> channelSettingsClipboard;
            juce::PopupMenu menu;
            menu.addItem(1, "Copy Channel Settings");
            menu.addItem(2, "Paste Channel Settings", channelSettingsClipboard.has_value());
            menu.addItem(3, "Reset Channel");
            const int result = menu.show();
            if (result == 1)
                channelSettingsClipboard = state;
            else if (result == 2 && channelSettingsClipboard.has_value())
            {
                editHolder.setTrackVolumeDb(state.id, channelSettingsClipboard->volumeDb);
                editHolder.setTrackPan(state.id, channelSettingsClipboard->pan);
            }
            else if (result == 3)
            {
                editHolder.setTrackVolumeDb(state.id, 0.0f);
                editHolder.setTrackPan(state.id, 0.0f);
            }
            return;
        }
        if (getMeterBounds().contains(event.getPosition()) && meter.clipped)
        {
            editHolder.clearMeterClip(state.id);
            return;
        }
        select(event.mods.isShiftDown() ? SelectionMode::extend : SelectionMode::replace);
    }

    void showRoutingMenu()
    {
        select();
        juce::PopupMenu menu;
        menu.addItem(1, "Master / Default output", true, state.outputName.containsIgnoreCase("default"));
        int item = 100;
        std::vector<te::EditItemID> destinations;
        for (const auto& candidate : editHolder.getTrackUiStates())
            if (candidate.id != state.id && (candidate.role == TrackRole::group || candidate.role == TrackRole::fxChannel))
            {
                menu.addItem(item++, candidate.name);
                destinations.push_back(candidate.id);
            }
        menu.showMenuAsync({}, [this, destinations](int result)
        {
            if (result == 1)
                editHolder.routeTrackTo(state.id, {});
            else if (result >= 100 && juce::isPositiveAndBelow(result - 100, static_cast<int>(destinations.size())))
                editHolder.routeTrackTo(state.id, destinations[static_cast<size_t>(result - 100)]);
        });
    }
};

class MixerComponent::MasterStrip : public juce::Component
{
public:
    explicit MasterStrip(EditHolder& holder) : editHolder(holder)
    {
        label.setText("MASTER", juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        fader.setSliderStyle(juce::Slider::LinearVertical);
        fader.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 62, 20);
        fader.setRange(-60.0, 12.0, 0.1);
        fader.setTextValueSuffix(" dB");
        fader.setValue(editHolder.getMasterVolumeDb(), juce::dontSendNotification);
        fader.setDoubleClickReturnValue(true, 0.0);
        fader.onValueChange = [this]
        {
            if (!refreshing)
                editHolder.setMasterVolumeDb(static_cast<float>(fader.getValue()));
        };
        addAndMakeVisible(label);
        addAndMakeVisible(fader);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(EmberColours::graphite);
        g.setColour(EmberColours::ember);
        g.fillRect(0, 0, getWidth(), 4);
        g.setColour(EmberColours::border);
        g.drawRect(getLocalBounds(), 1);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(8, 10);
        label.setBounds(area.removeFromTop(24));
        area.removeFromTop(56);
        fader.setBounds(area);
    }

    void refresh()
    {
        const juce::ScopedValueSetter<bool> setter(refreshing, true);
        fader.setValue(editHolder.getMasterVolumeDb(), juce::dontSendNotification);
    }

private:
    EditHolder& editHolder;
    juce::Label label;
    juce::Slider fader;
    bool refreshing = false;
};

MixerComponent::MixerComponent(EditHolder& holder)
    : editHolder(holder)
{
    setTitle("MixConsole");
    viewport.setViewedComponent(&stripContent, false);
    viewport.setScrollBarsShown(false, true);
    viewport.setScrollBarThickness(10);
    emptyLabel.setText("Add a track to start mixing", juce::dontSendNotification);
    emptyLabel.setJustificationType(juce::Justification::centred);
    emptyLabel.setColour(juce::Label::textColourId, EmberColours::mutedBone);
    masterStrip = std::make_unique<MasterStrip>(editHolder);
    addAndMakeVisible(viewport);
    addAndMakeVisible(emptyLabel);
    addAndMakeVisible(*masterStrip);
    editHolder.addListener(this);
    rebuild();
}

MixerComponent::~MixerComponent()
{
    cancelPendingUpdate();
    editHolder.removeListener(this);
    viewport.setViewedComponent(nullptr, false);
}

void MixerComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::soot);
}

void MixerComponent::resized()
{
    auto area = getLocalBounds();
    auto master = area.removeFromRight(104).reduced(4, 4);
    masterStrip->setBounds(master);
    viewport.setBounds(area);
    emptyLabel.setBounds(area);
    stripContent.setSize(juce::jmax(area.getWidth(), static_cast<int>(strips.size()) * stripWidth),
                         juce::jmax(1, area.getHeight() - viewport.getScrollBarThickness()));
    for (size_t index = 0; index < strips.size(); ++index)
        strips[index]->setBounds(static_cast<int>(index) * stripWidth, 0, stripWidth, stripContent.getHeight());
}

void MixerComponent::mouseWheelMove(const juce::MouseEvent& event,
                                    const juce::MouseWheelDetails& wheel)
{
    if (!(event.mods.isCommandDown() || event.mods.isCtrlDown()))
        return;
    stripWidth = juce::jlimit(72, 156, stripWidth + (wheel.deltaY > 0.0f ? 8 : -8));
    resized();
}

void MixerComponent::rebuild()
{
    strips.clear();
    stripContent.removeAllChildren();
    for (auto state : editHolder.getTrackUiStates())
    {
        auto strip = std::make_unique<ChannelStrip>(editHolder, std::move(state));
        stripContent.addAndMakeVisible(*strip);
        strips.push_back(std::move(strip));
    }
    emptyLabel.setVisible(strips.empty());
    masterStrip->refresh();
    resized();
    repaint();
}

void MixerComponent::selectionChanged()
{
    for (auto& strip : strips)
        strip->refresh();
    repaint();
}
