#include "EmberLookAndFeel.h"

EmberLookAndFeel::EmberLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, EmberColours::soot);
    setColour(juce::TextButton::buttonColourId, EmberColours::smoke);
    setColour(juce::TextButton::buttonOnColourId, EmberColours::ember);
    setColour(juce::TextButton::textColourOffId, EmberColours::bone);
    setColour(juce::TextButton::textColourOnId, EmberColours::soot);
    setColour(juce::Label::textColourId, EmberColours::bone);
    setColour(juce::TextEditor::backgroundColourId, EmberColours::graphite);
    setColour(juce::TextEditor::textColourId, EmberColours::bone);
    setColour(juce::TextEditor::outlineColourId, EmberColours::smoke);
    setColour(juce::TextEditor::focusedOutlineColourId, EmberColours::ember);
    setColour(juce::ListBox::backgroundColourId, EmberColours::graphite);
    setColour(juce::ListBox::outlineColourId, EmberColours::smoke);
    setColour(juce::PopupMenu::backgroundColourId, EmberColours::graphite);
    setColour(juce::PopupMenu::textColourId, EmberColours::bone);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, EmberColours::ember);
    setColour(juce::PopupMenu::highlightedTextColourId, EmberColours::soot);
    setColour(juce::Slider::thumbColourId, EmberColours::ember);
    setColour(juce::Slider::trackColourId, EmberColours::smoke);
    setColour(juce::Slider::textBoxTextColourId, EmberColours::bone);
    setColour(juce::Slider::textBoxBackgroundColourId, EmberColours::graphite);
}

juce::Font EmberLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    return juce::Font(juce::FontOptions("Atkinson Hyperlegible", juce::jmin(14.0f, buttonHeight * 0.46f), juce::Font::plain));
}

juce::Font EmberLookAndFeel::getLabelFont(juce::Label& label)
{
    return juce::Font(juce::FontOptions(label.getName().containsIgnoreCase("data") ? "IBM Plex Mono" : "Atkinson Hyperlegible",
                                        juce::jmax(12.0f, label.getFont().getHeight()), juce::Font::plain));
}

juce::Font EmberLookAndFeel::getMenuBarFont(juce::MenuBarComponent&, int, const juce::String&)
{
    return juce::Font(juce::FontOptions("Atkinson Hyperlegible", 13.0f, juce::Font::plain));
}

void EmberLookAndFeel::drawMenuBarBackground(juce::Graphics& g, int, int, bool, juce::MenuBarComponent&)
{
    g.fillAll(EmberColours::soot);
}

void EmberLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                             const juce::Colour& background,
                                             bool highlighted, bool down)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    auto colour = button.getToggleState() ? EmberColours::ember : background;
    if (down)
        colour = colour.darker(0.16f);
    else if (highlighted)
        colour = colour.brighter(0.10f);
    g.setColour(colour);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(button.hasKeyboardFocus(true) ? EmberColours::ember : EmberColours::smoke.brighter(0.15f));
    g.drawRoundedRectangle(bounds, 4.0f, button.hasKeyboardFocus(true) ? 2.0f : 1.0f);
}
