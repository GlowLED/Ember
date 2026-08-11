#include "LowerZoneComponent.h"
#include "EmberLookAndFeel.h"

LowerZoneComponent::LowerZoneComponent(EditHolder& holder)
    : editHolder(holder), pianoRoll(holder), audioEditor(holder), audioPartEditor(holder), mixer(holder)
{
    setTitle("Lower Editor and MixConsole zone");
    for (auto* button : { &editorTab, &mixerTab, &maximiseButton, &closeButton })
        addAndMakeVisible(*button);
    addAndMakeVisible(pianoRoll);
    addAndMakeVisible(audioEditor);
    addAndMakeVisible(audioPartEditor);
    addAndMakeVisible(mixer);

    editorTab.setClickingTogglesState(false);
    mixerTab.setClickingTogglesState(false);
    editorTab.onClick = [this] { showTab(Tab::editor); };
    mixerTab.onClick = [this] { showTab(Tab::mixer); };
    maximiseButton.onClick = [this] { setMaximised(!maximised); };
    closeButton.onClick = [this] { if (onClose) onClose(); };
    editHolder.addListener(this);
    showTab(Tab::editor);
}

LowerZoneComponent::~LowerZoneComponent()
{
    editHolder.removeListener(this);
}

void LowerZoneComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::graphite);
    g.setColour(EmberColours::border);
    g.drawRect(getLocalBounds(), 1);
    g.drawHorizontalLine(35, 0.0f, static_cast<float>(getWidth()));
}

void LowerZoneComponent::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(36).reduced(6, 4);
    editorTab.setBounds(header.removeFromLeft(76));
    mixerTab.setBounds(header.removeFromLeft(104));
    closeButton.setBounds(header.removeFromRight(60));
    maximiseButton.setBounds(header.removeFromRight(82));
    pianoRoll.setBounds(area);
    audioEditor.setBounds(area);
    audioPartEditor.setBounds(area);
    mixer.setBounds(area);
}

void LowerZoneComponent::showTab(Tab tab)
{
    activeTab = tab;
    editorTab.setToggleState(tab == Tab::editor, juce::dontSendNotification);
    mixerTab.setToggleState(tab == Tab::mixer, juce::dontSendNotification);
    mixer.setVisible(tab == Tab::mixer);
    updateEditorType();
}

void LowerZoneComponent::setMaximised(bool shouldMaximise)
{
    maximised = shouldMaximise;
    maximiseButton.setButtonText(maximised ? "Restore" : "Maximise");
    if (onMaximiseChanged)
        onMaximiseChanged(maximised);
}

void LowerZoneComponent::updateEditorType()
{
    const bool showEditor = activeTab == Tab::editor;
    const bool isAudioPart = dynamic_cast<te::ContainerClip*>(editHolder.getSelectedClip()) != nullptr;
    const bool isAudio = dynamic_cast<te::WaveAudioClip*>(editHolder.getSelectedClip()) != nullptr;
    const bool isMidi = dynamic_cast<te::MidiClip*>(editHolder.getSelectedClip()) != nullptr;
    pianoRoll.setVisible(showEditor && isMidi);
    audioEditor.setVisible(showEditor && isAudio);
    audioPartEditor.setVisible(showEditor && isAudioPart);
    mixer.setVisible(!showEditor);
}
