#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <vector>

namespace EmberColours
{
    inline const juce::Colour soot       { 0xff151417 };
    inline const juce::Colour coal       { 0xff1b1a1e };
    inline const juce::Colour graphite   { 0xff222027 };
    inline const juce::Colour smoke      { 0xff312c36 };
    inline const juce::Colour border     { 0xff49414f };
    inline const juce::Colour ember      { 0xffd88a4b };
    inline const juce::Colour sage       { 0xff7fa79a };
    inline const juce::Colour bone       { 0xffe6ded3 };
    inline const juce::Colour mutedBone  { 0xffaaa2a0 };
    inline const juce::Colour record     { 0xffe86f6f };
    inline const juce::Colour warning    { 0xffe0b35e };
    inline const juce::Colour meterLow   { 0xff78a98d };
    inline const juce::Colour meterHigh  { 0xffd9a45d };
}

namespace EmberMetrics
{
    constexpr int space1 = 4;
    constexpr int space2 = 8;
    constexpr int space3 = 12;
    constexpr int controlHeight = 28;
    constexpr int compactControlHeight = 24;
    constexpr int minimumHitSize = 28;
    constexpr float cornerRadius = 4.0f;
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
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    void drawScrollbar(juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height,
                       bool vertical, int thumbStartPosition, int thumbSize,
                       bool mouseOver, bool mouseDown) override;
    void drawComboBox(juce::Graphics&, int width, int height, bool down,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox&) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;

    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;

private:
    juce::Typeface::Ptr atkinsonRegular;
    juce::Typeface::Ptr atkinsonBold;
    juce::Typeface::Ptr plexMono;
    struct IconSet
    {
        juce::String name;
        std::unique_ptr<juce::Drawable> normal;
        std::unique_ptr<juce::Drawable> active;
    };
    std::vector<IconSet> icons;

    void addIcon(const juce::String&, const void*, size_t);
};
