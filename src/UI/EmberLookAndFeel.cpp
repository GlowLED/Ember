#include "EmberLookAndFeel.h"
#include <EmberAssets.h>

EmberLookAndFeel::EmberLookAndFeel()
{
    atkinsonRegular = juce::Typeface::createSystemTypefaceFor(
        EmberAssets::AtkinsonHyperlegibleRegular_ttf,
        static_cast<size_t>(EmberAssets::AtkinsonHyperlegibleRegular_ttfSize));
    atkinsonBold = juce::Typeface::createSystemTypefaceFor(
        EmberAssets::AtkinsonHyperlegibleBold_ttf,
        static_cast<size_t>(EmberAssets::AtkinsonHyperlegibleBold_ttfSize));
    plexMono = juce::Typeface::createSystemTypefaceFor(
        EmberAssets::IBMPlexMonoRegular_ttf,
        static_cast<size_t>(EmberAssets::IBMPlexMonoRegular_ttfSize));

    addIcon("play", EmberAssets::play_svg, EmberAssets::play_svgSize);
    addIcon("stop", EmberAssets::square_svg, EmberAssets::square_svgSize);
    addIcon("record", EmberAssets::circle_svg, EmberAssets::circle_svgSize);
    addIcon("loop", EmberAssets::repeat2_svg, EmberAssets::repeat2_svgSize);
    addIcon("undo", EmberAssets::undo2_svg, EmberAssets::undo2_svgSize);
    addIcon("redo", EmberAssets::redo2_svg, EmberAssets::redo2_svgSize);
    addIcon("left-zone", EmberAssets::panelleft_svg, EmberAssets::panelleft_svgSize);
    addIcon("right-zone", EmberAssets::panelright_svg, EmberAssets::panelright_svgSize);
    addIcon("lower-zone", EmberAssets::panelbottom_svg, EmberAssets::panelbottom_svgSize);
    addIcon("maximize", EmberAssets::maximize2_svg, EmberAssets::maximize2_svgSize);
    addIcon("search", EmberAssets::search_svg, EmberAssets::search_svgSize);
    addIcon("waveform", EmberAssets::audiowaveform_svg, EmberAssets::audiowaveform_svgSize);
    addIcon("mixer", EmberAssets::slidershorizontal_svg, EmberAssets::slidershorizontal_svgSize);
    addIcon("magnet", EmberAssets::magnet_svg, EmberAssets::magnet_svgSize);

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
    setColour(juce::Slider::textBoxOutlineColourId, EmberColours::border);
    setColour(juce::ComboBox::backgroundColourId, EmberColours::graphite);
    setColour(juce::ComboBox::textColourId, EmberColours::bone);
    setColour(juce::ComboBox::outlineColourId, EmberColours::border);
    setColour(juce::ScrollBar::thumbColourId, EmberColours::border);
    setColour(juce::ScrollBar::backgroundColourId, EmberColours::coal);
    setColour(juce::TooltipWindow::backgroundColourId, EmberColours::bone);
    setColour(juce::TooltipWindow::textColourId, EmberColours::soot);
    setColour(juce::TooltipWindow::outlineColourId, EmberColours::ember);
}

void EmberLookAndFeel::addIcon(const juce::String& name, const void* data, size_t size)
{
    auto drawable = juce::Drawable::createFromImageData(data, size);
    if (drawable == nullptr)
        return;

    auto active = drawable->createCopy();
    drawable->replaceColour(juce::Colours::black, EmberColours::bone);
    active->replaceColour(juce::Colours::black, EmberColours::soot);
    icons.push_back({ name, std::move(drawable), std::move(active) });
}

juce::Typeface::Ptr EmberLookAndFeel::getTypefaceForFont(const juce::Font& font)
{
    if (font.getTypefaceName().containsIgnoreCase("IBM Plex Mono"))
        return plexMono;

    return font.isBold() ? atkinsonBold : atkinsonRegular;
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

void EmberLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button,
                                      bool, bool)
{
    const auto iconName = button.getProperties().getWithDefault("emberIcon", {}).toString();
    const auto icon = std::find_if(icons.begin(), icons.end(), [&iconName] (const IconSet& item)
    {
        return item.name == iconName;
    });

    if (icon == icons.end())
    {
        juce::LookAndFeel_V4::drawButtonText(g, button, false, false);
        return;
    }

    const auto active = button.getToggleState();
    auto* drawable = active ? icon->active.get() : icon->normal.get();
    auto bounds = button.getLocalBounds().toFloat().reduced(6.0f, 5.0f);
    const bool showLabel = button.getWidth() >= 64;
    auto iconBounds = showLabel ? bounds.removeFromLeft(18.0f) : bounds;
    drawable->drawWithin(g, iconBounds, juce::RectanglePlacement::centred, button.isEnabled() ? 1.0f : 0.45f);

    if (showLabel)
    {
        g.setColour(active ? EmberColours::soot : EmberColours::bone);
        g.setFont(getTextButtonFont(button, button.getHeight()));
        g.drawFittedText(button.getButtonText(), bounds.toNearestInt(),
                         juce::Justification::centredLeft, 1);
    }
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

void EmberLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                        bool highlighted, bool down)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    auto colour = button.getToggleState() ? EmberColours::ember : EmberColours::smoke;
    if (down)
        colour = colour.darker(0.15f);
    else if (highlighted)
        colour = colour.brighter(0.10f);
    g.setColour(colour);
    g.fillRoundedRectangle(bounds, EmberMetrics::cornerRadius);
    g.setColour(button.getToggleState() ? EmberColours::soot : EmberColours::bone);
    g.setFont(juce::Font(juce::FontOptions("Atkinson Hyperlegible",
                                          juce::jmin(13.0f, button.getHeight() * 0.46f),
                                          juce::Font::plain)));
    g.drawText(button.getButtonText(), button.getLocalBounds().reduced(6, 0), juce::Justification::centred);
    g.setColour(button.hasKeyboardFocus(true) ? EmberColours::ember : EmberColours::border);
    g.drawRoundedRectangle(bounds, EmberMetrics::cornerRadius,
                           button.hasKeyboardFocus(true) ? 2.0f : 1.0f);
}

void EmberLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPos, float, float,
                                        juce::Slider::SliderStyle style, juce::Slider& slider)
{
    const bool vertical = style == juce::Slider::LinearVertical
                       || style == juce::Slider::LinearBarVertical;
    auto track = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                        static_cast<float>(width), static_cast<float>(height));
    if (vertical)
        track = track.withSizeKeepingCentre(4.0f, track.getHeight() - 8.0f);
    else
        track = track.withSizeKeepingCentre(track.getWidth() - 8.0f, 4.0f);

    g.setColour(EmberColours::smoke);
    g.fillRoundedRectangle(track, 2.0f);
    auto active = track;
    if (vertical)
        active = track.withTop(sliderPos);
    else
        active = track.withRight(sliderPos);
    g.setColour(slider.isEnabled() ? EmberColours::ember : EmberColours::mutedBone.withAlpha(0.5f));
    g.fillRoundedRectangle(active, 2.0f);

    g.setColour(slider.isEnabled() ? EmberColours::bone : EmberColours::mutedBone);
    if (vertical)
        g.fillRoundedRectangle(track.getX() - 4.0f, sliderPos - 2.0f, track.getWidth() + 8.0f, 5.0f, 2.0f);
    else
        g.fillRoundedRectangle(sliderPos - 2.0f, track.getY() - 4.0f, 5.0f, track.getHeight() + 8.0f, 2.0f);
}

void EmberLookAndFeel::drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y,
                                     int width, int height, bool vertical,
                                     int thumbStartPosition, int thumbSize,
                                     bool mouseOver, bool mouseDown)
{
    g.setColour(EmberColours::coal);
    g.fillRect(x, y, width, height);
    auto thumb = vertical
        ? juce::Rectangle<float>(static_cast<float>(x + 3), static_cast<float>(thumbStartPosition),
                                 static_cast<float>(width - 6), static_cast<float>(thumbSize))
        : juce::Rectangle<float>(static_cast<float>(thumbStartPosition), static_cast<float>(y + 3),
                                 static_cast<float>(thumbSize), static_cast<float>(height - 6));
    g.setColour(mouseDown ? EmberColours::ember : mouseOver ? EmberColours::border.brighter(0.15f)
                                                            : EmberColours::border);
    g.fillRoundedRectangle(thumb, 3.0f);
}

void EmberLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool down,
                                    int buttonX, int buttonY, int buttonW, int buttonH,
                                    juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(width - 1), static_cast<float>(height - 1));
    g.setColour(down ? EmberColours::smoke.brighter(0.08f) : EmberColours::graphite);
    g.fillRoundedRectangle(bounds, EmberMetrics::cornerRadius);
    g.setColour(box.hasKeyboardFocus(true) ? EmberColours::ember : EmberColours::border);
    g.drawRoundedRectangle(bounds, EmberMetrics::cornerRadius, box.hasKeyboardFocus(true) ? 2.0f : 1.0f);
    juce::Path arrow;
    const auto cx = static_cast<float>(buttonX + buttonW / 2);
    const auto cy = static_cast<float>(buttonY + buttonH / 2);
    arrow.startNewSubPath(cx - 4.0f, cy - 2.0f);
    arrow.lineTo(cx, cy + 2.0f);
    arrow.lineTo(cx + 4.0f, cy - 2.0f);
    g.setColour(EmberColours::mutedBone);
    g.strokePath(arrow, juce::PathStrokeType(1.5f));
}
