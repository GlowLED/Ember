#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Engine/EditHolder.h"

class InspectorComponent : public juce::Component,
                           private EditHolder::Listener,
                           private juce::Slider::Listener
{
public:
    explicit InspectorComponent(EditHolder&);
    ~InspectorComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    EditHolder& editHolder;
    juce::Label titleLabel;
    juce::Label selectionLabel;
    juce::Label nameLabel;
    juce::Label typeLabel;
    juce::Label pluginsLabel;
    juce::ComboBox pluginBox;
    juce::TextButton openPluginButton { "Open" };
    juce::TextButton removePluginButton { "Remove" };
    juce::TextButton reverbSendButton { "+ Reverb send" };
    juce::TextButton midiLearnButton { "MIDI learn" };
    juce::TextButton muteButton { "Mute" };
    juce::TextButton soloButton { "Solo" };
    juce::TextButton armButton { "Arm" };
    juce::Label clipLabel;
    juce::Slider gainSlider;
    juce::Slider fadeInSlider;
    juce::Slider fadeOutSlider;
    juce::TextButton quantiseButton { "Quantise 50%" };
    juce::TextButton humaniseButton { "Humanise" };
    juce::TextButton nextTakeButton { "Next take" };
    juce::TextButton compButton { "New comp" };
    juce::TextButton splitCompButton { "Split comp here" };
    juce::TextButton chooseCompTakeButton { "Use next take" };
    std::vector<te::EditItemID> pluginIDs;
    std::vector<std::unique_ptr<juce::Label>> parameterLabels;
    std::vector<std::unique_ptr<juce::Slider>> parameterSliders;
    te::EditItemID learnPluginID;
    juce::String learnParameterID;
    bool refreshing = false;
    int scrollOffset = 0;
    int contentHeight = 680;

    void refresh();
    void rebuildParameterControls();
    void editChanged() override { refresh(); }
    void selectionChanged() override { refresh(); }
    void sliderValueChanged(juce::Slider*) override;
};
