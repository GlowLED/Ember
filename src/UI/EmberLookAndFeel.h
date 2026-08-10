#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace EmberColours
{
    inline const juce::Colour soot       { 0xff151417 };
    inline const juce::Colour graphite   { 0xff222027 };
    inline const juce::Colour smoke      { 0xff312c36 };
    inline const juce::Colour ember      { 0xffd88a4b };
    inline const juce::Colour sage       { 0xff7fa79a };
    inline const juce::Colour bone       { 0xffe6ded3 };
    inline const juce::Colour mutedBone  { 0xffaaa2a0 };
    inline const juce::Colour record     { 0xffd65c5c };
}

class EmberLookAndFeel : public juce::LookAndFeel_V4
{
public:
    EmberLookAndFeel();

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    juce::Font getLabelFont(juce::Label&) override;
    juce::Font getMenuBarFont(juce::MenuBarComponent&, int itemIndex, const juce::String& itemText) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                              bool highlighted, bool down) override;
    void drawMenuBarBackground(juce::Graphics&, int width, int height, bool, juce::MenuBarComponent&) override;
};
