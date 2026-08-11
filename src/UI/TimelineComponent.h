#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>
#include <optional>
#include "../Engine/EditHolder.h"

class TimelineComponent : public juce::Component,
                          public juce::Timer,
                          private EditHolder::Listener,
                          public juce::FileDragAndDropTarget,
                          private juce::ChangeListener
{
public:
    TimelineComponent(EditHolder& editHolder);
    ~TimelineComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseDoubleClick(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void timerCallback() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    { return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group); }

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    void setHorizontalZoom(double pixelsPerSecond);
    double getHorizontalZoom() const { return pixelsPerSecond; }

    void setVerticalZoom(double pixelsPerTrack);
    double getVerticalZoom() const { return pixelsPerTrack; }

    void setTrackHeaderWidth(int width);
    int getTrackHeaderWidth() const { return trackHeaderWidth; }

    std::function<void(int)> onTrackHeaderWidthChanged;

private:
    class TrackHeaderResizeBar : public juce::Component
    {
    public:
        explicit TrackHeaderResizeBar(TimelineComponent&);

        void paint(juce::Graphics&) override;
        void mouseEnter(const juce::MouseEvent&) override;
        void mouseExit(const juce::MouseEvent&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;

    private:
        TimelineComponent& owner;
        int dragStartScreenX = 0;
        int dragStartWidth = 0;
        bool resizeActive = false;
    };

    static constexpr int minTrackHeaderWidth = 160;
    static constexpr int maxTrackHeaderWidth = 320;
    static constexpr int trackHeaderResizeBarWidth = 6;

    EditHolder& editHolder;
    TrackHeaderResizeBar trackHeaderResizeBar;

    double pixelsPerSecond = 100.0;
    double pixelsPerTrack = 60.0;
    int trackHeaderWidth = 176;
    int rulerHeight = 30;
    enum class Tool { select, range, draw, split, mute };
    enum class DragMode { none, move, trimStart, trimEnd, fadeIn, fadeOut, range, rulerSeek };
    enum class SnapOperation { move, trim, fade, split, draw, range, drop };
    enum class SnapSource { none, grid, events, cursor };
    struct SnapResult
    {
        tracktion::TimePosition time;
        SnapSource source = SnapSource::none;
    };
    struct GridLine
    {
        tracktion::TimePosition time;
        int level = 0; // 0 subdivision, 1 beat/secondary, 2 bar/major
        juce::String label;
    };
    struct TrackDragState
    {
        te::EditItemID trackID;
        juce::Point<int> mouseDownPosition;
        int sourceIndex = -1;
        int insertionSlot = -1;
        int pointerY = 0;
        int grabOffsetY = 0;
        bool active = false;
    };
    Tool activeTool = Tool::select;
    DragMode dragMode = DragMode::none;
    TrackDragState trackDrag;
    double horizontalOffsetSeconds = 0.0;
    double verticalOffsetPixels = 0.0;
    tracktion::TimePosition rangeAnchor;
    tracktion::TimePosition dragAnchorTime;
    tracktion::TimeRange originalClipRange;
    tracktion::TimeDuration originalFadeIn;
    tracktion::TimeDuration originalFadeOut;
    std::optional<tracktion::TimePosition> activeSnapGuide;
    juce::AudioFormatManager audioFormatManager;
    juce::AudioThumbnailCache thumbnailCache { 64 };
    std::map<uint64_t, std::unique_ptr<juce::AudioThumbnail>> thumbnails;

    tracktion::TimePosition getTimeFromX(int x) const;
    int getXFromTime(tracktion::TimePosition time) const;
    double getMusicalGridStepBeats(tracktion::TimePosition reference, bool forDrawing) const;
    double getTimeGridStepSeconds(bool forDrawing) const;
    tracktion::TimePosition snapToGrid(tracktion::TimePosition raw,
                                       std::optional<tracktion::TimePosition> relativeOrigin) const;
    SnapResult resolveSnap(tracktion::TimePosition raw, SnapOperation operation,
                           const te::Clip* sourceClip, bool bypass,
                           std::optional<tracktion::TimePosition> relativeOrigin = std::nullopt);
    std::vector<GridLine> buildGridLines() const;
    int getTrackFromY(int y) const;
    double getMaxVerticalOffset() const;
    juce::Rectangle<int> getTrackHeaderBounds(int trackIndex) const;
    juce::Rectangle<int> getTrackNameBounds(int trackIndex) const;
    juce::Rectangle<int> getTrackControlsBounds(int trackIndex) const;
    juce::Rectangle<int> getToolButtonBounds(int toolIndex) const;
    int getTrackInsertionSlot(int y, int trackCount) const;
    void updateTrackDrag(int pointerY);
    void clearTrackDrag();

    void drawTimeRuler(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawTimelineGrid(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawTrackHeaders(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawTrackDragOverlay(juce::Graphics& g);
    void drawClips(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawPlayhead(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawSnapGuide(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawOverview(juce::Graphics& g);
    void selectToolAt(int x);
    te::Clip* findClipAt(juce::Point<int> point) const;
    juce::Rectangle<int> getClipBounds(const te::Clip& clip, int trackIndex) const;
    juce::AudioThumbnail* getThumbnail(te::WaveAudioClip&);
    void changeListenerCallback(juce::ChangeBroadcaster*) override { repaint(); }
    void editChanged() override { repaint(); }
    void transportChanged() override { repaint(); }
    void selectionChanged() override { repaint(); }
    void timelineSettingsChanged() override { repaint(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TimelineComponent)
};
