#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "../Engine/EditHolder.h"

class AudioEditorComponent : public juce::Component,
                             private EditHolder::Listener,
                             private juce::ChangeListener
{
public:
    explicit AudioEditorComponent(EditHolder&);
    ~AudioEditorComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    { return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group); }

private:
    EditHolder& editHolder;
    std::unique_ptr<juce::AudioThumbnail> thumbnail;
    te::EditItemID loadedClipID;
    juce::TextButton previousTake { "Previous take" };
    juce::TextButton nextTake { "Next take" };
    juce::TextButton compButton { "Create comp" };
    juce::TextButton splitButton { "Split at playhead" };
    juce::TextButton useTakeButton { "Use next take" };
    juce::Slider gainSlider;
    juce::Label gainLabel { {}, "CLIP GAIN" };

    void updateForSelection();
    void editChanged() override { updateForSelection(); }
    void selectionChanged() override { updateForSelection(); }
    void changeListenerCallback(juce::ChangeBroadcaster*) override { repaint(); }
};
