#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>
#include "Engine/EmberEngine.h"
#include "Engine/EditHolder.h"
#include "UI/TitleBarComponent.h"
#include "UI/TransportBar.h"
#include "UI/TimelineComponent.h"
#include "UI/TrackComponent.h"
#include "UI/EmberLookAndFeel.h"
#include "UI/ContentBrowser.h"
#include "UI/InspectorComponent.h"
#include "UI/PianoRollComponent.h"

namespace te = tracktion::engine;

class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      private EditHolder::Listener
{
public:
    explicit MainComponent(juce::DocumentWindow* ownerWindow);
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex(int topLevelMenuIndex, const juce::String& menuName) override;
    void menuItemSelected(int menuItemID, int topLevelMenuIndex) override;

private:
    class SplitterBar : public juce::Component
    {
    public:
        enum class Orientation { vertical, horizontal };
        enum class CollapseEdge { none, left, right, bottom };

        SplitterBar(Orientation orientation_, CollapseEdge collapseEdge_,
                    std::function<void(int)> onResize_,
                    std::function<void()> onCollapse_ = {},
                    std::function<bool(int)> onReveal_ = {},
                    std::function<void()> onRevealEnd_ = {},
                    std::function<void()> onDragEnd_ = {})
            : orientation(orientation_), collapseEdge(collapseEdge_),
              onResize(std::move(onResize_)), onCollapse(std::move(onCollapse_)),
              onReveal(std::move(onReveal_)), onRevealEnd(std::move(onRevealEnd_)),
              onDragEnd(std::move(onDragEnd_))
        {
            setWantsKeyboardFocus(false);
            setMouseCursor(orientation == Orientation::vertical
                               ? juce::MouseCursor::LeftRightResizeCursor
                               : juce::MouseCursor::UpDownResizeCursor);
        }

        void setCollapsed(bool collapsed_)
        {
            if (collapsed == collapsed_)
                return;
            collapsed = collapsed_;
            repaint();
        }

        void paint(juce::Graphics& g) override
        {
            const auto highlight = isMouseOverOrDragging();

            if (collapsed)
            {
                g.setColour(highlight ? EmberColours::ember : EmberColours::smoke.brighter(0.1f));
                if (orientation == Orientation::vertical)
                    g.fillRoundedRectangle(juce::Rectangle<float>((static_cast<float>(getWidth()) - 5.0f) / 2.0f,
                                                                  (static_cast<float>(getHeight()) - 44.0f) / 2.0f,
                                                                  5.0f, 44.0f), 2.5f);
                else
                    g.fillRoundedRectangle(juce::Rectangle<float>((static_cast<float>(getWidth()) - 44.0f) / 2.0f,
                                                                  (static_cast<float>(getHeight()) - 5.0f) / 2.0f,
                                                                  44.0f, 5.0f), 2.5f);
                return;
            }

            g.setColour(highlight ? EmberColours::ember : EmberColours::smoke);
            if (orientation == Orientation::vertical)
                g.fillRect((getWidth() - 1) / 2, 0, 1, getHeight());
            else
                g.fillRect(0, (getHeight() - 1) / 2, getWidth(), 1);
        }

        void mouseEnter(const juce::MouseEvent&) override { repaint(); }
        void mouseExit(const juce::MouseEvent&) override { repaint(); }

        void mouseDown(const juce::MouseEvent& e) override
        {
            isDragging = true;
            revealing = collapsed;
            lastDragScreenPos = e.getScreenPosition();
            repaint();
        }

        void mouseDrag(const juce::MouseEvent& e) override
        {
            if (!isDragging)
                return;

            const auto currentScreenPos = e.getScreenPosition();
            const auto delta = orientation == Orientation::vertical
                                   ? currentScreenPos.x - lastDragScreenPos.x
                                   : currentScreenPos.y - lastDragScreenPos.y;
            lastDragScreenPos = currentScreenPos;

            if (revealing)
            {
                if (onReveal)
                    revealing = onReveal(getRevealSize(currentScreenPos));
                repaint();
                return;
            }

            if (delta != 0)
            {
                if (wantsCollapse(delta, currentScreenPos))
                {
                    if (onCollapse)
                        onCollapse();
                    revealing = true;
                }
                else
                {
                    onResize(delta);
                }
            }

            repaint();
        }

        void mouseUp(const juce::MouseEvent&) override
        {
            if (!isDragging)
                return;

            isDragging = false;

            if (revealing)
            {
                revealing = false;
                if (onRevealEnd)
                    onRevealEnd();
            }
            else
            {
                if (onDragEnd)
                    onDragEnd();
            }

            repaint();
        }

    private:
        int getRevealSize(juce::Point<int> screenPos) const
        {
            const auto parentScreen = getParentScreenBounds();

            switch (collapseEdge)
            {
                case CollapseEdge::left:   return screenPos.x - parentScreen.getX();
                case CollapseEdge::right:  return parentScreen.getRight() - screenPos.x;
                case CollapseEdge::bottom: return parentScreen.getBottom() - screenPos.y;
                case CollapseEdge::none:   break;
            }
            return 0;
        }

        juce::Rectangle<int> getParentScreenBounds() const
        {
            return getParentComponent() != nullptr ? getParentComponent()->getScreenBounds()
                                                   : getScreenBounds();
        }

        bool wantsCollapse(int delta, juce::Point<int> screenPos) const
        {
            if (collapseEdge == CollapseEdge::none || onCollapse == nullptr)
                return false;

            const auto parentScreen = getParentScreenBounds();
            constexpr int edgeMargin = 14;

            switch (collapseEdge)
            {
                case CollapseEdge::left:
                    return delta < 0 && screenPos.x <= parentScreen.getX() + edgeMargin;
                case CollapseEdge::right:
                    return delta > 0 && screenPos.x >= parentScreen.getRight() - edgeMargin;
                case CollapseEdge::bottom:
                    return delta > 0 && screenPos.y >= parentScreen.getBottom() - edgeMargin;
                case CollapseEdge::none:
                    break;
            }
            return false;
        }

        Orientation orientation;
        CollapseEdge collapseEdge;
        std::function<void(int)> onResize;
        std::function<void()> onCollapse;
        std::function<bool(int)> onReveal;
        std::function<void()> onRevealEnd;
        std::function<void()> onDragEnd;
        bool isDragging = false;
        bool revealing = false;
        bool collapsed = false;
        juce::Point<int> lastDragScreenPos;
    };

    static constexpr int titleBarHeight = 32;
    static constexpr int transportBarHeight = 50;
    static constexpr int minBrowserWidth = 150;
    static constexpr int maxBrowserWidth = 600;
    static constexpr int minInspectorWidth = 180;
    static constexpr int maxInspectorWidth = 700;
    static constexpr int minDetailHeight = 100;
    static constexpr int maxDetailHeight = 600;
    static constexpr int collapsedHandleInset = 8;
    static constexpr int collapsedHandleSize = 10;

    EmberLookAndFeel emberLookAndFeel;
    EmberEngine engine;
    EditHolder editHolder;

    TitleBarComponent titleBar;
    TransportBar transportBar;
    ContentBrowser contentBrowser;
    TimelineComponent timelineComponent;
    InspectorComponent inspectorComponent;
    PianoRollComponent pianoRollComponent;

    int browserWidth = 0;
    int inspectorWidth = 0;
    int detailHeight = 0;
    bool browserCollapsed = false;
    bool inspectorCollapsed = false;
    bool detailCollapsed = false;
    int browserExpandedWidth = 0;
    int inspectorExpandedWidth = 0;
    int detailExpandedHeight = 0;
    bool panelSizesInitialised = false;

    SplitterBar browserSplitter;
    SplitterBar inspectorSplitter;
    SplitterBar pianoRollSplitter;

    std::vector<juce::PluginDescription> pluginMenuItems;
    std::unique_ptr<juce::PropertiesFile> pluginSettings;

    void clampPanelSizes();
    void updatePanelSizes();
    void savePanelSizes();
    void editChanged() override { repaint(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
