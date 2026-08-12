#include "TimelineComponent.h"
#include "EmberLookAndFeel.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace
{
constexpr int trackDragThreshold = 4;
constexpr int trackDragEdgeZone = 32;
constexpr int clipTrimHandleWidth = 8;
constexpr int minimumVisibleClipWidth = 6;
constexpr double maxTrackDragScrollPerTick = 12.0;
constexpr double snapMagnetRadiusPixels = 8.0;

bool snapTypeUsesGrid(TimelineSnapType type)
{
    return type == TimelineSnapType::grid || type == TimelineSnapType::gridRelative
        || type == TimelineSnapType::gridCursor || type == TimelineSnapType::eventsGridCursor;
}

bool snapTypeUsesEvents(TimelineSnapType type)
{
    return type == TimelineSnapType::events || type == TimelineSnapType::eventsCursor
        || type == TimelineSnapType::eventsGridCursor;
}

bool snapTypeUsesCursor(TimelineSnapType type)
{
    return type == TimelineSnapType::cursor || type == TimelineSnapType::gridCursor
        || type == TimelineSnapType::eventsCursor || type == TimelineSnapType::eventsGridCursor;
}
}

TimelineComponent::TrackHeaderResizeBar::TrackHeaderResizeBar(TimelineComponent& timeline)
    : owner(timeline)
{
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    setWantsKeyboardFocus(false);
}

void TimelineComponent::TrackHeaderResizeBar::paint(juce::Graphics& g)
{
    g.setColour(isMouseOverOrDragging() ? EmberColours::ember : EmberColours::border);
    g.fillRect((getWidth() - 1) / 2, 0, 1, getHeight());
}

void TimelineComponent::TrackHeaderResizeBar::mouseEnter(const juce::MouseEvent&)
{
    repaint();
}

void TimelineComponent::TrackHeaderResizeBar::mouseExit(const juce::MouseEvent&)
{
    repaint();
}

void TimelineComponent::TrackHeaderResizeBar::mouseDown(const juce::MouseEvent& event)
{
    resizeActive = event.mods.isLeftButtonDown();
    if (!resizeActive)
        return;

    dragStartScreenX = event.getScreenX();
    dragStartWidth = owner.getTrackHeaderWidth();
    repaint();
}

void TimelineComponent::TrackHeaderResizeBar::mouseDrag(const juce::MouseEvent& event)
{
    if (resizeActive && event.mods.isLeftButtonDown())
        owner.setTrackHeaderWidth(dragStartWidth + event.getScreenX() - dragStartScreenX);
}

void TimelineComponent::TrackHeaderResizeBar::mouseUp(const juce::MouseEvent&)
{
    const bool resizeFinished = resizeActive;
    resizeActive = false;
    repaint();
    if (resizeFinished
        && owner.getTrackHeaderWidth() != dragStartWidth
        && owner.onTrackHeaderWidthChanged)
        owner.onTrackHeaderWidthChanged(owner.getTrackHeaderWidth());
}

TimelineComponent::TimelineComponent(EditHolder& eh)
    : editHolder(eh), trackHeaderResizeBar(*this)
{
    setTitle("Project timeline");
    setWantsKeyboardFocus(true);
    addAndMakeVisible(trackHeaderResizeBar);
    audioFormatManager.registerBasicFormats();
    editHolder.addListener(this);
    rebuildTrackHeaders();
    startTimerHz(30);
}

TimelineComponent::~TimelineComponent()
{
    stopTimer();
    for (auto& [id, thumbnail] : thumbnails)
    {
        juce::ignoreUnused(id);
        thumbnail->removeChangeListener(this);
    }
    editHolder.removeListener(this);
}

void TimelineComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    g.fillAll(EmberColours::coal);

    auto rulerBounds = bounds.removeFromTop(rulerHeight);
    drawTimeRuler(g, rulerBounds);

    auto headerBounds = bounds.removeFromLeft(trackHeaderWidth);
    drawTrackHeaders(g, headerBounds);

    drawTimelineGrid(g, bounds);
    drawClips(g, bounds);
    drawRangeSelection(g);
    drawSnapGuide(g, bounds);
    drawPlayhead(g, bounds);
    drawOverview(g);
    drawMarquee(g);
}

void TimelineComponent::paintOverChildren(juce::Graphics& g)
{
    drawClipDragOverlay(g);
    drawTrackDragOverlay(g);
    drawInvalidDrawFeedback(g);
}

void TimelineComponent::resized()
{
    layoutTrackHeaders();
    trackHeaderResizeBar.setBounds(trackHeaderWidth - trackHeaderResizeBarWidth / 2,
                                   0,
                                   trackHeaderResizeBarWidth,
                                   getHeight());
    trackHeaderResizeBar.toFront(false);
}

void TimelineComponent::mouseDown(const juce::MouseEvent& event)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    clearTrackDrag();
    grabKeyboardFocus();

    if (event.mods.isPopupMenu())
    {
        const bool modified = event.mods.isShiftDown() || event.mods.isAltDown()
            || event.mods.isCommandDown() || event.mods.isCtrlDown();
        const bool showToolboxNow = toolPreferences.showToolboxOnRightClick ? !modified : modified;
        if (showToolboxNow) showToolbox(event.getPosition());
        else showContextMenu(event);
        return;
    }

    if (event.y < rulerHeight)
    {
        if (!event.mods.isLeftButtonDown())
            return;

        if (event.y < 32)
        {
            selectToolAt(event.x);
            return;
        }

        if (event.y < 56)
            return;

        dragMode = DragMode::rulerSeek;
        if (event.x >= trackHeaderWidth)
            editHolder.setPosition(getTimeFromX(event.x - trackHeaderWidth));
        return;
    }

    if (!event.mods.isLeftButtonDown())
        return;

    if (event.x < trackHeaderWidth)
    {
        const int trackIndex = getTrackFromY(event.y - rulerHeight);
        auto tracks = editHolder.getAudioTracks();
        if (juce::isPositiveAndBelow(trackIndex, tracks.size()))
        {
            auto* track = tracks[trackIndex];
            auto controls = getTrackControlsBounds(trackIndex);
            if (pixelsPerTrack >= 48.0)
            for (int control = 0; control < 3; ++control)
            {
                const auto button = controls.removeFromLeft(28).reduced(2);
                if (!button.contains(event.getPosition()))
                    continue;

                const auto role = editHolder.getTrackRole(track->itemID);
                if (control == 2 && (role == TrackRole::group || role == TrackRole::fxChannel))
                    return;
                editHolder.selectTrack(track->itemID);
                if (control == 0) editHolder.toggleSelectedTrackMute();
                else if (control == 1) editHolder.toggleSelectedTrackSolo();
                else editHolder.toggleSelectedTrackArm();
                return;
            }

            const auto mode = event.mods.isShiftDown() ? SelectionMode::extend
                                                       : SelectionMode::replace;
            editHolder.selectTrack(track->itemID, mode);
            if (!editHolder.isTrackSelected(track->itemID))
                return;
            const auto trackBounds = getTrackHeaderBounds(trackIndex);
            trackDrag.trackID = track->itemID;
            trackDrag.mouseDownPosition = event.getPosition();
            trackDrag.sourceIndex = trackIndex;
            trackDrag.pointerY = event.y;
            trackDrag.grabOffsetY = event.y - trackBounds.getY();
        }
        return;
    }

    if (activeTool == ProjectTool::range && event.x >= trackHeaderWidth)
    {
        const auto current = resolveSnap(getTimeFromX(event.x - trackHeaderWidth),
                                         SnapOperation::range, nullptr, false).time;
        const auto tracks = editHolder.getAudioTracks();
        const int trackIndex = getTrackFromY(event.y - rulerHeight);
        const auto existing = editHolder.getSelectionRange();
        const bool inside = existing.isValid()
            && juce::isPositiveAndBelow(trackIndex, tracks.size())
            && existing.trackIDs.contains(tracks[trackIndex]->itemID)
            && existing.time.contains(current);
        if (inside)
        {
            rangeDragOriginal = existing;
            rangeMoveAnchor = current;
            rangeMoveAnchorTrack = trackIndex;
            dragMode = DragMode::rangeMove;
        }
        else
        {
            rangeAnchor = current;
            rangeAnchorTrack = trackIndex;
            dragMode = DragMode::range;
            SelectionRange selection;
            selection.time = { rangeAnchor, rangeAnchor + tracktion::TimeDuration::fromSeconds(0.01) };
            if (juce::isPositiveAndBelow(trackIndex, tracks.size()))
                selection.trackIDs.add(tracks[trackIndex]->itemID);
            editHolder.setSelectionRange(std::move(selection));
        }
        return;
    }

    auto edgeAtPointer = DragMode::none;
    auto* hitClip = activeTool == ProjectTool::object
        ? findClipEdgeAt(event.getPosition(), edgeAtPointer) : nullptr;
    if (hitClip == nullptr)
        hitClip = findClipAt(event.getPosition());

    if (auto* clip = hitClip)
    {
        if (activeTool == ProjectTool::object)
            editHolder.clearSelectionRange();
        const auto clickTime = getTimeFromX(event.x - trackHeaderWidth);
        if (activeTool == ProjectTool::split)
        {
            editHolder.selectClip(clip->itemID);
            const auto snapped = resolveSnap(clickTime, SnapOperation::split, clip,
                                             false);
            const auto end = clip->getPosition().getEnd();
            const auto repeat = snapped.time - clip->getPosition().getStart();
            editHolder.splitSelectedClip(snapped.time);
            if (event.mods.isAltDown() && repeat > tracktion::TimeDuration())
                for (auto at = snapped.time + repeat; at < end; at = at + repeat)
                    editHolder.splitSelectedClip(at);
            activeSnapGuide.reset();
            return;
        }
        if (activeTool == ProjectTool::glue)
        {
            editHolder.selectClip(clip->itemID);
            editHolder.glueSelectedClips(event.mods.isAltDown());
            return;
        }
        if (activeTool == ProjectTool::erase)
        {
            editHolder.eraseClipAndFollowing(clip->itemID, event.mods.isAltDown());
            return;
        }
        if (activeTool == ProjectTool::mute)
        {
            if (!editHolder.isClipSelected(clip->itemID))
                editHolder.selectClip(clip->itemID);
            mutePaintState = !clip->isMuted();
            mutePaintVisited.clear();
            mutePaintVisited.insert(clip->itemID.getRawID());
            editHolder.beginClipEditGesture(mutePaintState ? "Paint clip mute" : "Paint clip unmute");
            editHolder.setSelectedClipsMuted(mutePaintState, false);
            dragMode = DragMode::mutePaint;
            return;
        }
        if (activeTool == ProjectTool::zoom)
        {
            setHorizontalZoom(pixelsPerSecond * (event.mods.isAltDown() ? 0.72 : 1.38));
            return;
        }
        if (activeTool == ProjectTool::play)
        {
            editHolder.startAudition({ clickTime, clip->getPosition().getEnd() });
            return;
        }
        if (activeTool == ProjectTool::colour)
        {
            editHolder.selectClip(clip->itemID,
                event.mods.isShiftDown() ? SelectionMode::toggle : SelectionMode::replace);
            editHolder.setSelectedClipsColour(editHolder.getTrackColour(clip->getTrack()->itemID));
            return;
        }

        const auto mode = event.mods.isShiftDown() ? SelectionMode::toggle
                                                   : SelectionMode::replace;
        if (mode == SelectionMode::extend && editHolder.isClipSelected(clip->itemID))
            editHolder.setSelectedClips(editHolder.getSelectedClipIDs(), clip->itemID);
        else if (mode != SelectionMode::replace || !editHolder.isClipSelected(clip->itemID))
            editHolder.selectClip(clip->itemID, mode);
        else
            editHolder.setSelectedClips(editHolder.getSelectedClipIDs(), clip->itemID);
        if (!editHolder.isClipSelected(clip->itemID))
            return;

        originalClipRange = clip->getPosition().time;
        dragAnchorTime = clickTime;
        auto tracks = editHolder.getAudioTracks();
        const int trackIndex = tracks.indexOf(dynamic_cast<te::AudioTrack*>(clip->getTrack()));
        const auto bounds = getClipBounds(*clip, trackIndex);
        const auto logicalBounds = getClipLogicalBounds(*clip, trackIndex);
        if (auto* audio = dynamic_cast<te::AudioClipBase*>(clip);
            audio != nullptr && logicalBounds.getWidth() >= minimumVisibleClipWidth)
        {
            originalFadeIn = audio->getFadeIn();
            originalFadeOut = audio->getFadeOut();
            const int fadeInX = bounds.getX() + juce::roundToInt(originalFadeIn.inSeconds() * pixelsPerSecond);
            const int fadeOutX = bounds.getRight() - juce::roundToInt(originalFadeOut.inSeconds() * pixelsPerSecond);
            const auto fadeInHandle = juce::Rectangle<int>(fadeInX - 5, bounds.getY(), 10, 10);
            const auto fadeOutHandle = juce::Rectangle<int>(fadeOutX - 5, bounds.getY(), 10, 10);
            if (fadeInHandle.contains(event.getPosition()))
                dragMode = DragMode::fadeIn;
            else if (fadeOutHandle.contains(event.getPosition()))
                dragMode = DragMode::fadeOut;
        }
        if (dragMode == DragMode::none)
            dragMode = edgeAtPointer != DragMode::none
                ? edgeAtPointer : getClipDragModeAt(*clip, event.getPosition());
        if (dragMode == DragMode::none)
            dragMode = DragMode::move;

        const auto gestureName = dragMode == DragMode::move ? "Move clip"
            : (dragMode == DragMode::fadeIn || dragMode == DragMode::fadeOut) ? "Set clip fades"
            : editHolder.getSelectedClipIDs().size() > 1 ? "Trim clips" : "Trim clip";
        if (dragMode == DragMode::move)
        {
            clipDragOrigins.clear();
            for (auto id : editHolder.getSelectedClipIDs())
                if (auto* selected = te::findClipForID(*edit, id))
                    if (auto* owner = dynamic_cast<te::AudioTrack*>(selected->getTrack()))
                        clipDragOrigins.push_back({ id, tracks.indexOf(owner), selected->getPosition().getStart() });
            clipDragDelta = {};
            clipDragTrackDelta = 0;
            clipDragValid = true;
            clipDragCopy = false;
            clipDragSharedCopy = false;
            clipDragActive = false;
        }
        else
        {
            editHolder.beginClipEditGesture(gestureName);
            if (dragMode == DragMode::trimStart || dragMode == DragMode::trimEnd)
            {
                clipTrimOrigins.clear();
                for (auto id : editHolder.getSelectedClipIDs())
                    if (auto* selected = te::findClipForID(*edit, id))
                        clipTrimOrigins.push_back({ id, selected->getPosition().time });
                trimPrimaryClipID = clip->itemID;
                const auto logicalEdgeX = dragMode == DragMode::trimStart
                    ? trackHeaderWidth + getXFromTime(originalClipRange.getStart())
                    : trackHeaderWidth + getXFromTime(originalClipRange.getEnd());
                trimPointerOffsetPixels = event.x - logicalEdgeX;
                hoveredTrimClipID = clip->itemID;
                hoveredTrimEdge = dragMode;
            }
        }
    }
    else
    {
        if (activeTool == ProjectTool::range)
        {
            const auto raw = getTimeFromX(event.x - trackHeaderWidth);
            rangeAnchor = resolveSnap(raw, SnapOperation::range, nullptr,
                                      false).time;
            rangeAnchorTrack = getTrackFromY(event.y - rulerHeight);
            dragMode = DragMode::range;
            const auto tracks = editHolder.getAudioTracks();
            SelectionRange selection;
            selection.time = { rangeAnchor, rangeAnchor + tracktion::TimeDuration::fromSeconds(0.01) };
            if (juce::isPositiveAndBelow(rangeAnchorTrack, tracks.size()))
                selection.trackIDs.add(tracks[rangeAnchorTrack]->itemID);
            editHolder.setSelectionRange(std::move(selection));
            return;
        }
        if (activeTool == ProjectTool::draw)
        {
            drawTrackIndex = getTrackFromY(event.y - rulerHeight);
            drawAnchor = resolveSnap(getTimeFromX(event.x - trackHeaderWidth),
                                     SnapOperation::draw, nullptr, false).time;
            dragMode = DragMode::drawPart;
            return;
        }
        if (activeTool == ProjectTool::zoom)
        {
            marqueeAnchor = event.getPosition();
            marqueeBounds = { marqueeAnchor.x, marqueeAnchor.y, 0, 0 };
            dragMode = DragMode::zoomMarquee;
            return;
        }
        marqueeAnchor = event.getPosition();
        marqueeBounds = { marqueeAnchor.x, marqueeAnchor.y, 0, 0 };
        marqueeBaseSelection = editHolder.getSelectedClipIDs();
        marqueeAdditive = event.mods.isShiftDown();
        dragMode = DragMode::marquee;
        editHolder.clearSelectionRange();
        if (!marqueeAdditive)
            editHolder.clearSelection();
    }
}

void TimelineComponent::mouseDrag(const juce::MouseEvent& event)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    if (trackDrag.trackID.isValid() && event.mods.isLeftButtonDown())
    {
        trackDrag.pointerY = event.y;
        if (!trackDrag.active
            && event.getPosition().getDistanceFrom(trackDrag.mouseDownPosition) >= trackDragThreshold)
        {
            trackDrag.active = true;
            setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        }

        if (trackDrag.active)
        {
            updateTrackDrag(event.y);
            repaint();
        }
        return;
    }

    if (event.mods.isLeftButtonDown() && dragMode != DragMode::none)
    {
        if (dragMode == DragMode::mutePaint)
        {
            if (auto* clip = findClipAt(event.getPosition()); clip != nullptr
                && mutePaintVisited.insert(clip->itemID.getRawID()).second)
            {
                editHolder.selectClip(clip->itemID);
                editHolder.setSelectedClipsMuted(mutePaintState, false);
            }
            return;
        }
        if (dragMode == DragMode::marquee || dragMode == DragMode::zoomMarquee)
        {
            marqueeBounds = juce::Rectangle<int>::leftTopRightBottom(
                juce::jmin(marqueeAnchor.x, event.x), juce::jmin(marqueeAnchor.y, event.y),
                juce::jmax(marqueeAnchor.x, event.x), juce::jmax(marqueeAnchor.y, event.y));
            if (dragMode == DragMode::marquee)
                updateMarqueeSelection();
            repaint();
            return;
        }
        const auto current = getTimeFromX(event.x - trackHeaderWidth);
        if (dragMode == DragMode::rulerSeek)
        {
            editHolder.setPosition(current);
            return;
        }
        if (dragMode == DragMode::range)
        {
            const auto snapped = resolveSnap(current, SnapOperation::range, nullptr,
                                             false);
            const auto start = juce::jmin(rangeAnchor, snapped.time);
            const auto end = juce::jmax(rangeAnchor, snapped.time);
            if (end > start)
            {
                SelectionRange selection;
                selection.time = { start, end };
                const auto tracks = editHolder.getAudioTracks();
                const int currentTrack = getTrackFromY(event.y - rulerHeight);
                const int first = juce::jlimit(0, tracks.size() - 1,
                                               juce::jmin(rangeAnchorTrack, currentTrack));
                const int last = juce::jlimit(0, tracks.size() - 1,
                                              juce::jmax(rangeAnchorTrack, currentTrack));
                for (int index = first; index <= last && juce::isPositiveAndBelow(index, tracks.size()); ++index)
                    selection.trackIDs.add(tracks[index]->itemID);
                editHolder.setSelectionRange(std::move(selection));
            }
            return;
        }
        if (dragMode == DragMode::rangeMove)
        {
            const auto snapped = resolveSnap(current, SnapOperation::range, nullptr, false,
                                             rangeMoveAnchor);
            auto newStart = rangeDragOriginal.time.getStart() + (snapped.time - rangeMoveAnchor);
            if (newStart < tracktion::TimePosition())
                newStart = {};
            const auto tracks = editHolder.getAudioTracks();
            const int trackDelta = getTrackFromY(event.y - rulerHeight) - rangeMoveAnchorTrack;
            juce::Array<te::EditItemID> targets;
            bool valid = true;
            for (auto sourceID : rangeDragOriginal.trackIDs)
            {
                int sourceIndex = -1;
                for (int index = 0; index < tracks.size(); ++index)
                    if (tracks[index]->itemID == sourceID) { sourceIndex = index; break; }
                const int targetIndex = sourceIndex + trackDelta;
                if (!juce::isPositiveAndBelow(targetIndex, tracks.size()))
                {
                    valid = false;
                    break;
                }
                targets.add(tracks[targetIndex]->itemID);
            }
            if (valid)
                editHolder.setSelectionRange({ rangeDragOriginal.time.movedToStartAt(newStart), targets });
            return;
        }
        if (dragMode == DragMode::drawPart)
        {
            activeSnapGuide = resolveSnap(current, SnapOperation::draw, nullptr, false).time;
            repaint();
            return;
        }
        const auto delta = current - dragAnchorTime;
        if (dragMode == DragMode::move)
        {
            juce::ignoreUnused(delta);
            updateClipDrag(event);
            repaint();
            return;
        }
        else if (dragMode == DragMode::trimStart || dragMode == DragMode::trimEnd)
            updateClipTrim(event);
        else if (auto* audio = dynamic_cast<te::AudioClipBase*>(editHolder.getSelectedClip()))
        {
            const auto length = originalClipRange.getLength();
            const auto snapped = resolveSnap(current, SnapOperation::fade, audio,
                                             event.mods.isAltDown());
            const auto fadeIn = dragMode == DragMode::fadeIn
                ? juce::jlimit(tracktion::TimeDuration(), length, snapped.time - originalClipRange.getStart())
                : originalFadeIn;
            const auto fadeOut = dragMode == DragMode::fadeOut
                ? juce::jlimit(tracktion::TimeDuration(), length, originalClipRange.getEnd() - snapped.time)
                : originalFadeOut;
            editHolder.setSelectedClipFades(fadeIn, fadeOut, false);
        }
    }
}

void TimelineComponent::mouseUp(const juce::MouseEvent& event)
{
    if (trackDrag.trackID.isValid())
    {
        const bool shouldCommit = trackDrag.active;
        if (shouldCommit)
            updateTrackDrag(event.y);
        const int insertionSlot = trackDrag.insertionSlot;
        clearTrackDrag();

        if (shouldCommit && insertionSlot >= 0)
        {
            const auto tracks = editHolder.getAudioTracks();
            int selectedBeforeSlot = 0;
            for (int index = 0; index < insertionSlot && index < tracks.size(); ++index)
                if (editHolder.getSelectedTrackIDs().contains(tracks[index]->itemID))
                    ++selectedBeforeSlot;
            editHolder.reorderTracks(editHolder.getSelectedTrackIDs(), insertionSlot - selectedBeforeSlot);
        }
        return;
    }

    if (dragMode == DragMode::rangeMove)
    {
        const auto preview = editHolder.getSelectionRange();
        editHolder.setSelectionRange(rangeDragOriginal);
        if (event.getDistanceFromDragStart() >= trackDragThreshold)
            editHolder.moveSelectionRange(preview.time.getStart(), preview.trackIDs,
                                          event.mods.isAltDown());
    }
    else if (dragMode == DragMode::drawPart)
    {
        const auto end = resolveSnap(getTimeFromX(event.x - trackHeaderWidth),
                                     SnapOperation::draw, nullptr, false).time;
        tryCreatePartAt({ event.x, rulerHeight + static_cast<int>(
            drawTrackIndex * pixelsPerTrack - verticalOffsetPixels) + 2 }, end);
    }
    else if (dragMode == DragMode::zoomMarquee)
    {
        if (marqueeBounds.getWidth() >= 8)
        {
            const auto start = getTimeFromX(marqueeBounds.getX() - trackHeaderWidth);
            const auto end = getTimeFromX(marqueeBounds.getRight() - trackHeaderWidth);
            if (end > start)
            {
                horizontalOffsetSeconds = start.inSeconds();
                pixelsPerSecond = juce::jlimit(20.0, 1000.0,
                    static_cast<double>(getWidth() - trackHeaderWidth) / (end - start).inSeconds());
            }
        }
        else
            setHorizontalZoom(pixelsPerSecond * (event.mods.isAltDown() ? 0.72 : 1.38));
    }
    else if (dragMode == DragMode::move && clipDragActive && !clipDragOrigins.empty())
    {
        if (clipDragValid)
        {
            const auto tracks = editHolder.getAudioTracks();
            std::vector<ClipPlacement> placements;
            for (const auto& origin : clipDragOrigins)
            {
                const int targetIndex = origin.trackIndex + clipDragTrackDelta;
                if (juce::isPositiveAndBelow(targetIndex, tracks.size()))
                    placements.push_back({ origin.clipID, tracks[targetIndex]->itemID,
                                           origin.start + clipDragDelta });
            }
            if (placements.size() == clipDragOrigins.size())
                editHolder.placeSelectedClips(placements, clipDragCopy, true, clipDragSharedCopy);
        }
        clipDragOrigins.clear();
    }

    clipDragOrigins.clear();
    clipDragActive = false;
    clearClipTrimState();
    mutePaintVisited.clear();
    dragMode = DragMode::none;
    marqueeBounds = {};
    activeSnapGuide.reset();
    repaint();
}

void TimelineComponent::mouseMove(const juce::MouseEvent& event)
{
    updateClipEdgeHover(event.getPosition());
}

void TimelineComponent::mouseExit(const juce::MouseEvent&)
{
    if (dragMode == DragMode::none)
    {
        hoveredTrimClipID = {};
        hoveredTrimEdge = DragMode::none;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        repaint();
    }
}

TimelineComponent::DragMode TimelineComponent::getClipDragModeAt(
    const te::Clip& clip, juce::Point<int> point) const
{
    const auto tracks = editHolder.getAudioTracks();
    const auto trackIndex = tracks.indexOf(dynamic_cast<te::AudioTrack*>(clip.getTrack()));
    if (!juce::isPositiveAndBelow(trackIndex, tracks.size()))
        return DragMode::none;

    const auto bounds = getClipBounds(clip, trackIndex);
    constexpr int outsideHandleMargin = clipTrimHandleWidth / 2;
    if (!bounds.expanded(outsideHandleMargin, 0).contains(point))
        return DragMode::none;

    const auto logicalBounds = getClipLogicalBounds(clip, trackIndex);
    if (auto* audio = dynamic_cast<const te::AudioClipBase*>(&clip);
        audio != nullptr && logicalBounds.getWidth() >= minimumVisibleClipWidth)
    {
        const int fadeInX = bounds.getX()
            + juce::roundToInt(audio->getFadeIn().inSeconds() * pixelsPerSecond);
        const int fadeOutX = bounds.getRight()
            - juce::roundToInt(audio->getFadeOut().inSeconds() * pixelsPerSecond);
        const auto fadeInHandle = juce::Rectangle<int>(fadeInX - 5, bounds.getY(), 10, 10);
        const auto fadeOutHandle = juce::Rectangle<int>(fadeOutX - 5, bounds.getY(), 10, 10);
        if (fadeInHandle.contains(point) || fadeOutHandle.contains(point))
            return DragMode::none;
    }

    const auto distanceFromStart = std::abs(point.x - bounds.getX());
    const auto distanceFromEnd = std::abs(point.x - bounds.getRight());
    if (distanceFromStart <= clipTrimHandleWidth && distanceFromStart <= distanceFromEnd)
        return DragMode::trimStart;
    if (distanceFromEnd <= clipTrimHandleWidth)
        return DragMode::trimEnd;
    return DragMode::none;
}

void TimelineComponent::updateClipEdgeHover(juce::Point<int> point)
{
    if (dragMode != DragMode::none)
        return;

    te::EditItemID clipID;
    auto edge = DragMode::none;
    if (activeTool == ProjectTool::object)
        if (auto* clip = findClipEdgeAt(point, edge))
        {
            if (edge != DragMode::none)
                clipID = clip->itemID;
        }

    if (clipID == hoveredTrimClipID && edge == hoveredTrimEdge)
        return;

    hoveredTrimClipID = clipID;
    hoveredTrimEdge = edge;
    setMouseCursor(edge == DragMode::trimStart || edge == DragMode::trimEnd
        ? juce::MouseCursor::LeftRightResizeCursor
        : juce::MouseCursor::NormalCursor);
    repaint();
}

void TimelineComponent::clearClipTrimState()
{
    clipTrimOrigins.clear();
    trimPrimaryClipID = {};
    trimPointerOffsetPixels = 0;
    hoveredTrimClipID = {};
    hoveredTrimEdge = DragMode::none;
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void TimelineComponent::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (event.y <= rulerHeight)
        return;
    if (event.x <= trackHeaderWidth)
    {
        const auto tracks = editHolder.getAudioTracks();
        const int trackIndex = getTrackFromY(event.y - rulerHeight);
        if (juce::isPositiveAndBelow(trackIndex, tracks.size())
            && getTrackNameBounds(trackIndex).contains(event.getPosition()))
            renameTrack(tracks[trackIndex]->itemID);
        return;
    }
    if (auto* clip = findClipAt(event.getPosition()))
    {
        if (editHolder.isClipSelected(clip->itemID))
            editHolder.setSelectedClips(editHolder.getSelectedClipIDs(), clip->itemID);
        else
            editHolder.selectClip(clip->itemID);
        if (onOpenEditor)
            onOpenEditor();
        return;
    }
    if (activeTool == ProjectTool::object || activeTool == ProjectTool::draw)
        tryCreatePartAt(event.getPosition());
}

void TimelineComponent::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if (event.mods.isCommandDown() || event.mods.isCtrlDown())
    {
        const double anchorBefore = getTimeFromX(event.x - trackHeaderWidth).inSeconds();
        const double factor = wheel.deltaY > 0.0f ? 1.16 : 1.0 / 1.16;
        pixelsPerSecond = juce::jlimit(20.0, 1000.0, pixelsPerSecond * factor);
        horizontalOffsetSeconds = juce::jmax(0.0,
            anchorBefore - static_cast<double>(event.x - trackHeaderWidth) / pixelsPerSecond);
    }
    else if (event.mods.isCommandDown() && event.mods.isShiftDown())
    {
        pixelsPerTrack = juce::jlimit(36.0, 140.0, pixelsPerTrack * (wheel.deltaY > 0.0f ? 1.1 : 1.0 / 1.1));
        layoutTrackHeaders();
    }
    else if (event.mods.isShiftDown() || std::abs(wheel.deltaX) > std::abs(wheel.deltaY))
    {
        const auto delta = std::abs(wheel.deltaX) > 0.001f ? wheel.deltaX : wheel.deltaY;
        horizontalOffsetSeconds = juce::jmax(0.0, horizontalOffsetSeconds - delta * 5.0);
    }
    else
    {
        verticalOffsetPixels = juce::jlimit(0.0, getMaxVerticalOffset(),
                                            verticalOffsetPixels - wheel.deltaY * 240.0);
    }
    verticalOffsetPixels = juce::jlimit(0.0, getMaxVerticalOffset(), verticalOffsetPixels);
    layoutTrackHeaders();
    repaint();
}

bool TimelineComponent::keyPressed(const juce::KeyPress& key)
{
    if ((trackDrag.trackID.isValid() || dragMode != DragMode::none)
        && key == juce::KeyPress::escapeKey)
    {
        if (dragMode == DragMode::trimStart || dragMode == DragMode::trimEnd)
            editHolder.cancelClipEditGesture();
        clearTrackDrag();
        clipDragOrigins.clear();
        clipDragActive = false;
        clearClipTrimState();
        mutePaintVisited.clear();
        marqueeBounds = {};
        dragMode = DragMode::none;
        repaint();
        return true;
    }
    // Editing shortcuts intentionally bubble to MainComponent's ApplicationCommandManager.
    return false;
}

bool TimelineComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& path : files)
    {
        const auto extension = juce::File(path).getFileExtension().toLowerCase();
        if (extension == ".wav" || extension == ".flac" || extension == ".ogg" || extension == ".mp3"
            || extension == ".mid" || extension == ".midi")
            return true;
    }
    return false;
}

void TimelineComponent::filesDropped(const juce::StringArray& files, int x, int y)
{
    if (x <= trackHeaderWidth || y <= rulerHeight)
        return;
    const int trackIndex = getTrackFromY(y - rulerHeight);
    const auto tracks = editHolder.getAudioTracks();
    if (!juce::isPositiveAndBelow(trackIndex, tracks.size()))
        return;

    bool containsMidi = false;
    for (const auto& path : files)
    {
        const auto extension = juce::File(path).getFileExtension().toLowerCase();
        const bool isMidi = extension == ".mid" || extension == ".midi";
        const bool isAudio = extension == ".wav" || extension == ".flac" || extension == ".ogg"
            || extension == ".mp3";
        if ((!isMidi && !isAudio)
            || !editHolder.canPlaceClipKindOnTrack(isMidi ? ClipKind::midiPart : ClipKind::audioEvent,
                                                    tracks[trackIndex]->itemID))
            return; // Reject the whole drop before creating any clip.
        containsMidi = containsMidi || isMidi;
    }

    if (containsMidi)
        editHolder.selectTrack(tracks[trackIndex]->itemID);
    const auto rawPosition = getTimeFromX(x - trackHeaderWidth);
    auto position = resolveSnap(rawPosition, SnapOperation::drop, nullptr, false).time;
    for (const auto& path : files)
    {
        const juce::File file(path);
        const auto extension = file.getFileExtension().toLowerCase();
        auto* clip = extension == ".mid" || extension == ".midi"
            ? static_cast<te::Clip*>(editHolder.importMidiFile(file, position))
            : static_cast<te::Clip*>(editHolder.importAudioFile(file, trackIndex, position));
        if (clip != nullptr)
            position = clip->getPosition().getEnd();
    }
    activeSnapGuide.reset();
    repaint();
}

void TimelineComponent::timerCallback()
{
    if (invalidDrawTrack.has_value()
        && juce::Time::currentTimeMillis() >= invalidDrawFeedbackExpires)
    {
        invalidDrawTrack.reset();
        repaint();
    }

    if (trackDrag.active)
    {
        const int top = rulerHeight;
        const int bottom = getHeight();
        double scrollDelta = 0.0;

        if (trackDrag.pointerY < top + trackDragEdgeZone)
        {
            const auto strength = juce::jlimit(0.0, 1.0,
                static_cast<double>(top + trackDragEdgeZone - trackDrag.pointerY) / trackDragEdgeZone);
            scrollDelta = -maxTrackDragScrollPerTick * strength;
        }
        else if (trackDrag.pointerY > bottom - trackDragEdgeZone)
        {
            const auto strength = juce::jlimit(0.0, 1.0,
                static_cast<double>(trackDrag.pointerY - (bottom - trackDragEdgeZone)) / trackDragEdgeZone);
            scrollDelta = maxTrackDragScrollPerTick * strength;
        }

        if (scrollDelta != 0.0)
        {
            const auto previousOffset = verticalOffsetPixels;
            verticalOffsetPixels = juce::jlimit(0.0, getMaxVerticalOffset(),
                                                verticalOffsetPixels + scrollDelta);
            layoutTrackHeaders();
            if (std::abs(verticalOffsetPixels - previousOffset) > 0.001)
                updateTrackDrag(trackDrag.pointerY);
        }
        repaint();
    }
    else if (editHolder.isPlaying())
        repaint();
}

void TimelineComponent::setHorizontalZoom(double ppSecond)
{
    pixelsPerSecond = ppSecond;
    repaint();
}

void TimelineComponent::setVerticalZoom(double ppTrack)
{
    pixelsPerTrack = juce::jlimit(36.0, 140.0, ppTrack);
    verticalOffsetPixels = juce::jlimit(0.0, getMaxVerticalOffset(), verticalOffsetPixels);
    layoutTrackHeaders();
    repaint();
}

void TimelineComponent::setTrackHeaderWidth(int width)
{
    const int clampedWidth = juce::jlimit(minTrackHeaderWidth, maxTrackHeaderWidth, width);
    if (trackHeaderWidth == clampedWidth)
        return;

    trackHeaderWidth = clampedWidth;
    resized();
    repaint();
}

tracktion::TimePosition TimelineComponent::getTimeFromX(int x) const
{
    auto seconds = juce::jmax(0.0, horizontalOffsetSeconds + static_cast<double>(x) / pixelsPerSecond);
    return tracktion::TimePosition::fromSeconds(seconds);
}

double TimelineComponent::getMusicalGridStepBeats(tracktion::TimePosition reference,
                                                   bool forDrawing) const
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return 1.0;
    const auto& settings = editHolder.getTimelineSettings();
    const auto& signature = edit->tempoSequence.getTimeSigAt(reference);
    const double numerator = juce::jmax(1, signature.numerator.get());
    const double denominator = juce::jmax(1, signature.denominator.get());
    const auto noteStep = [denominator](double noteDenominator)
    {
        return denominator / noteDenominator;
    };

    double step = 1.0;
    switch (settings.musicalGrid)
    {
        case MusicalGrid::bar:          step = numerator; break;
        case MusicalGrid::beat:         step = 1.0; break;
        case MusicalGrid::halfNote:     step = noteStep(2.0); break;
        case MusicalGrid::quarterNote:  step = noteStep(4.0); break;
        case MusicalGrid::eighthNote:   step = noteStep(8.0); break;
        case MusicalGrid::sixteenthNote:step = noteStep(16.0); break;
        case MusicalGrid::adaptToZoom:
        {
            std::array<double, 6> candidates {
                noteStep(16.0), noteStep(8.0), noteStep(4.0), noteStep(2.0), 1.0, numerator
            };
            std::sort(candidates.begin(), candidates.end());
            const auto referenceBeat = edit->tempoSequence.toBeats(reference);
            step = candidates.back();
            double previous = -1.0;
            for (const auto candidate : candidates)
            {
                if (std::abs(candidate - previous) < 1.0e-9)
                    continue;
                previous = candidate;
                const auto next = edit->tempoSequence.toTime(
                    tracktion::BeatPosition::fromBeats(referenceBeat.inBeats() + candidate));
                const auto spacing = std::abs((next - reference).inSeconds()) * pixelsPerSecond;
                if (spacing >= 14.0)
                {
                    step = candidate;
                    break;
                }
            }
            break;
        }
    }

    if (forDrawing)
    {
        const auto referenceBeat = edit->tempoSequence.toBeats(reference);
        for (int attempts = 0; attempts < 8; ++attempts)
        {
            const auto next = edit->tempoSequence.toTime(
                tracktion::BeatPosition::fromBeats(referenceBeat.inBeats() + step));
            if (std::abs((next - reference).inSeconds()) * pixelsPerSecond >= 5.0)
                break;
            step *= 2.0;
        }
    }
    return juce::jmax(1.0 / 64.0, step);
}

double TimelineComponent::getTimeGridStepSeconds(bool forDrawing) const
{
    const auto& settings = editHolder.getTimelineSettings();
    double step = 1.0;
    switch (settings.timeGrid)
    {
        case TimeGrid::oneSecond:         step = 1.0; break;
        case TimeGrid::fiveHundredMs:     step = 0.5; break;
        case TimeGrid::twoHundredFiftyMs: step = 0.25; break;
        case TimeGrid::oneHundredMs:      step = 0.1; break;
        case TimeGrid::fiftyMs:           step = 0.05; break;
        case TimeGrid::tenMs:             step = 0.01; break;
        case TimeGrid::adaptToZoom:
        {
            const std::array<double, 10> candidates { 0.01, 0.02, 0.05, 0.1, 0.25,
                                                       0.5, 1.0, 2.0, 5.0, 10.0 };
            step = candidates.back();
            for (const auto candidate : candidates)
                if (candidate * pixelsPerSecond >= 14.0)
                {
                    step = candidate;
                    break;
                }
            break;
        }
    }
    if (forDrawing)
        while (step * pixelsPerSecond < 5.0)
            step *= 2.0;
    return step;
}

tracktion::TimeDuration TimelineComponent::getClipTrimMinimumLength(
    const ClipTrimOrigin& origin, DragMode edge, bool bypassSnap) const
{
    const auto physicalMinimum = editHolder.getMinimumClipLength();
    const auto& settings = editHolder.getTimelineSettings();
    auto* edit = editHolder.getEdit();
    if (edit == nullptr || !settings.snapEnabled || bypassSnap)
        return physicalMinimum;

    if (settings.timeFormat == TimelineTimeFormat::minutesSeconds)
        return tracktion::TimeDuration::fromSeconds(
            juce::jmax(physicalMinimum.inSeconds(), getTimeGridStepSeconds(false)));

    const auto fixedEdge = edge == DragMode::trimStart
        ? origin.range.getEnd() : origin.range.getStart();
    const auto stepBeats = getMusicalGridStepBeats(fixedEdge, false);
    const auto fixedBeat = edit->tempoSequence.toBeats(fixedEdge).inBeats();
    const auto stepDirection = edge == DragMode::trimStart && fixedBeat >= stepBeats ? -1.0 : 1.0;
    const auto otherBeat = fixedBeat + stepDirection * stepBeats;
    const auto otherEdge = edit->tempoSequence.toTime(
        tracktion::BeatPosition::fromBeats(otherBeat));
    const auto gridLength = std::abs((otherEdge - fixedEdge).inSeconds());
    return tracktion::TimeDuration::fromSeconds(
        juce::jmax(physicalMinimum.inSeconds(), gridLength));
}

tracktion::TimePosition TimelineComponent::snapToGrid(
    tracktion::TimePosition raw,
    std::optional<tracktion::TimePosition> relativeOrigin) const
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return raw;
    const auto& settings = editHolder.getTimelineSettings();

    if (settings.timeFormat == TimelineTimeFormat::minutesSeconds)
    {
        const auto step = getTimeGridStepSeconds(false);
        const auto origin = relativeOrigin.has_value() ? relativeOrigin->inSeconds() : 0.0;
        const auto snapped = relativeOrigin.has_value()
            ? origin + std::round((raw.inSeconds() - origin) / step) * step
            : std::round(raw.inSeconds() / step) * step;
        return tracktion::TimePosition::fromSeconds(juce::jmax(0.0, snapped));
    }

    if (settings.musicalGrid == MusicalGrid::bar)
    {
        const auto barsBeats = edit->tempoSequence.toBarsAndBeats(raw);
        if (relativeOrigin.has_value())
        {
            const auto origin = edit->tempoSequence.toBarsAndBeats(*relativeOrigin);
            const auto barDelta = juce::roundToInt(barsBeats.getTotalBars() - origin.getTotalBars());
            auto target = origin;
            target.bars += barDelta;
            return tracktion::TimePosition::fromSeconds(
                juce::jmax(0.0, edit->tempoSequence.toTime(target).inSeconds()));
        }

        tracktion::tempo::BarsAndBeats current;
        current.bars = barsBeats.bars;
        tracktion::tempo::BarsAndBeats next;
        next.bars = barsBeats.bars + 1;
        const auto currentTime = edit->tempoSequence.toTime(current);
        const auto nextTime = edit->tempoSequence.toTime(next);
        return std::abs((raw - currentTime).inSeconds()) <= std::abs((nextTime - raw).inSeconds())
            ? currentTime : nextTime;
    }

    const auto step = getMusicalGridStepBeats(raw, false);
    const auto rawBeat = edit->tempoSequence.toBeats(raw).inBeats();
    double snappedBeat = std::round(rawBeat / step) * step;
    if (relativeOrigin.has_value())
    {
        const auto originBeat = edit->tempoSequence.toBeats(*relativeOrigin).inBeats();
        snappedBeat = originBeat + std::round((rawBeat - originBeat) / step) * step;
    }
    return edit->tempoSequence.toTime(
        tracktion::BeatPosition::fromBeats(juce::jmax(0.0, snappedBeat)));
}

TimelineComponent::SnapResult TimelineComponent::resolveSnap(
    tracktion::TimePosition raw, SnapOperation operation, const te::Clip* sourceClip,
    bool bypass, std::optional<tracktion::TimePosition> relativeOrigin)
{
    activeSnapGuide.reset();
    const auto& settings = editHolder.getTimelineSettings();
    if (!settings.snapEnabled || bypass || settings.snapType == TimelineSnapType::shuffle)
        return { raw, SnapSource::none };

    struct Candidate
    {
        tracktion::TimePosition time;
        SnapSource source;
        double distance;
        int priority;
    };
    std::vector<Candidate> candidates;
    const auto addCandidate = [&candidates, raw](tracktion::TimePosition time,
                                                  SnapSource source, int priority)
    {
        candidates.push_back({ time, source, std::abs((time - raw).inSeconds()), priority });
    };

    if (snapTypeUsesGrid(settings.snapType))
    {
        const bool relative = settings.snapType == TimelineSnapType::gridRelative
                           && operation == SnapOperation::move;
        addCandidate(snapToGrid(raw, relative ? relativeOrigin : std::nullopt),
                     SnapSource::grid, 2);
    }

    const auto magneticDistance = snapMagnetRadiusPixels / pixelsPerSecond;
    if (snapTypeUsesEvents(settings.snapType))
        for (auto* track : editHolder.getAudioTracks())
            for (auto* clip : track->getClips())
            {
                if (clip == sourceClip
                    || (operation == SnapOperation::trim && editHolder.isClipSelected(clip->itemID)))
                    continue;
                const std::array targets { clip->getPosition().getStart(), clip->getPosition().getEnd() };
                for (const auto target : targets)
                    if (std::abs((target - raw).inSeconds()) <= magneticDistance)
                        addCandidate(target, SnapSource::events, 0);
            }

    if (snapTypeUsesCursor(settings.snapType))
    {
        const auto cursor = editHolder.getPosition();
        if (std::abs((cursor - raw).inSeconds()) <= magneticDistance)
            addCandidate(cursor, SnapSource::cursor, 1);
    }

    if (candidates.empty())
        return { raw, SnapSource::none };
    const auto best = std::min_element(candidates.begin(), candidates.end(), [](const auto& left, const auto& right)
    {
        if (std::abs(left.distance - right.distance) < 1.0e-9)
            return left.priority < right.priority;
        return left.distance < right.distance;
    });
    if (best->source == SnapSource::events || best->source == SnapSource::cursor)
        activeSnapGuide = best->time;
    return { best->time, best->source };
}

std::vector<TimelineComponent::GridLine> TimelineComponent::buildGridLines() const
{
    std::vector<GridLine> lines;
    auto* edit = editHolder.getEdit();
    if (edit == nullptr || getWidth() <= trackHeaderWidth)
        return lines;
    const auto startTime = getTimeFromX(0);
    const auto endTime = getTimeFromX(getWidth() - trackHeaderWidth);
    const auto& settings = editHolder.getTimelineSettings();

    if (settings.timeFormat == TimelineTimeFormat::minutesSeconds)
    {
        const auto step = getTimeGridStepSeconds(true);
        auto labelInterval = step;
        while (labelInterval * pixelsPerSecond < 70.0)
            labelInterval *= 2.0;
        const auto start = std::floor(startTime.inSeconds() / step) * step;
        int count = 0;
        for (auto seconds = start; seconds <= endTime.inSeconds() + step && count < 20000;
             seconds += step, ++count)
        {
            const auto majorIndex = std::round(seconds / labelInterval);
            const bool major = std::abs(seconds - majorIndex * labelInterval) < step * 0.05;
            const bool wholeSecond = std::abs(seconds - std::round(seconds)) < step * 0.05;
            juce::String label;
            if (major)
            {
                const int minutes = static_cast<int>(seconds / 60.0);
                const auto remainder = std::fmod(juce::jmax(0.0, seconds), 60.0);
                label = juce::String(minutes) + ":" + juce::String(remainder, labelInterval < 1.0 ? 2 : 1).paddedLeft('0', 4);
            }
            lines.push_back({ tracktion::TimePosition::fromSeconds(juce::jmax(0.0, seconds)),
                              major ? 2 : wholeSecond ? 1 : 0, label });
        }
        return lines;
    }

    const auto reference = getTimeFromX((getWidth() - trackHeaderWidth) / 2);
    const auto step = getMusicalGridStepBeats(reference, true);
    const auto startBeatValue = edit->tempoSequence.toBeats(startTime).inBeats();
    const auto endBeatValue = edit->tempoSequence.toBeats(endTime).inBeats();
    const auto first = std::floor(startBeatValue / step) * step;
    int count = 0;
    for (auto beat = first; beat <= endBeatValue + step && count < 20000; beat += step, ++count)
    {
        const auto time = edit->tempoSequence.toTime(tracktion::BeatPosition::fromBeats(juce::jmax(0.0, beat)));
        const auto barsBeats = edit->tempoSequence.toBarsAndBeats(time);
        const auto fractional = std::abs(barsBeats.getFractionalBeats().inBeats());
        const bool isBeat = fractional < 1.0e-5 || std::abs(fractional - 1.0) < 1.0e-5;
        const bool isBar = isBeat && barsBeats.getWholeBeats() == 0;
        lines.push_back({ time, isBar ? 2 : isBeat ? 1 : 0,
                          isBar ? juce::String(barsBeats.bars + 1) : juce::String() });
    }
    return lines;
}

juce::Rectangle<int> TimelineComponent::getClipLogicalBounds(const te::Clip& clip,
                                                              int trackIndex) const
{
    const auto x1 = trackHeaderWidth + getXFromTime(clip.getPosition().getStart());
    const auto x2 = trackHeaderWidth + getXFromTime(clip.getPosition().getEnd());
    const auto y = rulerHeight + static_cast<int>(trackIndex * pixelsPerTrack - verticalOffsetPixels);
    return { x1, y, juce::jmax(0, x2 - x1), static_cast<int>(pixelsPerTrack) };
}

juce::Rectangle<int> TimelineComponent::getClipBounds(const te::Clip& clip, int trackIndex) const
{
    auto bounds = getClipLogicalBounds(clip, trackIndex);
    bounds.setWidth(juce::jmax(minimumVisibleClipWidth, bounds.getWidth()));
    return bounds;
}

te::Clip* TimelineComponent::findClipAt(juce::Point<int> point) const
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr || point.x < trackHeaderWidth || point.y < rulerHeight)
        return nullptr;
    auto tracks = editHolder.getAudioTracks();
    const int trackIndex = getTrackFromY(point.y - rulerHeight);
    if (!juce::isPositiveAndBelow(trackIndex, tracks.size()))
        return nullptr;
    for (auto* clip : tracks[trackIndex]->getClips())
        if (getClipBounds(*clip, trackIndex).contains(point))
            return clip;
    return nullptr;
}

te::Clip* TimelineComponent::findClipEdgeAt(juce::Point<int> point, DragMode& edge) const
{
    edge = DragMode::none;
    auto* edit = editHolder.getEdit();
    if (edit == nullptr || point.x < trackHeaderWidth - clipTrimHandleWidth
        || point.y < rulerHeight)
        return nullptr;

    const auto tracks = editHolder.getAudioTracks();
    const int trackIndex = getTrackFromY(point.y - rulerHeight);
    if (!juce::isPositiveAndBelow(trackIndex, tracks.size()))
        return nullptr;

    te::Clip* bestClip = nullptr;
    auto bestEdge = DragMode::none;
    int bestPriority = std::numeric_limits<int>::max();
    int bestDistance = std::numeric_limits<int>::max();
    for (auto* clip : tracks[trackIndex]->getClips())
    {
        const auto candidateEdge = getClipDragModeAt(*clip, point);
        if (candidateEdge == DragMode::none)
            continue;

        const auto bounds = getClipBounds(*clip, trackIndex);
        const int distance = candidateEdge == DragMode::trimStart
            ? std::abs(point.x - bounds.getX()) : std::abs(point.x - bounds.getRight());
        const int priority = clip->itemID == hoveredTrimClipID ? 0
            : clip->itemID == editHolder.getSelectedClipID() ? 1
            : editHolder.isClipSelected(clip->itemID) ? 2 : 3;
        if (priority < bestPriority || (priority == bestPriority && distance < bestDistance))
        {
            bestClip = clip;
            bestEdge = candidateEdge;
            bestPriority = priority;
            bestDistance = distance;
        }
    }

    edge = bestEdge;
    return bestClip;
}

int TimelineComponent::getXFromTime(tracktion::TimePosition time) const
{
    return static_cast<int>((time.inSeconds() - horizontalOffsetSeconds) * pixelsPerSecond);
}

int TimelineComponent::getTrackFromY(int y) const
{
    return static_cast<int>((y + verticalOffsetPixels) / pixelsPerTrack);
}

double TimelineComponent::getMaxVerticalOffset() const
{
    auto* edit = editHolder.getEdit();
    const int trackCount = edit != nullptr ? editHolder.getAudioTracks().size() : 0;
    const double viewportHeight = static_cast<double>(juce::jmax(0, getHeight() - rulerHeight));
    return juce::jmax(0.0, trackCount * pixelsPerTrack - viewportHeight);
}

juce::Rectangle<int> TimelineComponent::getTrackHeaderBounds(int trackIndex) const
{
    return { 0,
             rulerHeight + static_cast<int>(trackIndex * pixelsPerTrack - verticalOffsetPixels),
             trackHeaderWidth,
             static_cast<int>(pixelsPerTrack) };
}

juce::Rectangle<int> TimelineComponent::getTrackNameBounds(int trackIndex) const
{
    auto bounds = getTrackHeaderBounds(trackIndex).reduced(10, 3);
    return bounds.removeFromTop(24);
}

juce::Rectangle<int> TimelineComponent::getTrackControlsBounds(int trackIndex) const
{
    return TrackComponent::getControlsBounds(getTrackHeaderBounds(trackIndex)).translated(-14, 0);
}

juce::Rectangle<int> TimelineComponent::getToolButtonBounds(int toolIndex) const
{
    constexpr int width = 54;
    return { 6 + toolIndex * width, 4, width - 3, 24 };
}

int TimelineComponent::getTrackInsertionSlot(int y, int trackCount) const
{
    const double contentY = y - rulerHeight + verticalOffsetPixels;
    const int slot = static_cast<int>(std::floor(contentY / pixelsPerTrack + 0.5));
    return juce::jlimit(0, trackCount, slot);
}

void TimelineComponent::updateTrackDrag(int pointerY)
{
    trackDrag.pointerY = pointerY;
    if (editHolder.getEdit() != nullptr)
        trackDrag.insertionSlot = getTrackInsertionSlot(pointerY, editHolder.getAudioTracks().size());
}

void TimelineComponent::clearTrackDrag()
{
    const bool needsRepaint = trackDrag.trackID.isValid();
    trackDrag = {};
    setMouseCursor(juce::MouseCursor::NormalCursor);
    if (needsRepaint)
        repaint();
}

void TimelineComponent::rebuildTrackHeaders()
{
    for (auto& header : trackHeaders)
        removeChildComponent(header.get());
    trackHeaders.clear();
    const auto tracks = editHolder.getAudioTracks();
    trackHeaders.reserve(static_cast<size_t>(tracks.size()));
    for (int index = 0; index < tracks.size(); ++index)
    {
        auto header = std::make_unique<TrackComponent>(editHolder, tracks[index]->itemID, index);
        addAndMakeVisible(*header);
        trackHeaders.push_back(std::move(header));
    }
    layoutTrackHeaders();
}

void TimelineComponent::layoutTrackHeaders()
{
    for (int index = 0; index < static_cast<int>(trackHeaders.size()); ++index)
    {
        auto bounds = getTrackHeaderBounds(index);
        trackHeaders[static_cast<size_t>(index)]->setTrackIndex(index);
        trackHeaders[static_cast<size_t>(index)]->setBounds(bounds);
        trackHeaders[static_cast<size_t>(index)]->setVisible(bounds.getBottom() > rulerHeight
                                                             && bounds.getY() < getHeight());
    }
    trackHeaderResizeBar.toFront(false);
}

void TimelineComponent::updateClipDrag(const juce::MouseEvent& event)
{
    if (!clipDragActive && event.getDistanceFromDragStart() < trackDragThreshold)
        return;
    clipDragActive = true;

    auto* edit = editHolder.getEdit();
    auto* primary = editHolder.getSelectedClip();
    if (edit == nullptr || primary == nullptr || clipDragOrigins.empty())
        return;
    const auto primaryOrigin = std::find_if(clipDragOrigins.begin(), clipDragOrigins.end(),
        [primary](const auto& origin) { return origin.clipID == primary->itemID; });
    if (primaryOrigin == clipDragOrigins.end())
        return;

    const auto rawStart = primaryOrigin->start
        + (getTimeFromX(event.x - trackHeaderWidth) - dragAnchorTime);
    const auto snapped = resolveSnap(rawStart, SnapOperation::move, primary,
                                     false, primaryOrigin->start);
    clipDragDelta = snapped.time - primaryOrigin->start;
    clipDragTrackDelta = getTrackFromY(event.y - rulerHeight) - primaryOrigin->trackIndex;
    clipDragCopy = event.mods.isAltDown();
    clipDragSharedCopy = clipDragCopy && event.mods.isShiftDown();
    if (event.mods.isCommandDown() || event.mods.isCtrlDown())
    {
        const auto deltaPixels = event.getOffsetFromDragStart();
        if (std::abs(deltaPixels.x) >= std::abs(deltaPixels.y))
            clipDragTrackDelta = 0;
        else
            clipDragDelta = {};
    }
    clipDragValid = true;
    const auto tracks = editHolder.getAudioTracks();
    for (const auto& origin : clipDragOrigins)
    {
        const int targetIndex = origin.trackIndex + clipDragTrackDelta;
        auto* clip = te::findClipForID(*edit, origin.clipID);
        const bool remainsOnLegacyTrack = !clipDragCopy && targetIndex == origin.trackIndex;
        if (clip == nullptr || origin.start + clipDragDelta < tracktion::TimePosition()
            || !juce::isPositiveAndBelow(targetIndex, tracks.size())
            || (!remainsOnLegacyTrack
                && !editHolder.canPlaceClipOnTrack(*clip, tracks[targetIndex]->itemID)))
        {
            clipDragValid = false;
            break;
        }
    }
}

void TimelineComponent::updateMarqueeSelection()
{
    juce::Array<te::EditItemID> selected = marqueeAdditive ? marqueeBaseSelection
                                                           : juce::Array<te::EditItemID>{};
    const auto tracks = editHolder.getAudioTracks();
    for (int trackIndex = 0; trackIndex < tracks.size(); ++trackIndex)
        for (auto* clip : tracks[trackIndex]->getClips())
            if (marqueeBounds.intersects(getClipBounds(*clip, trackIndex)))
                selected.addIfNotAlreadyThere(clip->itemID);
    editHolder.setSelectedClips(selected, selected.isEmpty() ? te::EditItemID{} : selected.getLast());
}

tracktion::TimeRange TimelineComponent::getDefaultPartRange(tracktion::TimePosition start) const
{
    if (auto* edit = editHolder.getEdit())
    {
        const auto startBeat = edit->tempoSequence.toBeats(start);
        const auto end = edit->tempoSequence.toTime(
            startBeat + tracktion::BeatDuration::fromBeats(4.0));
        if (end > start)
            return { start, end };
    }
    return { start, tracktion::TimeDuration::fromSeconds(4.0) };
}

bool TimelineComponent::tryCreatePartAt(juce::Point<int> point,
                                        std::optional<tracktion::TimePosition> dragEnd)
{
    const int trackIndex = getTrackFromY(point.y - rulerHeight);
    const auto tracks = editHolder.getAudioTracks();
    if (!juce::isPositiveAndBelow(trackIndex, tracks.size()))
    {
        invalidDrawTrack.reset();
        if (onContextMessage)
            onContextMessage("Choose an Audio, Instrument or MIDI track");
        return false;
    }

    auto* track = tracks[trackIndex];
    const auto role = editHolder.getTrackRole(track->itemID);
    if (role == TrackRole::group || role == TrackRole::fxChannel)
    {
        invalidDrawTrack = trackIndex;
        invalidDrawFeedbackExpires = juce::Time::currentTimeMillis() + 1600;
        if (onContextMessage)
            onContextMessage("Parts cannot be created on Group or FX Channel tracks");
        const auto row = getTrackHeaderBounds(trackIndex);
        repaint(0, row.getY(), getWidth(), row.getHeight());
        return false;
    }

    const auto raw = getTimeFromX(point.x - trackHeaderWidth);
    auto start = resolveSnap(raw, SnapOperation::draw, nullptr, false).time;
    auto range = getDefaultPartRange(start);
    if (dragEnd.has_value() && *dragEnd != start)
    {
        const auto snappedEnd = resolveSnap(*dragEnd, SnapOperation::draw, nullptr, false).time;
        const auto rangeStart = juce::jmin(start, snappedEnd);
        const auto rangeEnd = juce::jmax(start, snappedEnd);
        if (rangeEnd - rangeStart > tracktion::TimeDuration::fromSeconds(0.01))
            range = { rangeStart, rangeEnd };
    }
    auto* clip = editHolder.createPartForTrack(trackIndex, range);
    activeSnapGuide.reset();
    invalidDrawTrack.reset();
    if (onContextMessage)
        onContextMessage(clip != nullptr
            ? (role == TrackRole::audio ? "Audio Part created" : "MIDI Part created")
            : "Unable to create Part on this track");
    repaint();
    return clip != nullptr;
}

void TimelineComponent::showContextMenu(const juce::MouseEvent& event)
{
    if (event.y < rulerHeight)
    {
        showCanvasMenu(getTimeFromX(event.x - trackHeaderWidth), event.getPosition());
        return;
    }
    if (event.x < trackHeaderWidth)
    {
        const int index = getTrackFromY(event.y - rulerHeight);
        const auto tracks = editHolder.getAudioTracks();
        if (juce::isPositiveAndBelow(index, tracks.size()))
            showTrackMenu(tracks[index]->itemID, event.getPosition());
        else
            showCanvasMenu(editHolder.getPosition(), event.getPosition());
        return;
    }
    if (auto* clip = findClipAt(event.getPosition()))
        showClipMenu(clip->itemID, getTimeFromX(event.x - trackHeaderWidth), event.getPosition());
    else
        showCanvasMenu(getTimeFromX(event.x - trackHeaderWidth), event.getPosition());
}

void TimelineComponent::showToolbox(juce::Point<int>)
{
    juce::PopupMenu menu;
    const std::array<juce::String, 10> names {
        "Object Selection", "Range Selection", "Split", "Glue", "Erase",
        "Zoom", "Mute", "Draw", "Play", "Color"
    };
    for (int index = 0; index < 10; ++index)
        menu.addItem(index + 1, names[static_cast<size_t>(index)], true,
                     index == static_cast<int>(activeTool));
    if (const int result = menu.show(); result >= 1 && result <= 10)
        setActiveTool(result - 1);
}

void TimelineComponent::showTrackMenu(te::EditItemID trackID, juce::Point<int>)
{
    if (!editHolder.isTrackSelected(trackID))
        editHolder.selectTrack(trackID);
    juce::PopupMenu addMenu;
    addMenu.addItem(1, "Audio Track");
    addMenu.addItem(2, "Instrument Track");
    addMenu.addItem(3, "MIDI Track");
    addMenu.addItem(4, "Group Track");
    addMenu.addItem(5, "FX Channel Track");
    juce::PopupMenu menu;
    menu.addSubMenu("Add Track", addMenu);
    menu.addSeparator();
    menu.addItem(10, "Rename…");
    menu.addItem(11, "Track Colour…");
    menu.addItem(12, "Duplicate Track");
    menu.addSeparator();
    menu.addItem(13, "Delete Track");
    const int result = menu.show();
    if (result >= 1 && result <= 5)
        editHolder.addTypedTrack(static_cast<TrackRole>(result - 1));
    else if (result == 10) renameTrack(trackID);
    else if (result == 11) chooseTrackColour(trackID);
    else if (result == 12) editHolder.duplicateSelectedTracks();
    else if (result == 13)
    {
        bool nonEmpty = false;
        if (auto* edit = editHolder.getEdit())
            for (auto id : editHolder.getSelectedTrackIDs())
                if (auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, id)))
                    nonEmpty = nonEmpty || !track->getClips().isEmpty();
        if (!nonEmpty || juce::AlertWindow::showOkCancelBox(juce::AlertWindow::WarningIcon,
                "Delete Track", "The selected track set contains clips. Delete it and all of its contents?",
                "Delete", "Cancel", this))
            editHolder.deleteSelectedTracks();
    }
}

void TimelineComponent::showClipMenu(te::EditItemID clipID, tracktion::TimePosition at,
                                     juce::Point<int>)
{
    if (!editHolder.isClipSelected(clipID))
        editHolder.selectClip(clipID);
    auto* clip = editHolder.getEdit() != nullptr ? te::findClipForID(*editHolder.getEdit(), clipID) : nullptr;
    juce::PopupMenu menu;
    menu.addItem(1, "Cut");
    menu.addItem(2, "Copy");
    menu.addItem(3, "Paste at Playhead", editHolder.hasClipClipboard());
    menu.addItem(4, "Duplicate");
    menu.addSeparator();
    menu.addItem(5, "Split at Pointer");
    menu.addItem(6, clip != nullptr && clip->isMuted() ? "Unmute" : "Mute");
    menu.addItem(7, "Open Editor");
    menu.addItem(9, "Events to Part", dynamic_cast<te::WaveAudioClip*>(clip) != nullptr);
    menu.addItem(10, "Dissolve Part", dynamic_cast<te::ContainerClip*>(clip) != nullptr);
    menu.addSeparator();
    menu.addItem(8, "Delete");
    const int result = menu.show();
    if (result == 1) editHolder.cutSelectedClips();
    else if (result == 2) editHolder.copySelectedClips();
    else if (result == 3) editHolder.pasteClipsAt(editHolder.getPosition());
    else if (result == 4) editHolder.duplicateSelectedClips();
    else if (result == 5) editHolder.splitSelectedClips(at);
    else if (result == 6 && clip != nullptr) editHolder.setSelectedClipsMuted(!clip->isMuted());
    else if (result == 7)
    {
        editHolder.setSelectedClips(editHolder.getSelectedClipIDs(), clipID);
        if (onOpenEditor)
            onOpenEditor();
    }
    else if (result == 8) editHolder.deleteSelectedClips();
    else if (result == 9) editHolder.convertSelectedAudioEventsToPart();
    else if (result == 10) editHolder.dissolveSelectedAudioPart();
}

void TimelineComponent::showCanvasMenu(tracktion::TimePosition at, juce::Point<int>)
{
    juce::PopupMenu addMenu;
    addMenu.addItem(10, "Audio Track");
    addMenu.addItem(11, "Instrument Track");
    addMenu.addItem(12, "MIDI Track");
    addMenu.addItem(13, "Group Track");
    addMenu.addItem(14, "FX Channel Track");
    juce::PopupMenu menu;
    menu.addItem(1, "Paste Here", editHolder.hasClipClipboard());
    menu.addItem(2, "Select All Clips");
    const auto range = editHolder.getSelectionRange();
    menu.addItem(3, "Duplicate Range", range.isValid());
    menu.addItem(4, "Delete Range", range.isValid());
    menu.addItem(5, "Insert Silence", range.isValid());
    menu.addSeparator();
    menu.addSubMenu("Add Track", addMenu);
    const int result = menu.show();
    if (result == 1) editHolder.pasteClipsAt(at);
    else if (result == 2) editHolder.selectAllClips();
    else if (result == 3) editHolder.duplicateSelectionRange();
    else if (result == 4) editHolder.deleteSelectionRange();
    else if (result == 5) editHolder.insertSilenceAtSelectionRange();
    else if (result >= 10 && result <= 14)
        editHolder.addTypedTrack(static_cast<TrackRole>(result - 10));
}

void TimelineComponent::renameTrack(te::EditItemID trackID)
{
    auto* edit = editHolder.getEdit();
    auto* track = edit != nullptr ? te::findTrackForID(*edit, trackID) : nullptr;
    if (track == nullptr)
        return;
    juce::AlertWindow dialog("Rename Track", "Enter a clear track name.", juce::AlertWindow::NoIcon);
    dialog.addTextEditor("name", track->getName(), "Name");
    dialog.addButton("Rename", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog.addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    if (dialog.runModalLoop() == 1)
        editHolder.renameTrack(trackID, dialog.getTextEditorContents("name"));
}

void TimelineComponent::chooseTrackColour(te::EditItemID trackID)
{
    static const std::array<juce::Colour, 8> palette {
        juce::Colour(0xff7fa79a), juce::Colour(0xffd88a4b), juce::Colour(0xff829ac7),
        juce::Colour(0xffbd7f91), juce::Colour(0xff9b8bc2), juce::Colour(0xffc3a46f),
        juce::Colour(0xff76a7b7), juce::Colour(0xffa58e79)
    };
    juce::PopupMenu menu;
    for (int index = 0; index < static_cast<int>(palette.size()); ++index)
        menu.addColouredItem(index + 1, "Colour " + juce::String(index + 1), palette[static_cast<size_t>(index)]);
    const int result = menu.show();
    if (result > 0)
        editHolder.setTrackColour(trackID, palette[static_cast<size_t>(result - 1)]);
}

void TimelineComponent::editChanged()
{
    const auto tracks = editHolder.getAudioTracks();
    bool topologyChanged = tracks.size() != static_cast<int>(trackHeaders.size());
    if (!topologyChanged)
        for (int index = 0; index < tracks.size(); ++index)
            if (trackHeaders[static_cast<size_t>(index)]->getTrackID() != tracks[index]->itemID)
            {
                topologyChanged = true;
                break;
            }
    if (topologyChanged)
        rebuildTrackHeaders();
    else
        for (auto& header : trackHeaders)
            header->repaint();
    std::set<uint64_t> live;
    for (auto* track : tracks)
        for (auto* clip : track->getClips())
            live.insert(clip->itemID.getRawID());
    for (auto iterator = thumbnails.begin(); iterator != thumbnails.end();)
        if (!live.contains(iterator->first))
        {
            iterator->second->removeChangeListener(this);
            iterator = thumbnails.erase(iterator);
        }
        else
            ++iterator;
    repaint();
}

void TimelineComponent::updateClipTrim(const juce::MouseEvent& event)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr || clipTrimOrigins.empty() || !trimPrimaryClipID.isValid())
        return;

    const auto primary = std::find_if(clipTrimOrigins.begin(), clipTrimOrigins.end(),
        [this](const auto& origin) { return origin.clipID == trimPrimaryClipID; });
    if (primary == clipTrimOrigins.end())
        return;

    auto* primaryClip = te::findClipForID(*edit, trimPrimaryClipID);
    if (primaryClip == nullptr)
        return;

    const bool bypassSnap = event.mods.isCommandDown() || event.mods.isCtrlDown();
    const auto current = getTimeFromX(event.x - trimPointerOffsetPixels - trackHeaderWidth);
    const auto snapped = resolveSnap(current, SnapOperation::trim, primaryClip, bypassSnap);
    const auto primaryEdge = dragMode == DragMode::trimStart
        ? primary->range.getStart() : primary->range.getEnd();
    auto deltaSeconds = (snapped.time - primaryEdge).inSeconds();
    const auto maximumEndSeconds = te::Edit::getMaximumEditEnd().inSeconds();

    double minimumDelta = -std::numeric_limits<double>::infinity();
    double maximumDelta = std::numeric_limits<double>::infinity();
    for (const auto& origin : clipTrimOrigins)
    {
        const auto start = origin.range.getStart().inSeconds();
        const auto end = origin.range.getEnd().inSeconds();
        const auto length = end - start;
        const auto minimumLengthSeconds = getClipTrimMinimumLength(
            origin, dragMode, bypassSnap).inSeconds();
        if (dragMode == DragMode::trimStart)
        {
            minimumDelta = juce::jmax(minimumDelta, -start);
            maximumDelta = juce::jmin(maximumDelta, length - minimumLengthSeconds);
        }
        else
        {
            minimumDelta = juce::jmax(minimumDelta, minimumLengthSeconds - length);
            maximumDelta = juce::jmin(maximumDelta, maximumEndSeconds - end);
        }
    }
    if (minimumDelta > maximumDelta)
    {
        activeSnapGuide.reset();
        return;
    }
    deltaSeconds = juce::jlimit(minimumDelta, maximumDelta, deltaSeconds);

    std::vector<ClipTrim> trims;
    trims.reserve(clipTrimOrigins.size());
    for (const auto& origin : clipTrimOrigins)
    {
        auto start = origin.range.getStart();
        auto end = origin.range.getEnd();
        const auto delta = tracktion::TimeDuration::fromSeconds(deltaSeconds);
        if (dragMode == DragMode::trimStart)
            start = start + delta;
        else
            end = end + delta;
        trims.push_back({ origin.clipID, start, end });
    }

    const auto actualPrimaryEdge = primaryEdge + tracktion::TimeDuration::fromSeconds(deltaSeconds);
    if (actualPrimaryEdge != snapped.time)
        activeSnapGuide.reset();
    editHolder.trimClips(trims, false);
    hoveredTrimEdge = dragMode;
    repaint();
}

void TimelineComponent::drawTimeRuler(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour(EmberColours::graphite);
    g.fillRect(bounds);

    const std::array<juce::String, 10> tools {
        "OBJ", "RNG", "CUT", "GLU", "DEL", "ZOM", "MUT", "DRW", "PLY", "CLR"
    };
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::bold)));
    for (int index = 0; index < static_cast<int>(tools.size()); ++index)
    {
        const auto toolBounds = getToolButtonBounds(index);
        g.setColour(index == static_cast<int>(activeTool) ? EmberColours::ember : EmberColours::smoke);
        g.fillRoundedRectangle(toolBounds.toFloat(), 2.0f);
        g.setColour(index == static_cast<int>(activeTool) ? EmberColours::soot : EmberColours::bone);
        g.drawText(tools[static_cast<size_t>(index)], toolBounds, juce::Justification::centred);
    }

    auto infoBounds = juce::Rectangle<int>(0, 32, getWidth(), 24);
    g.setColour(EmberColours::coal);
    g.fillRect(infoBounds);
    g.setColour(EmberColours::border);
    g.drawHorizontalLine(infoBounds.getY(), 0.0f, static_cast<float>(getWidth()));
    g.drawHorizontalLine(infoBounds.getBottom() - 1, 0.0f, static_cast<float>(getWidth()));
    g.setColour(EmberColours::mutedBone);
    juce::String info = "INFO  ";
    const auto selection = editHolder.getSelectionRange();
    if (selection.isValid())
        info << "RANGE  START " << juce::String(selection.time.getStart().inSeconds(), 3)
             << "  END " << juce::String(selection.time.getEnd().inSeconds(), 3)
             << "  LENGTH " << juce::String(selection.time.getLength().inSeconds(), 3)
             << "  TRACKS " << selection.trackIDs.size();
    else if (auto* clip = editHolder.getSelectedClip())
        info << clip->getName().toUpperCase() << "  START "
             << juce::String(clip->getPosition().getStart().inSeconds(), 3)
             << "  LENGTH " << juce::String(clip->getPosition().getLength().inSeconds(), 3)
             << (clip->isMuted() ? "  MUTED" : "");
    else
        info << "NO EVENT OR RANGE SELECTED";
    g.drawText(info, infoBounds.reduced(8, 0), juce::Justification::centredLeft);

    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 10.0f, juce::Font::plain)));
    for (const auto& line : buildGridLines())
    {
        const auto x = trackHeaderWidth + getXFromTime(line.time);
        if (x < trackHeaderWidth || x > getWidth())
            continue;
        const auto height = line.level == 2 ? 24 : line.level == 1 ? 15 : 9;
        g.setColour(line.level == 2 ? EmberColours::bone.withAlpha(0.72f)
                    : line.level == 1 ? EmberColours::mutedBone.withAlpha(0.52f)
                                      : EmberColours::mutedBone.withAlpha(0.30f));
        g.drawVerticalLine(x, static_cast<float>(rulerHeight - height), static_cast<float>(rulerHeight));
        if (line.label.isNotEmpty())
            g.drawText(line.label, x + 4, 58, 72, rulerHeight - 60, juce::Justification::centredLeft);
    }

    g.setColour(EmberColours::border.withAlpha(0.85f));
    g.drawHorizontalLine(rulerHeight - 1, static_cast<float>(trackHeaderWidth), static_cast<float>(getWidth()));
}

void TimelineComponent::drawTimelineGrid(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour(EmberColours::coal);
    g.fillRect(bounds);

    const auto trackCount = editHolder.getAudioTracks().size();
    for (int trackIndex = 0; trackIndex < trackCount; ++trackIndex)
    {
        const auto y = bounds.getY() + static_cast<int>(trackIndex * pixelsPerTrack - verticalOffsetPixels);
        const auto row = juce::Rectangle<int>(bounds.getX(), y, bounds.getWidth(),
                                               static_cast<int>(pixelsPerTrack));
        if (!row.intersects(bounds))
            continue;
        g.setColour(trackIndex % 2 == 0 ? EmberColours::coal.brighter(0.025f)
                                        : EmberColours::graphite.darker(0.12f));
        g.fillRect(row.getIntersection(bounds));
        g.setColour(EmberColours::border.withAlpha(0.32f));
        g.drawHorizontalLine(row.getBottom() - 1, static_cast<float>(bounds.getX()),
                             static_cast<float>(bounds.getRight()));
    }

    for (const auto& line : buildGridLines())
    {
        const auto x = bounds.getX() + getXFromTime(line.time);
        if (x < bounds.getX() || x > bounds.getRight())
            continue;
        g.setColour(line.level == 2 ? EmberColours::border.withAlpha(0.66f)
                    : line.level == 1 ? EmberColours::border.withAlpha(0.38f)
                                      : EmberColours::border.withAlpha(0.18f));
        g.drawVerticalLine(x, static_cast<float>(bounds.getY()), static_cast<float>(bounds.getBottom()));
    }
}

void TimelineComponent::drawTrackHeaders(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour(EmberColours::graphite);
    g.fillRect(bounds);
    if (editHolder.getAudioTracks().isEmpty())
    {
        g.setColour(EmberColours::mutedBone);
        g.setFont(juce::Font(juce::FontOptions("Atkinson Hyperlegible", 12.0f,
                                               juce::Font::plain)));
        g.drawFittedText("Right-click to add a track", bounds.reduced(14, 20),
                         juce::Justification::centred, 2);
    }
}

void TimelineComponent::drawTrackDragOverlay(juce::Graphics& g)
{
    auto* edit = editHolder.getEdit();
    if (!trackDrag.active || edit == nullptr)
        return;

    auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackDrag.trackID));
    if (track == nullptr)
        return;

    juce::Graphics::ScopedSaveState savedState(g);
    g.reduceClipRegion(0, rulerHeight, getWidth(), juce::jmax(0, getHeight() - rulerHeight));

    if (trackDrag.insertionSlot >= 0)
    {
        const int insertionY = rulerHeight
            + static_cast<int>(trackDrag.insertionSlot * pixelsPerTrack - verticalOffsetPixels);
        g.setColour(EmberColours::ember);
        g.fillRect(0, insertionY - 1, getWidth(), 3);
    }

    const auto ghostBounds = juce::Rectangle<int>(
        0,
        trackDrag.pointerY - trackDrag.grabOffsetY,
        trackHeaderWidth,
        static_cast<int>(pixelsPerTrack));

    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillRect(ghostBounds.translated(3, 3));
    g.setColour(EmberColours::smoke.brighter(0.08f).withAlpha(0.92f));
    g.fillRect(ghostBounds);
    g.setColour(EmberColours::ember.withAlpha(0.9f));
    g.drawRect(ghostBounds, 2);
    g.setColour(editHolder.getTrackColour(track->itemID).withAlpha(0.95f));
    g.fillRect(ghostBounds.getX(), ghostBounds.getY(), 4, ghostBounds.getHeight());
    g.setColour(EmberColours::bone);
    g.setFont(juce::Font(juce::FontOptions(12.0f)));
    g.drawText(track->getName(), ghostBounds.reduced(10, 3).removeFromTop(24),
               juce::Justification::centredLeft);
}

void TimelineComponent::drawClips(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    const auto audioTracks = editHolder.getAudioTracks();
    for (int trackIndex = 0; trackIndex < audioTracks.size(); ++trackIndex)
    {
        auto* track = audioTracks[trackIndex];
        const auto trackColour = editHolder.getTrackColour(track->itemID);
        for (auto* clip : track->getClips())
        {
            const auto logicalBounds = getClipLogicalBounds(*clip, trackIndex);
            const bool usesMinimumVisibleWidth = logicalBounds.getWidth() < minimumVisibleClipWidth;
            const auto clipBounds = getClipBounds(*clip, trackIndex)
                .withTrimmedTop(1).withTrimmedBottom(1);
            if (!clipBounds.intersects(bounds))
                continue;
            const bool selected = editHolder.isClipSelected(clip->itemID);
            const bool primary = clip->itemID == editHolder.getSelectedClipID();
            const bool isAudio = dynamic_cast<te::AudioClipBase*>(clip) != nullptr;
            const bool isAudioPart = dynamic_cast<te::ContainerClip*>(clip) != nullptr;
            auto colour = trackColour.interpolatedWith(isAudio ? EmberColours::sage : EmberColours::ember, 0.30f);
            const auto storedColour = static_cast<juce::uint32>(static_cast<juce::int64>(
                clip->state.getProperty("emberClipColour")));
            if (storedColour != 0)
                colour = juce::Colour(storedColour);
            if (clip->isMuted())
                colour = colour.withSaturation(colour.getSaturation() * 0.28f).darker(0.22f);

            g.setColour(colour.withAlpha(clip->isMuted() ? 0.40f : 0.72f));
            g.fillRoundedRectangle(clipBounds.toFloat(), 3.0f);
            g.setColour(trackColour);
            g.fillRoundedRectangle(static_cast<float>(clipBounds.getX()), static_cast<float>(clipBounds.getY()),
                                   static_cast<float>(clipBounds.getWidth()), 4.0f, 2.0f);

            auto content = clipBounds.reduced(4, 5);
            content.removeFromTop(10);
            if (usesMinimumVisibleWidth)
            {
                // The minimum-width proxy represents the real time range without pretending
                // that the extra pixels contain source material.
            }
            else if (auto* part = dynamic_cast<te::ContainerClip*>(clip))
            {
                g.setColour(EmberColours::bone.withAlpha(clip->isMuted() ? 0.24f : 0.52f));
                int lane = 0;
                for (auto* child : part->getClips())
                {
                    const int x1 = trackHeaderWidth + getXFromTime(child->getPosition().getStart());
                    const int x2 = trackHeaderWidth + getXFromTime(child->getPosition().getEnd());
                    const int laneHeight = juce::jmax(3, content.getHeight() / 3);
                    auto eventBounds = juce::Rectangle<int>(x1, content.getY() + (lane++ % 3) * laneHeight,
                                                            juce::jmax(2, x2 - x1), laneHeight - 1)
                                           .getIntersection(content);
                    if (!eventBounds.isEmpty())
                    {
                        g.fillRoundedRectangle(eventBounds.toFloat(), 1.5f);
                        g.setColour(EmberColours::coal.withAlpha(0.55f));
                        g.drawRoundedRectangle(eventBounds.toFloat(), 1.5f, 1.0f);
                        g.setColour(EmberColours::bone.withAlpha(clip->isMuted() ? 0.24f : 0.52f));
                    }
                }
            }
            else if (auto* wave = dynamic_cast<te::WaveAudioClip*>(clip))
            {
                if (auto* thumbnail = getThumbnail(*wave); thumbnail != nullptr && thumbnail->getTotalLength() > 0.0)
                {
                    const double sourceStart = wave->getPosition().getOffset().inSeconds();
                    const double sourceEnd = juce::jmin(thumbnail->getTotalLength(),
                        sourceStart + wave->getPosition().getLength().inSeconds());
                    g.setColour(EmberColours::bone.withAlpha(clip->isMuted() ? 0.25f : 0.58f));
                    thumbnail->drawChannels(g, content, sourceStart, sourceEnd, 0.88f);
                }
            }
            else if (auto* midi = dynamic_cast<te::MidiClip*>(clip))
            {
                const auto& notes = midi->getSequenceLooped().getNotes();
                int low = 127, high = 0;
                for (auto* note : notes)
                {
                    low = juce::jmin(low, note->getNoteNumber());
                    high = juce::jmax(high, note->getNoteNumber());
                }
                if (notes.isEmpty()) { low = 48; high = 72; }
                const int pitchSpan = juce::jmax(1, high - low + 1);
                g.setColour(EmberColours::bone.withAlpha(clip->isMuted() ? 0.28f : 0.70f));
                for (auto* note : notes)
                {
                    const auto range = note->getEditTimeRange(*midi);
                    const int x1 = trackHeaderWidth + getXFromTime(range.getStart());
                    const int x2 = trackHeaderWidth + getXFromTime(range.getEnd());
                    const float pitch = static_cast<float>(high - note->getNoteNumber())
                        / static_cast<float>(pitchSpan);
                    const int y = content.getY() + juce::roundToInt(
                        pitch * static_cast<float>(juce::jmax(1, content.getHeight() - 3)));
                    const juce::Rectangle<int> noteBounds(x1, y, juce::jmax(2, x2 - x1), 3);
                    if (noteBounds.intersects(content))
                        g.fillRoundedRectangle(noteBounds.getIntersection(content).toFloat(), 1.0f);
                }
            }

            if (clip->isMuted())
            {
                juce::Graphics::ScopedSaveState clipState(g);
                g.reduceClipRegion(clipBounds);
                g.setColour(EmberColours::mutedBone.withAlpha(0.22f));
                for (int x = clipBounds.getX() - clipBounds.getHeight(); x < clipBounds.getRight(); x += 10)
                    g.drawLine(static_cast<float>(x), static_cast<float>(clipBounds.getBottom()),
                               static_cast<float>(x + clipBounds.getHeight()), static_cast<float>(clipBounds.getY()));
            }

            if (auto* audio = dynamic_cast<te::AudioClipBase*>(clip);
                audio != nullptr && !isAudioPart && !usesMinimumVisibleWidth)
            {
                const auto fadeInX = clipBounds.getX() + juce::roundToInt(audio->getFadeIn().inSeconds() * pixelsPerSecond);
                const auto fadeOutX = clipBounds.getRight() - juce::roundToInt(audio->getFadeOut().inSeconds() * pixelsPerSecond);
                g.setColour(EmberColours::bone.withAlpha(selected ? 0.88f : 0.48f));
                g.drawLine(static_cast<float>(clipBounds.getX()), static_cast<float>(clipBounds.getBottom()),
                           static_cast<float>(fadeInX), static_cast<float>(clipBounds.getY() + 3), 1.2f);
                g.drawLine(static_cast<float>(fadeOutX), static_cast<float>(clipBounds.getY() + 3),
                           static_cast<float>(clipBounds.getRight()), static_cast<float>(clipBounds.getBottom()), 1.2f);
                if (selected)
                {
                    g.fillRoundedRectangle(static_cast<float>(fadeInX - 3), static_cast<float>(clipBounds.getY() + 3),
                                           6.0f, 6.0f, 1.5f);
                    g.fillRoundedRectangle(static_cast<float>(fadeOutX - 3), static_cast<float>(clipBounds.getY() + 3),
                                           6.0f, 6.0f, 1.5f);
                }
            }

            g.setColour(primary ? EmberColours::ember : selected ? EmberColours::bone : colour.brighter(0.18f));
            g.drawRoundedRectangle(clipBounds.toFloat(), 3.0f, primary ? 2.5f : selected ? 1.7f : 1.0f);

            const bool activeTrim = dragMode == DragMode::trimStart || dragMode == DragMode::trimEnd;
            const bool showTrimEdge = (activeTrim && selected)
                || (!activeTrim && clip->itemID == hoveredTrimClipID);
            const auto trimEdge = activeTrim ? dragMode : hoveredTrimEdge;
            if (showTrimEdge && (trimEdge == DragMode::trimStart || trimEdge == DragMode::trimEnd))
            {
                const auto x = trimEdge == DragMode::trimStart
                    ? clipBounds.getX() : clipBounds.getRight() - 1;
                g.setColour(EmberColours::ember);
                g.drawVerticalLine(x, static_cast<float>(clipBounds.getY() + 3),
                                   static_cast<float>(clipBounds.getBottom() - 3));
                g.drawVerticalLine(x + (trimEdge == DragMode::trimStart ? 1 : -1),
                                   static_cast<float>(clipBounds.getY() + 5),
                                   static_cast<float>(clipBounds.getBottom() - 5));
            }
            if (!usesMinimumVisibleWidth)
            {
                g.setColour(EmberColours::bone);
                g.setFont(juce::Font(juce::FontOptions("Atkinson Hyperlegible", 10.0f, juce::Font::bold)));
                g.drawFittedText(clip->getName(), clipBounds.reduced(6, 2).removeFromTop(14),
                                 juce::Justification::centredLeft, 1);
            }
        }
    }
}

juce::AudioThumbnail* TimelineComponent::getThumbnail(te::WaveAudioClip& clip)
{
    const auto key = clip.itemID.getRawID();
    if (const auto found = thumbnails.find(key); found != thumbnails.end())
        return found->second.get();
    const auto file = clip.getOriginalFile();
    if (!file.existsAsFile())
        return nullptr;
    auto thumbnail = std::make_unique<juce::AudioThumbnail>(256, audioFormatManager, thumbnailCache);
    thumbnail->addChangeListener(this);
    thumbnail->setSource(new juce::FileInputSource(file));
    auto* result = thumbnail.get();
    thumbnails[key] = std::move(thumbnail);
    return result;
}

void TimelineComponent::drawPlayhead(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    auto pos = editHolder.getPosition();
    auto x = bounds.getX() + getXFromTime(pos);

    if (x >= bounds.getX() && x <= bounds.getRight())
    {
        g.setColour(EmberColours::record);
        g.drawLine(static_cast<float>(x), static_cast<float>(bounds.getY()),
                   static_cast<float>(x), static_cast<float>(bounds.getBottom()), 2);
        juce::Path head;
        head.addTriangle(static_cast<float>(x - 6), static_cast<float>(rulerHeight - 1),
                         static_cast<float>(x + 6), static_cast<float>(rulerHeight - 1),
                         static_cast<float>(x), static_cast<float>(rulerHeight + 7));
        g.fillPath(head);
    }
}

void TimelineComponent::drawSnapGuide(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    if (!activeSnapGuide.has_value())
        return;
    const auto x = bounds.getX() + getXFromTime(*activeSnapGuide);
    if (x < bounds.getX() || x > bounds.getRight())
        return;
    g.setColour(EmberColours::ember.withAlpha(0.9f));
    g.drawVerticalLine(x, static_cast<float>(rulerHeight), static_cast<float>(bounds.getBottom()));
    g.fillEllipse(static_cast<float>(x - 3), static_cast<float>(rulerHeight + 3), 6.0f, 6.0f);
}

void TimelineComponent::drawOverview(juce::Graphics& g)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr || getWidth() <= trackHeaderWidth + 40)
        return;
    const auto overview = juce::Rectangle<int>(trackHeaderWidth + 8, getHeight() - 12,
                                               getWidth() - trackHeaderWidth - 16, 7);
    g.setColour(EmberColours::coal.withAlpha(0.9f));
    g.fillRoundedRectangle(overview.toFloat(), 3.5f);
    double projectEnd = 10.0;
    for (auto* track : editHolder.getAudioTracks())
        for (auto* clip : track->getClips())
            projectEnd = juce::jmax(projectEnd, clip->getPosition().getEnd().inSeconds());
    const auto visibleLength = static_cast<double>(getWidth() - trackHeaderWidth) / pixelsPerSecond;
    const auto start = horizontalOffsetSeconds / projectEnd;
    const auto length = juce::jlimit(0.03, 1.0, visibleLength / projectEnd);
    auto window = overview.withX(overview.getX() + juce::roundToInt(start * overview.getWidth()))
                          .withWidth(juce::roundToInt(length * overview.getWidth()));
    window = window.getIntersection(overview);
    g.setColour(EmberColours::ember.withAlpha(0.85f));
    g.fillRoundedRectangle(window.toFloat(), 3.5f);
}

void TimelineComponent::drawRangeSelection(juce::Graphics& g)
{
    const auto selection = editHolder.getSelectionRange();
    if (!selection.isValid())
        return;
    const auto tracks = editHolder.getAudioTracks();
    int first = tracks.size(), last = -1;
    for (int index = 0; index < tracks.size(); ++index)
        if (selection.trackIDs.contains(tracks[index]->itemID))
        {
            first = juce::jmin(first, index);
            last = juce::jmax(last, index);
        }
    if (last < first)
        return;
    const int x1 = trackHeaderWidth + getXFromTime(selection.time.getStart());
    const int x2 = trackHeaderWidth + getXFromTime(selection.time.getEnd());
    const int y = getTrackHeaderBounds(first).getY();
    const int bottom = getTrackHeaderBounds(last).getBottom();
    const juce::Rectangle<int> selected(x1, y, juce::jmax(1, x2 - x1), bottom - y);
    g.setColour(EmberColours::ember.withAlpha(0.10f));
    g.fillRect(selected);
    g.setColour(EmberColours::ember.withAlpha(0.76f));
    g.drawRect(selected, 1);
}

void TimelineComponent::drawMarquee(juce::Graphics& g)
{
    if ((dragMode != DragMode::marquee && dragMode != DragMode::zoomMarquee)
        || marqueeBounds.isEmpty())
        return;
    const auto colour = dragMode == DragMode::zoomMarquee ? EmberColours::sage : EmberColours::bone;
    g.setColour(colour.withAlpha(0.08f));
    g.fillRect(marqueeBounds);
    g.setColour(colour.withAlpha(0.72f));
    g.drawRect(marqueeBounds, 1);
}

void TimelineComponent::drawClipDragOverlay(juce::Graphics& g)
{
    if (dragMode != DragMode::move || !clipDragActive || clipDragOrigins.empty())
        return;
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;
    const int dx = juce::roundToInt(clipDragDelta.inSeconds() * pixelsPerSecond);
    const int dy = juce::roundToInt(clipDragTrackDelta * pixelsPerTrack);
    for (const auto& origin : clipDragOrigins)
        if (auto* clip = te::findClipForID(*edit, origin.clipID))
        {
            const auto ghost = getClipBounds(*clip, origin.trackIndex).translated(dx, dy).reduced(2);
            g.setColour((clipDragValid ? EmberColours::ember : EmberColours::record).withAlpha(0.18f));
            g.fillRoundedRectangle(ghost.toFloat(), 3.0f);
            g.setColour((clipDragValid ? EmberColours::ember : EmberColours::record).withAlpha(0.92f));
            g.drawRoundedRectangle(ghost.toFloat(), 3.0f, 2.0f);
        }
    if (clipDragCopy && clipDragValid)
    {
        const auto badge = juce::Rectangle<int>(trackHeaderWidth + 8, rulerHeight + 8, 58, 20);
        g.setColour(EmberColours::ember);
        g.fillRoundedRectangle(badge.toFloat(), 3.0f);
        g.setColour(EmberColours::soot);
        g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::bold)));
        g.drawText("COPY", badge, juce::Justification::centred);
    }
}

void TimelineComponent::drawInvalidDrawFeedback(juce::Graphics& g)
{
    if (!invalidDrawTrack.has_value())
        return;
    const int trackIndex = *invalidDrawTrack;
    const auto tracks = editHolder.getAudioTracks();
    if (!juce::isPositiveAndBelow(trackIndex, tracks.size()))
        return;

    const auto row = getTrackHeaderBounds(trackIndex);
    const auto canvas = juce::Rectangle<int>(trackHeaderWidth, row.getY(),
                                              juce::jmax(0, getWidth() - trackHeaderWidth),
                                              row.getHeight());
    g.setColour(EmberColours::record.withAlpha(0.12f));
    g.fillRect(canvas);
    g.setColour(EmberColours::record.withAlpha(0.92f));
    g.drawRect(canvas.reduced(1), 2);
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 10.0f, juce::Font::bold)));
    g.drawText("AUDIO / INSTRUMENT / MIDI TRACK REQUIRED", canvas.reduced(12, 0),
               juce::Justification::centredLeft);
}

void TimelineComponent::setActiveTool(int toolIndex)
{
    if (!juce::isPositiveAndBelow(toolIndex, 10))
        return;
    activeTool = static_cast<ProjectTool>(toolIndex);
    invalidDrawTrack.reset();
    hoveredTrimClipID = {};
    hoveredTrimEdge = DragMode::none;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    if (onContextMessage)
    {
        static const std::array<juce::String, 10> hints {
            "Object: select, move, trim, double-click to create a Part",
            "Range: drag across time and tracks to select content",
            "Split: click an Event or Part; Alt repeats the split",
            "Glue: click to join the next Part; Alt joins following Parts",
            "Erase: click to remove; Alt removes following Events",
            "Zoom: click or drag a rectangle; Alt-click zooms out",
            "Mute: click or drag across Events and Parts",
            "Draw: drag an Audio, Instrument or MIDI track to create a Part",
            "Play: click to audition from the pointer",
            "Color: click an Event or Part to apply its track color"
        };
        onContextMessage(hints[static_cast<size_t>(toolIndex)]);
    }
    repaint();
}

void TimelineComponent::selectToolAt(int x)
{
    for (int index = 0; index < 10; ++index)
    {
        const auto bounds = getToolButtonBounds(index);
        if (x >= bounds.getX() && x < bounds.getRight())
        {
            setActiveTool(index);
            return;
        }
    }
}
