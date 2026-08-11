#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Engine/EditHolder.h"

class MixerComponent : public juce::Component,
                       private EditHolder::Listener,
                       private juce::AsyncUpdater
{
public:
    explicit MixerComponent(EditHolder&);
    ~MixerComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    { return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group); }

private:
    class ChannelStrip;
    class MasterStrip;

    EditHolder& editHolder;
    juce::Viewport viewport;
    juce::Component stripContent;
    juce::Label emptyLabel;
    std::vector<std::unique_ptr<ChannelStrip>> strips;
    std::unique_ptr<MasterStrip> masterStrip;
    int stripWidth = 96;

    void rebuild();
    void editChanged() override { triggerAsyncUpdate(); }
    void selectionChanged() override;
    void handleAsyncUpdate() override { rebuild(); }
};
