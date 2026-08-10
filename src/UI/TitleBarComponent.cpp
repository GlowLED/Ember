#include "TitleBarComponent.h"
#include "EmberLookAndFeel.h"

TitleBarComponent::TitleBarComponent(juce::DocumentWindow& ownerWindow, juce::MenuBarModel* model)
    : owner(ownerWindow),
      menuBar(model)
{
    minimiseButton.onClick = [this] { owner.setMinimised(true); };
    maximiseButton.onClick = [this]
    {
        owner.setFullScreen(!owner.isFullScreen());
        maximiseButton.setToggleState(owner.isFullScreen(), juce::dontSendNotification);
    };
    closeButton.onClick = [this] { owner.closeButtonPressed(); };

    addAndMakeVisible(menuBar);
    addAndMakeVisible(minimiseButton);
    addAndMakeVisible(maximiseButton);
    addAndMakeVisible(closeButton);
}

void TitleBarComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::soot);

    g.setColour(EmberColours::smoke);
    g.fillRect(0, getHeight() - 1, getWidth(), 1);
}

void TitleBarComponent::resized()
{
    constexpr int buttonWidth = 28;
    constexpr int leftMargin = 6;

    auto area = getLocalBounds();

    closeButton.setBounds(area.removeFromRight(buttonWidth));
    maximiseButton.setBounds(area.removeFromRight(buttonWidth));
    minimiseButton.setBounds(area.removeFromRight(buttonWidth));

    int menuBarWidth = 0;
    if (menuBar.getModel() != nullptr)
        for (const auto& name : menuBar.getModel()->getMenuBarNames())
            menuBarWidth += getLookAndFeel().getMenuBarItemWidth(menuBar, 0, name);

    menuBar.setBounds(leftMargin, 0, menuBarWidth, getHeight());

    maximiseButton.setToggleState(owner.isFullScreen(), juce::dontSendNotification);
}

void TitleBarComponent::mouseDown(const juce::MouseEvent& e)
{
    if (!owner.isFullScreen())
        windowDragger.startDraggingComponent(&owner, e);
}

void TitleBarComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (!owner.isFullScreen())
        windowDragger.dragComponent(&owner, e, nullptr);
}

void TitleBarComponent::mouseDoubleClick(const juce::MouseEvent&)
{
    owner.setFullScreen(!owner.isFullScreen());
    maximiseButton.setToggleState(owner.isFullScreen(), juce::dontSendNotification);
}

TitleBarComponent::WindowControlButton::WindowControlButton(Type buttonType, juce::String tooltip)
    : juce::Button(juce::String()),
      type(buttonType)
{
    setTooltip(tooltip);
    setWantsKeyboardFocus(false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void TitleBarComponent::WindowControlButton::paintButton(juce::Graphics& g,
                                                         bool isMouseOverButton,
                                                         bool isButtonDown)
{
    auto bounds = getLocalBounds().toFloat().reduced(3.0f);

    auto background = juce::Colours::transparentBlack;
    if (type == Type::close)
    {
        if (isButtonDown)
            background = EmberColours::record.darker(0.15f);
        else if (isMouseOverButton)
            background = EmberColours::record;
    }
    else
    {
        if (isButtonDown)
            background = EmberColours::smoke.darker(0.25f);
        else if (isMouseOverButton)
            background = EmberColours::smoke.brighter(0.18f);
    }

    if (background.getAlpha() > 0.01f)
    {
        g.setColour(background);
        g.fillRoundedRectangle(bounds, 6.0f);
    }

    g.setColour(isMouseOverButton ? EmberColours::bone : EmberColours::mutedBone);

    const auto centre = bounds.getCentre();
    const float size = 8.0f;

    switch (type)
    {
        case Type::minimise:
            g.drawLine(centre.x - size, centre.y, centre.x + size, centre.y, 1.4f);
            break;

        case Type::maximise:
            if (getToggleState())
            {
                const auto back = juce::Rectangle<float>(centre.x - size + 2.5f, centre.y - size - 2.5f, size * 2.0f, size * 2.0f);
                const auto front = juce::Rectangle<float>(centre.x - size - 2.5f, centre.y - size + 2.5f, size * 2.0f, size * 2.0f);
                g.drawRect(back, 1.2f);
                g.drawRect(front, 1.2f);
            }
            else
            {
                g.drawRect(juce::Rectangle<float>(centre.x - size, centre.y - size, size * 2.0f, size * 2.0f), 1.4f);
            }
            break;

        case Type::close:
            g.drawLine(centre.x - size, centre.y - size, centre.x + size, centre.y + size, 1.4f);
            g.drawLine(centre.x - size, centre.y + size, centre.x + size, centre.y - size, 1.4f);
            break;
    }
}
