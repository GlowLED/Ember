#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Engine/EditHolder.h"

class StatusBarComponent : public juce::Component,
                           private juce::Timer
{
public:
    explicit StatusBarComponent(EditHolder&);

    void paint(juce::Graphics&) override;
    void setContextMessage(juce::String message);

private:
    EditHolder& editHolder;
    juce::String contextMessage { "Space  Play/Pause    F3  Mixer    F8  Browser" };
    juce::String engineMessage;

    void timerCallback() override;
};

