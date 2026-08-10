#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class TitleBarComponent : public juce::Component
{
public:
    TitleBarComponent(juce::DocumentWindow& ownerWindow, juce::MenuBarModel* model);
    ~TitleBarComponent() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    class WindowControlButton : public juce::Button
    {
    public:
        enum class Type
        {
            minimise,
            maximise,
            close
        };

        WindowControlButton(Type buttonType, juce::String tooltip);

        void paintButton(juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

    private:
        Type type;
    };

    juce::DocumentWindow& owner;
    juce::ComponentDragger windowDragger;

    juce::MenuBarComponent menuBar;
    WindowControlButton minimiseButton { WindowControlButton::Type::minimise, "Minimise" };
    WindowControlButton maximiseButton { WindowControlButton::Type::maximise, "Maximise / Restore" };
    WindowControlButton closeButton { WindowControlButton::Type::close, "Close" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TitleBarComponent)
};
