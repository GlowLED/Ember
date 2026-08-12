#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>
#include <optional>
#include <set>
#include <vector>
#include "../Engine/EditHolder.h"
#include "TrackComponent.h"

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
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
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
    std::function<void()> onOpenEditor;
    std::function<void(juce::String)> onContextMessage;
    void setActiveTool(int toolIndex);
    ProjectTool getActiveTool() const { return activeTool; }
    void setToolPreferences(ToolPreferences preferences) { toolPreferences = preferences; }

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
    int rulerHeight = 84;
    enum class DragMode { none, move, trimStart, trimEnd, fadeIn, fadeOut, range, rangeMove, rulerSeek,
                          marquee, mutePaint, drawPart, zoomMarquee };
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
    struct ClipDragOrigin
    {
        te::EditItemID clipID;
        int trackIndex = -1;
        tracktion::TimePosition start;
    };
    struct ClipTrimOrigin
    {
        te::EditItemID clipID;
        tracktion::TimeRange range;
    };
    ProjectTool activeTool = ProjectTool::object;
    ToolPreferences toolPreferences;
    DragMode dragMode = DragMode::none;
    TrackDragState trackDrag;
    std::vector<ClipDragOrigin> clipDragOrigins;
    tracktion::TimeDuration clipDragDelta;
    int clipDragTrackDelta = 0;
    bool clipDragValid = true;
    bool clipDragCopy = false;
    bool clipDragSharedCopy = false;
    bool clipDragActive = false;
    std::vector<ClipTrimOrigin> clipTrimOrigins;
    te::EditItemID trimPrimaryClipID;
    int trimPointerOffsetPixels = 0;
    te::EditItemID hoveredTrimClipID;
    DragMode hoveredTrimEdge = DragMode::none;
    bool mutePaintState = false;
    std::set<uint64_t> mutePaintVisited;
    std::optional<int> invalidDrawTrack;
    juce::int64 invalidDrawFeedbackExpires = 0;
    juce::Point<int> marqueeAnchor;
    juce::Rectangle<int> marqueeBounds;
    juce::Array<te::EditItemID> marqueeBaseSelection;
    bool marqueeAdditive = false;
    double horizontalOffsetSeconds = 0.0;
    double verticalOffsetPixels = 0.0;
    tracktion::TimePosition rangeAnchor;
    int rangeAnchorTrack = -1;
    SelectionRange rangeDragOriginal;
    tracktion::TimePosition rangeMoveAnchor;
    int rangeMoveAnchorTrack = -1;
    tracktion::TimePosition drawAnchor;
    int drawTrackIndex = -1;
    tracktion::TimePosition dragAnchorTime;
    tracktion::TimeRange originalClipRange;
    tracktion::TimeDuration originalFadeIn;
    tracktion::TimeDuration originalFadeOut;
    std::optional<tracktion::TimePosition> activeSnapGuide;
    juce::AudioFormatManager audioFormatManager;
    juce::AudioThumbnailCache thumbnailCache { 64 };
    std::map<uint64_t, std::unique_ptr<juce::AudioThumbnail>> thumbnails;
    std::vector<std::unique_ptr<TrackComponent>> trackHeaders;

    tracktion::TimePosition getTimeFromX(int x) const;
    int getXFromTime(tracktion::TimePosition time) const;
    double getMusicalGridStepBeats(tracktion::TimePosition reference, bool forDrawing) const;
    double getTimeGridStepSeconds(bool forDrawing) const;
    tracktion::TimeDuration getClipTrimMinimumLength(const ClipTrimOrigin&, DragMode,
                                                     bool bypassSnap) const;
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
    void rebuildTrackHeaders();
    void layoutTrackHeaders();
    void updateClipDrag(const juce::MouseEvent&);
    void updateClipTrim(const juce::MouseEvent&);
    void updateClipEdgeHover(juce::Point<int>);
    DragMode getClipDragModeAt(const te::Clip&, juce::Point<int>) const;
    void clearClipTrimState();
    void updateMarqueeSelection();
    bool tryCreatePartAt(juce::Point<int>, std::optional<tracktion::TimePosition> dragEnd = std::nullopt);
    tracktion::TimeRange getDefaultPartRange(tracktion::TimePosition) const;
    void showContextMenu(const juce::MouseEvent&);
    void showToolbox(juce::Point<int>);
    void showTrackMenu(te::EditItemID, juce::Point<int>);
    void showClipMenu(te::EditItemID, tracktion::TimePosition, juce::Point<int>);
    void showCanvasMenu(tracktion::TimePosition, juce::Point<int>);
    void renameTrack(te::EditItemID);
    void chooseTrackColour(te::EditItemID);

    void drawTimeRuler(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawTimelineGrid(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawTrackHeaders(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawTrackDragOverlay(juce::Graphics& g);
    void drawClips(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawPlayhead(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawSnapGuide(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawOverview(juce::Graphics& g);
    void drawRangeSelection(juce::Graphics& g);
    void drawMarquee(juce::Graphics& g);
    void drawClipDragOverlay(juce::Graphics& g);
    void drawInvalidDrawFeedback(juce::Graphics& g);
    void selectToolAt(int x);
    te::Clip* findClipEdgeAt(juce::Point<int>, DragMode& edge) const;
    te::Clip* findClipAt(juce::Point<int> point) const;
    juce::Rectangle<int> getClipLogicalBounds(const te::Clip& clip, int trackIndex) const;
    juce::Rectangle<int> getClipBounds(const te::Clip& clip, int trackIndex) const;
    juce::AudioThumbnail* getThumbnail(te::WaveAudioClip&);
    void changeListenerCallback(juce::ChangeBroadcaster*) override { repaint(); }
    void editChanged() override;
    void transportChanged() override { repaint(); }
    void selectionChanged() override { repaint(); }
    void timelineSettingsChanged() override { repaint(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TimelineComponent)
};
