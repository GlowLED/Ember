#include "InspectorComponent.h"
#include "EmberLookAndFeel.h"

InspectorComponent::InspectorComponent(EditHolder& holder)
    : editHolder(holder)
{
    titleLabel.setText("INSPECTOR", juce::dontSendNotification);
    titleLabel.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 12.0f, juce::Font::bold)));
    titleLabel.setColour(juce::Label::textColourId, EmberColours::ember);
    selectionLabel.setColour(juce::Label::textColourId, EmberColours::mutedBone);
    selectionLabel.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::plain)));
    nameLabel.setEditable(true, true, false);
    nameLabel.setTooltip("Double-click to rename the selected track");
    nameLabel.onTextChange = [this]
    {
        if (!refreshing && editHolder.getSelectedTrackID().isValid())
            editHolder.renameTrack(editHolder.getSelectedTrackID(), nameLabel.getText());
    };
    typeLabel.setColour(juce::Label::textColourId, EmberColours::mutedBone);
    pluginsLabel.setText("INSERTS", juce::dontSendNotification);
    pluginsLabel.setColour(juce::Label::textColourId, EmberColours::mutedBone);
    clipLabel.setText("CLIP", juce::dontSendNotification);
    clipLabel.setColour(juce::Label::textColourId, EmberColours::mutedBone);

    auto configureSlider = [this](juce::Slider& slider, double min, double max, double step, const juce::String& suffix)
    {
        slider.setRange(min, max, step);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 20);
        slider.setTextValueSuffix(suffix);
        slider.addListener(this);
    };
    configureSlider(gainSlider, -60.0, 12.0, 0.1, " dB");
    configureSlider(fadeInSlider, 0.0, 10.0, 0.01, " s in");
    configureSlider(fadeOutSlider, 0.0, 10.0, 0.01, " s out");

    pluginBox.onChange = [this] { rebuildParameterControls(); resized(); };
    openPluginButton.onClick = [this]
    {
        const int index = pluginBox.getSelectedItemIndex();
        if (juce::isPositiveAndBelow(index, static_cast<int>(pluginIDs.size())) && editHolder.getEdit() != nullptr)
            if (auto plugin = te::findPluginForID(*editHolder.getEdit(), pluginIDs[static_cast<size_t>(index)]))
                plugin->showWindowExplicitly();
    };
    removePluginButton.onClick = [this]
    {
        const int index = pluginBox.getSelectedItemIndex();
        if (juce::isPositiveAndBelow(index, static_cast<int>(pluginIDs.size())))
            editHolder.removePlugin(pluginIDs[static_cast<size_t>(index)]);
    };
    reverbSendButton.onClick = [this] { editHolder.createReverbSendForSelectedTrack(); };
    midiLearnButton.onClick = [this]
    {
        if (editHolder.isMidiLearning())
            editHolder.cancelMidiLearn();
        else
            editHolder.beginMidiLearn(learnPluginID, learnParameterID);
        midiLearnButton.setButtonText(editHolder.isMidiLearning() ? "Move a MIDI CC..." : "MIDI learn");
    };
    muteButton.onClick = [this] { editHolder.toggleSelectedTrackMute(); };
    soloButton.onClick = [this] { editHolder.toggleSelectedTrackSolo(); };
    armButton.onClick = [this] { editHolder.toggleSelectedTrackArm(); };
    quantiseButton.onClick = [this] { editHolder.quantiseSelectedMidi(0.25, 0.5f, 0.0f); };
    humaniseButton.onClick = [this] { editHolder.humaniseSelectedMidi(0.18f, static_cast<uint32_t>(juce::Time::currentTimeMillis())); };
    nextTakeButton.onClick = [this] { editHolder.cycleSelectedTake(); };
    compButton.onClick = [this] { editHolder.createCompForSelectedClip(); };
    splitCompButton.onClick = [this] { editHolder.splitCompAtPlayhead(); };
    chooseCompTakeButton.onClick = [this] { editHolder.useNextTakeForCompAtPlayhead(); };

    for (auto* child : { static_cast<juce::Component*>(&titleLabel), static_cast<juce::Component*>(&selectionLabel), static_cast<juce::Component*>(&nameLabel),
                         static_cast<juce::Component*>(&typeLabel), static_cast<juce::Component*>(&pluginsLabel),
                         static_cast<juce::Component*>(&pluginBox), static_cast<juce::Component*>(&openPluginButton), static_cast<juce::Component*>(&removePluginButton),
                         static_cast<juce::Component*>(&reverbSendButton), static_cast<juce::Component*>(&midiLearnButton), static_cast<juce::Component*>(&muteButton),
                         static_cast<juce::Component*>(&soloButton), static_cast<juce::Component*>(&armButton), static_cast<juce::Component*>(&clipLabel),
                         static_cast<juce::Component*>(&gainSlider), static_cast<juce::Component*>(&fadeInSlider),
                         static_cast<juce::Component*>(&fadeOutSlider), static_cast<juce::Component*>(&quantiseButton),
                         static_cast<juce::Component*>(&humaniseButton), static_cast<juce::Component*>(&nextTakeButton),
                         static_cast<juce::Component*>(&compButton), static_cast<juce::Component*>(&splitCompButton),
                         static_cast<juce::Component*>(&chooseCompTakeButton) })
        addAndMakeVisible(child);

    editHolder.addListener(this);
    refresh();
}

InspectorComponent::~InspectorComponent()
{
    editHolder.removeListener(this);
    gainSlider.removeListener(this);
    fadeInSlider.removeListener(this);
    fadeOutSlider.removeListener(this);
}

void InspectorComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::graphite);
    g.setColour(EmberColours::smoke.brighter(0.10f));
    g.drawLine(0.0f, 0.0f, 0.0f, static_cast<float>(getHeight()));
    if (contentHeight > getHeight())
    {
        const float visible = static_cast<float>(getHeight()) / static_cast<float>(contentHeight);
        const float thumbHeight = juce::jmax(24.0f, getHeight() * visible);
        const float travel = static_cast<float>(getHeight()) - thumbHeight;
        const float top = travel * static_cast<float>(scrollOffset) / static_cast<float>(contentHeight - getHeight());
        g.setColour(EmberColours::smoke.brighter(0.15f));
        g.fillRoundedRectangle(static_cast<float>(getWidth() - 5), top + 2.0f, 3.0f, thumbHeight - 4.0f, 1.5f);
    }
}

void InspectorComponent::resized()
{
    auto area = getLocalBounds().reduced(12);
    contentHeight = 520 + static_cast<int>(parameterSliders.size()) * 28;
    scrollOffset = juce::jlimit(0, juce::jmax(0, contentHeight - getHeight()), scrollOffset);
    area.translate(0, -scrollOffset);
    titleLabel.setBounds(area.removeFromTop(24));
    selectionLabel.setBounds(area.removeFromTop(18));
    area.removeFromTop(4);
    nameLabel.setBounds(area.removeFromTop(28));
    typeLabel.setBounds(area.removeFromTop(22));
    area.removeFromTop(12);
    pluginsLabel.setBounds(area.removeFromTop(20));
    pluginBox.setBounds(area.removeFromTop(28));
    area.removeFromTop(5);
    auto insertButtons = area.removeFromTop(28);
    const int insertThird = insertButtons.getWidth() / 3;
    openPluginButton.setBounds(insertButtons.removeFromLeft(insertThird).reduced(0, 1));
    insertButtons.removeFromLeft(5);
    removePluginButton.setBounds(insertButtons.removeFromLeft(insertThird).reduced(0, 1));
    insertButtons.removeFromLeft(5);
    reverbSendButton.setBounds(insertButtons.reduced(0, 1));
    area.removeFromTop(5);
    midiLearnButton.setBounds(area.removeFromTop(26));
    area.removeFromTop(5);
    auto trackButtons = area.removeFromTop(28);
    const int third = trackButtons.getWidth() / 3;
    muteButton.setBounds(trackButtons.removeFromLeft(third).reduced(1));
    soloButton.setBounds(trackButtons.removeFromLeft(third).reduced(1));
    armButton.setBounds(trackButtons.reduced(1));

    for (size_t i = 0; i < parameterSliders.size(); ++i)
    {
        auto row = area.removeFromTop(28);
        parameterLabels[i]->setBounds(row.removeFromLeft(92));
        parameterSliders[i]->setBounds(row);
    }
    area.removeFromTop(14);
    clipLabel.setBounds(area.removeFromTop(20));
    gainSlider.setBounds(area.removeFromTop(28));
    fadeInSlider.setBounds(area.removeFromTop(28));
    fadeOutSlider.setBounds(area.removeFromTop(28));
    area.removeFromTop(8);
    quantiseButton.setBounds(area.removeFromTop(28));
    area.removeFromTop(5);
    humaniseButton.setBounds(area.removeFromTop(28));
    area.removeFromTop(5);
    nextTakeButton.setBounds(area.removeFromTop(28));
    area.removeFromTop(5);
    compButton.setBounds(area.removeFromTop(28));
    area.removeFromTop(5);
    auto compEditRow = area.removeFromTop(28);
    splitCompButton.setBounds(compEditRow.removeFromLeft(compEditRow.getWidth() / 2).reduced(1));
    chooseCompTakeButton.setBounds(compEditRow.reduced(1));
}

void InspectorComponent::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    scrollOffset = juce::jlimit(0, juce::jmax(0, contentHeight - getHeight()),
                                scrollOffset - juce::roundToInt(wheel.deltaY * 120.0f));
    resized();
    repaint();
}

void InspectorComponent::refresh()
{
    const juce::ScopedValueSetter<bool> setter(refreshing, true);
    auto* track = editHolder.getSelectedTrack();
    const int selectedCount = !editHolder.getSelectedClipIDs().isEmpty()
        ? editHolder.getSelectedClipIDs().size() : editHolder.getSelectedTrackIDs().size();
    selectionLabel.setText(selectedCount > 1 ? juce::String(selectedCount) + " ITEMS SELECTED"
                                             : juce::String(), juce::dontSendNotification);
    nameLabel.setText(track != nullptr ? track->getName() : "No track selected", juce::dontSendNotification);
    juce::String roleName;
    if (track != nullptr)
    {
        switch (editHolder.getTrackRole(track->itemID))
        {
            case TrackRole::audio: roleName = "AUDIO"; break;
            case TrackRole::instrument: roleName = "INSTRUMENT"; break;
            case TrackRole::midi: roleName = "MIDI"; break;
            case TrackRole::group: roleName = "GROUP"; break;
            case TrackRole::fxChannel: roleName = "FX CHANNEL"; break;
        }
    }
    typeLabel.setText(track != nullptr ? roleName + "  •  Track " + juce::String(editHolder.getAudioTracks().indexOf(track) + 1)
                                       : "Select a track or clip", juce::dontSendNotification);

    pluginIDs.clear();
    pluginBox.clear(juce::dontSendNotification);
    if (track != nullptr)
    {
        int itemID = 1;
        for (auto* plugin : track->pluginList)
        {
            pluginBox.addItem(plugin->getName(), itemID++);
            pluginIDs.push_back(plugin->itemID);
        }
    }
    if (!pluginIDs.empty())
        pluginBox.setSelectedItemIndex(0, juce::dontSendNotification);
    rebuildParameterControls();

    auto* clip = dynamic_cast<te::AudioClipBase*>(editHolder.getSelectedClip());
    const bool hasAudioClip = clip != nullptr;
    gainSlider.setEnabled(hasAudioClip);
    fadeInSlider.setEnabled(hasAudioClip);
    fadeOutSlider.setEnabled(hasAudioClip);
    if (clip != nullptr)
    {
        gainSlider.setValue(clip->getGainDB(), juce::dontSendNotification);
        fadeInSlider.setValue(clip->getFadeIn().inSeconds(), juce::dontSendNotification);
        fadeOutSlider.setValue(clip->getFadeOut().inSeconds(), juce::dontSendNotification);
    }
    const bool isMidi = dynamic_cast<te::MidiClip*>(editHolder.getSelectedClip()) != nullptr;
    quantiseButton.setEnabled(isMidi);
    humaniseButton.setEnabled(isMidi);
    auto* wave = dynamic_cast<te::WaveAudioClip*>(editHolder.getSelectedClip());
    nextTakeButton.setEnabled(wave != nullptr && wave->hasAnyTakes());
    compButton.setEnabled(wave != nullptr && wave->hasAnyTakes());
    splitCompButton.setEnabled(wave != nullptr && wave->hasAnyTakes());
    chooseCompTakeButton.setEnabled(wave != nullptr && wave->hasAnyTakes());
    removePluginButton.setEnabled(!pluginIDs.empty());
    openPluginButton.setEnabled(!pluginIDs.empty());
    reverbSendButton.setEnabled(track != nullptr && track->getName() != "Reverb return");
    midiLearnButton.setEnabled(learnPluginID.isValid() && learnParameterID.isNotEmpty());
    midiLearnButton.setButtonText(editHolder.isMidiLearning() ? "Move a MIDI CC..." : "MIDI learn");
    muteButton.setEnabled(track != nullptr);
    soloButton.setEnabled(track != nullptr);
    armButton.setEnabled(track != nullptr);
    if (track != nullptr)
    {
        muteButton.setToggleState(track->isMuted(false), juce::dontSendNotification);
        soloButton.setToggleState(track->isSolo(false), juce::dontSendNotification);
        auto tracks = editHolder.getAudioTracks();
        armButton.setToggleState(editHolder.isTrackArmed(tracks.indexOf(track)), juce::dontSendNotification);
    }
}

void InspectorComponent::rebuildParameterControls()
{
    parameterSliders.clear();
    parameterLabels.clear();
    learnPluginID = {};
    learnParameterID.clear();
    const int selected = pluginBox.getSelectedItemIndex();
    if (!juce::isPositiveAndBelow(selected, static_cast<int>(pluginIDs.size())) || editHolder.getEdit() == nullptr)
        return;
    auto plugin = te::findPluginForID(*editHolder.getEdit(), pluginIDs[static_cast<size_t>(selected)]);
    if (plugin == nullptr)
        return;

    int count = 0;
    for (auto parameter : plugin->getAutomatableParameters())
    {
        if (count++ >= 6)
            break;
        auto label = std::make_unique<juce::Label>();
        label->setText(parameter->getParameterName(), juce::dontSendNotification);
        label->setColour(juce::Label::textColourId, EmberColours::mutedBone);
        label->setFont(juce::Font(juce::FontOptions("Atkinson Hyperlegible", 11.0f, juce::Font::plain)));
        addAndMakeVisible(*label);

        auto slider = std::make_unique<juce::Slider>();
        slider->setRange(parameter->valueRange.start, parameter->valueRange.end,
                         parameter->valueRange.interval > 0.0f ? parameter->valueRange.interval : 0.0001);
        slider->setValue(parameter->getCurrentValue(), juce::dontSendNotification);
        slider->setSliderStyle(juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 18);
        const auto pluginID = plugin->itemID;
        const auto parameterID = parameter->paramID;
        if (learnParameterID.isEmpty())
        {
            learnPluginID = pluginID;
            learnParameterID = parameterID;
        }
        slider->onDragStart = [this, pluginID, parameterID]
        {
            learnPluginID = pluginID;
            learnParameterID = parameterID;
        };
        slider->onValueChange = [this, pluginID, parameterID, raw = slider.get()]
        {
            if (!refreshing)
                editHolder.setPluginParameter(pluginID, parameterID, static_cast<float>(raw->getValue()));
        };
        addAndMakeVisible(*slider);
        parameterLabels.push_back(std::move(label));
        parameterSliders.push_back(std::move(slider));
    }
}

void InspectorComponent::sliderValueChanged(juce::Slider* slider)
{
    if (refreshing)
        return;
    if (slider == &gainSlider)
        editHolder.setSelectedClipGain(static_cast<float>(gainSlider.getValue()));
    else if (slider == &fadeInSlider || slider == &fadeOutSlider)
        editHolder.setSelectedClipFades(tracktion::TimeDuration::fromSeconds(fadeInSlider.getValue()),
                                        tracktion::TimeDuration::fromSeconds(fadeOutSlider.getValue()));
}
