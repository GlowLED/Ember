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

    auto rulerBounds = bounds.removeFromTop(30);
    drawTimeRuler(g, rulerBounds);

    auto headerBounds = bounds.removeFromLeft(trackHeaderWidth);
    drawTrackHeaders(g, headerBounds);

    drawTimelineGrid(g, bounds);
    drawClips(g, bounds);
    drawSnapGuide(g, bounds);
    drawPlayhead(g, bounds);
    drawOverview(g);
    drawTrackDragOverlay(g);
}

void TimelineComponent::resized()
{
    trackHeaderResizeBar.setBounds(trackHeaderWidth - trackHeaderResizeBarWidth / 2,
                                   0,
                                   trackHeaderResizeBarWidth,
                                   getHeight());
}

void TimelineComponent::mouseDown(const juce::MouseEvent& event)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    clearTrackDrag();
    grabKeyboardFocus();

    if (event.y < rulerHeight)
    {
        if (!event.mods.isLeftButtonDown())
            return;

        if (event.x < trackHeaderWidth)
        {
            selectToolAt(event.x);
            return;
        }

        dragMode = DragMode::rulerSeek;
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
            editHolder.selectTrack(tracks[trackIndex]->itemID);
            auto controls = getTrackControlsBounds(trackIndex);
            for (int control = 0; control < 3; ++control)
            {
                const auto button = controls.removeFromLeft(28).reduced(2);
                if (!button.contains(event.getPosition()))
                    continue;

                if (control == 0) editHolder.toggleSelectedTrackMute();
                else if (control == 1) editHolder.toggleSelectedTrackSolo();
                else editHolder.toggleSelectedTrackArm();
                return;
            }

            const auto trackBounds = getTrackHeaderBounds(trackIndex);
            const bool isColourStrip = event.x < 8 && trackBounds.contains(event.getPosition());
            if (event.mods.isLeftButtonDown()
                && (isColourStrip || getTrackNameBounds(trackIndex).contains(event.getPosition())))
            {
                trackDrag.trackID = tracks[trackIndex]->itemID;
                trackDrag.mouseDownPosition = event.getPosition();
                trackDrag.sourceIndex = trackIndex;
                trackDrag.pointerY = event.y;
                trackDrag.grabOffsetY = event.y - trackBounds.getY();
            }
        }
        return;
    }

    if (auto* clip = findClipAt(event.getPosition()))
    {
        editHolder.selectClip(clip->itemID);
        const auto clickTime = getTimeFromX(event.x - trackHeaderWidth);
        if (activeTool == Tool::split)
        {
            const auto snapped = resolveSnap(clickTime, SnapOperation::split, clip,
                                             event.mods.isAltDown());
            editHolder.splitSelectedClip(snapped.time);
            activeSnapGuide.reset();
            return;
        }
        if (activeTool == Tool::mute)
        {
            editHolder.setSelectedClipMuted(!clip->isMuted());
            return;
        }
        originalClipRange = clip->getPosition().time;
        dragAnchorTime = clickTime;
        auto tracks = editHolder.getAudioTracks();
        const int trackIndex = tracks.indexOf(dynamic_cast<te::AudioTrack*>(clip->getTrack()));
        const auto bounds = getClipBounds(*clip, trackIndex);
        constexpr int handle = 8;
        if (auto* audio = dynamic_cast<te::AudioClipBase*>(clip))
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
        if (dragMode == DragMode::none && event.x <= bounds.getX() + handle)
            dragMode = DragMode::trimStart;
        else if (dragMode == DragMode::none && event.x >= bounds.getRight() - handle)
            dragMode = DragMode::trimEnd;
        else
            if (dragMode == DragMode::none)
                dragMode = DragMode::move;

        const auto gestureName = dragMode == DragMode::move ? "Move clip"
            : (dragMode == DragMode::fadeIn || dragMode == DragMode::fadeOut) ? "Set clip fades"
            : "Trim clip";
        editHolder.beginClipEditGesture(gestureName);
    }
    else
    {
        if (activeTool == Tool::range)
        {
            const auto raw = getTimeFromX(event.x - trackHeaderWidth);
            rangeAnchor = resolveSnap(raw, SnapOperation::range, nullptr,
                                      event.mods.isAltDown()).time;
            dragMode = DragMode::range;
            editHolder.setLoopRange({ rangeAnchor, rangeAnchor + tracktion::TimeDuration::fromSeconds(0.01) });
            return;
        }
        if (activeTool == Tool::draw)
        {
            const int trackIndex = getTrackFromY(event.y - rulerHeight);
            const auto raw = getTimeFromX(event.x - trackHeaderWidth);
            const auto start = resolveSnap(raw, SnapOperation::draw, nullptr,
                                           event.mods.isAltDown()).time;
            editHolder.createMidiClip(trackIndex, { start, tracktion::TimeDuration::fromSeconds(4.0) });
            activeSnapGuide.reset();
            return;
        }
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
        const auto current = getTimeFromX(event.x - trackHeaderWidth);
        if (dragMode == DragMode::rulerSeek)
        {
            editHolder.setPosition(current);
            return;
        }
        if (dragMode == DragMode::range)
        {
            const auto snapped = resolveSnap(current, SnapOperation::range, nullptr,
                                             event.mods.isAltDown());
            const auto start = juce::jmin(rangeAnchor, snapped.time);
            const auto end = juce::jmax(rangeAnchor, snapped.time);
            if (end > start)
                editHolder.setLoopRange({ start, end });
            return;
        }
        const auto delta = current - dragAnchorTime;
        if (dragMode == DragMode::move)
        {
            const auto rawStart = originalClipRange.getStart() + delta;
            const auto& settings = editHolder.getTimelineSettings();
            if (settings.snapEnabled && !event.mods.isAltDown()
                && settings.snapType == TimelineSnapType::shuffle)
            {
                activeSnapGuide.reset();
                editHolder.shuffleSelectedClip(rawStart, false);
            }
            else
            {
                auto* selected = editHolder.getSelectedClip();
                const auto snapped = resolveSnap(rawStart, SnapOperation::move, selected,
                                                 event.mods.isAltDown(), originalClipRange.getStart());
                editHolder.moveSelectedClip(snapped.time, false);
            }
        }
        else if (dragMode == DragMode::trimStart)
        {
            auto* selected = editHolder.getSelectedClip();
            const auto snapped = resolveSnap(current, SnapOperation::trim, selected,
                                             event.mods.isAltDown());
            editHolder.trimSelectedClip(snapped.time, originalClipRange.getEnd(), false);
        }
        else if (dragMode == DragMode::trimEnd)
        {
            auto* selected = editHolder.getSelectedClip();
            const auto snapped = resolveSnap(current, SnapOperation::trim, selected,
                                             event.mods.isAltDown());
            editHolder.trimSelectedClip(originalClipRange.getStart(), snapped.time, false);
        }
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
        const auto trackID = trackDrag.trackID;
        const int sourceIndex = trackDrag.sourceIndex;
        const bool shouldCommit = trackDrag.active;
        if (shouldCommit)
            updateTrackDrag(event.y);
        const int insertionSlot = trackDrag.insertionSlot;
        clearTrackDrag();

        if (shouldCommit && insertionSlot >= 0)
        {
            const int targetIndex = insertionSlot > sourceIndex ? insertionSlot - 1 : insertionSlot;
            editHolder.reorderTrack(trackID, targetIndex);
        }
        return;
    }

    dragMode = DragMode::none;
    activeSnapGuide.reset();
    repaint();
}

void TimelineComponent::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (event.x <= trackHeaderWidth || event.y <= rulerHeight || findClipAt(event.getPosition()) != nullptr)
        return;
    const int trackIndex = getTrackFromY(event.y - rulerHeight);
    const auto raw = getTimeFromX(event.x - trackHeaderWidth);
    const auto start = resolveSnap(raw, SnapOperation::draw, nullptr,
                                   event.mods.isAltDown()).time;
    editHolder.createMidiClip(trackIndex, { start, tracktion::TimeDuration::fromSeconds(4.0) });
    activeSnapGuide.reset();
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
    else if (event.mods.isAltDown())
    {
        pixelsPerTrack = juce::jlimit(36.0, 140.0, pixelsPerTrack * (wheel.deltaY > 0.0f ? 1.1 : 1.0 / 1.1));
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
    repaint();
}

bool TimelineComponent::keyPressed(const juce::KeyPress& key)
{
    if (trackDrag.trackID.isValid() && key == juce::KeyPress::escapeKey)
    {
        clearTrackDrag();
        return true;
    }
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        return editHolder.deleteSelectedClip();
    if (key.getTextCharacter() == 's' || key.getTextCharacter() == 'S')
        return editHolder.splitSelectedClip(editHolder.getPosition());
    if (key.getTextCharacter() == 'd' || key.getTextCharacter() == 'D')
        return editHolder.duplicateSelectedClip();
    if (key.getTextCharacter() == 'x' || key.getTextCharacter() == 'X')
        return editHolder.crossfadeSelectedClip();
    if (key.getTextCharacter() == 'j' || key.getTextCharacter() == 'J')
    {
        editHolder.toggleTimelineSnap();
        return true;
    }
    if (key == juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0))
    {
        editHolder.undo();
        return true;
    }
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
    const auto rawPosition = getTimeFromX(x - trackHeaderWidth);
    auto position = resolveSnap(rawPosition, SnapOperation::drop, nullptr,
                                juce::ModifierKeys::getCurrentModifiersRealtime().isAltDown()).time;
    for (const auto& path : files)
    {
        const juce::File file(path);
        const auto extension = file.getFileExtension().toLowerCase();
        if ((extension == ".mid" || extension == ".midi") && editHolder.getEdit() != nullptr)
        {
            const auto tracks = editHolder.getAudioTracks();
            if (juce::isPositiveAndBelow(trackIndex, tracks.size()))
                editHolder.selectTrack(tracks[trackIndex]->itemID);
        }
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
    pixelsPerTrack = ppTrack;
    verticalOffsetPixels = juce::jlimit(0.0, getMaxVerticalOffset(), verticalOffsetPixels);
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
                if (clip == sourceClip)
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

juce::Rectangle<int> TimelineComponent::getClipBounds(const te::Clip& clip, int trackIndex) const
{
    const auto x1 = trackHeaderWidth + getXFromTime(clip.getPosition().getStart());
    const auto x2 = trackHeaderWidth + getXFromTime(clip.getPosition().getEnd());
    const auto y = rulerHeight + static_cast<int>(trackIndex * pixelsPerTrack - verticalOffsetPixels);
    return { x1, y, juce::jmax(1, x2 - x1), static_cast<int>(pixelsPerTrack) };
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
    return getTrackHeaderBounds(trackIndex).removeFromBottom(27).removeFromRight(88);
}

juce::Rectangle<int> TimelineComponent::getToolButtonBounds(int toolIndex) const
{
    constexpr int toolCount = 5;
    constexpr int margin = 4;
    const int availableWidth = trackHeaderWidth - margin * 2;
    const int left = margin + toolIndex * availableWidth / toolCount;
    const int right = margin + (toolIndex + 1) * availableWidth / toolCount;
    return juce::Rectangle<int>(left, 3, right - left, 24).reduced(1, 0);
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

void TimelineComponent::drawTimeRuler(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour(EmberColours::graphite);
    g.fillRect(bounds);

    g.setColour(EmberColours::coal);
    g.fillRect(bounds.removeFromLeft(trackHeaderWidth));
    const std::array<juce::String, 5> tools { "SEL", "RNG", "DRW", "CUT", "MUT" };
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::bold)));
    for (int index = 0; index < static_cast<int>(tools.size()); ++index)
    {
        const auto toolBounds = getToolButtonBounds(index);
        g.setColour(index == static_cast<int>(activeTool) ? EmberColours::ember : EmberColours::smoke);
        g.fillRoundedRectangle(toolBounds.toFloat(), 2.0f);
        g.setColour(index == static_cast<int>(activeTool) ? EmberColours::soot : EmberColours::bone);
        g.drawText(tools[static_cast<size_t>(index)], toolBounds, juce::Justification::centred);
    }

    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 10.0f, juce::Font::plain)));
    for (const auto& line : buildGridLines())
    {
        const auto x = trackHeaderWidth + getXFromTime(line.time);
        if (x < trackHeaderWidth || x > getWidth())
            continue;
        const auto height = line.level == 2 ? 16 : line.level == 1 ? 10 : 6;
        g.setColour(line.level == 2 ? EmberColours::bone.withAlpha(0.72f)
                    : line.level == 1 ? EmberColours::mutedBone.withAlpha(0.52f)
                                      : EmberColours::mutedBone.withAlpha(0.30f));
        g.drawVerticalLine(x, static_cast<float>(rulerHeight - height), static_cast<float>(rulerHeight));
        if (line.label.isNotEmpty())
            g.drawText(line.label, x + 4, 1, 72, rulerHeight - 4, juce::Justification::centredLeft);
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

    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    auto audioTracks = editHolder.getAudioTracks();
    int trackIndex = 0;

    for (auto* track : audioTracks)
    {
        const auto trackBounds = getTrackHeaderBounds(trackIndex);

        const bool selected = track->itemID == editHolder.getSelectedTrackID();
        g.setColour(selected ? EmberColours::smoke.brighter(0.08f) : EmberColours::smoke);
        g.fillRect(trackBounds);
        g.setColour(EmberColours::smoke.brighter(0.15f));
        g.drawRect(trackBounds, 1);

        g.setColour(EmberColours::bone);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.setColour(editHolder.getTrackColour(track->itemID));
        g.fillRect(trackBounds.getX(), trackBounds.getY(), 4, trackBounds.getHeight());
        g.setColour(EmberColours::bone);
        g.drawText(track->getName(), getTrackNameBounds(trackIndex), juce::Justification::centredLeft);
        auto controls = getTrackControlsBounds(trackIndex);
        const std::array<juce::String, 3> labels { "M", "S", "R" };
        const std::array<bool, 3> states { track->isMuted(false), track->isSolo(false), editHolder.isTrackArmed(trackIndex) };
        for (int control = 0; control < 3; ++control)
        {
            auto button = controls.removeFromLeft(28).reduced(2);
            g.setColour(states[static_cast<size_t>(control)] ? (control == 2 ? EmberColours::record : EmberColours::ember)
                                                             : EmberColours::coal);
            g.fillRoundedRectangle(button.toFloat(), 2.0f);
            g.setColour(EmberColours::bone);
            g.drawText(labels[static_cast<size_t>(control)], button, juce::Justification::centred);
        }

        if (trackDrag.active && track->itemID == trackDrag.trackID)
        {
            g.setColour(EmberColours::soot.withAlpha(0.58f));
            g.fillRect(trackBounds);
        }

        trackIndex++;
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

    auto audioTracks = editHolder.getAudioTracks();
    int trackIndex = 0;

    for (auto* track : audioTracks)
    {
        auto trackY = static_cast<int>(trackIndex * pixelsPerTrack - verticalOffsetPixels);
        auto trackHeight = static_cast<int>(pixelsPerTrack);

        for (auto* clip : track->getClips())
        {
            auto clipStart = clip->getPosition().getStart();
            auto clipEnd = clip->getPosition().getEnd();

            auto x1 = getXFromTime(clipStart) - bounds.getX();
            auto x2 = getXFromTime(clipEnd) - bounds.getX();

            auto clipBounds = juce::Rectangle<int>(
                x1 + bounds.getX(),
                trackY + bounds.getY(),
                x2 - x1,
                trackHeight);

            if (clipBounds.intersects(bounds))
            {
                auto isAudio = dynamic_cast<te::WaveAudioClip*>(clip) != nullptr;
                auto colour = isAudio ? EmberColours::sage : EmberColours::ember;
                if (clip->isMuted())
                    colour = EmberColours::mutedBone.darker(0.25f);

                g.setColour(colour.withAlpha(0.7f));
                g.fillRect(clipBounds.reduced(1));
                if (auto* wave = dynamic_cast<te::WaveAudioClip*>(clip))
                    if (auto* thumbnail = getThumbnail(*wave); thumbnail != nullptr && thumbnail->getTotalLength() > 0.0)
                    {
                        const double sourceStart = wave->getPosition().getOffset().inSeconds();
                        const double sourceEnd = juce::jmin(thumbnail->getTotalLength(),
                            sourceStart + wave->getPosition().getLength().inSeconds());
                        g.setColour(EmberColours::bone.withAlpha(0.56f));
                        thumbnail->drawChannels(g, clipBounds.reduced(3), sourceStart, sourceEnd, 0.85f);
                    }
                g.setColour(colour);
                g.drawRect(clipBounds.reduced(1), clip->itemID == editHolder.getSelectedClipID() ? 3 : 1);

                if (auto* audio = dynamic_cast<te::AudioClipBase*>(clip))
                {
                    g.setColour(EmberColours::ember);
                    const auto fadeInX = clipBounds.getX() + static_cast<int>(audio->getFadeIn().inSeconds() * pixelsPerSecond);
                    const auto fadeOutX = clipBounds.getRight() - static_cast<int>(audio->getFadeOut().inSeconds() * pixelsPerSecond);
                    g.drawLine(static_cast<float>(clipBounds.getX()), static_cast<float>(clipBounds.getBottom()),
                               static_cast<float>(fadeInX), static_cast<float>(clipBounds.getY()), 1.5f);
                    g.drawLine(static_cast<float>(fadeOutX), static_cast<float>(clipBounds.getY()),
                               static_cast<float>(clipBounds.getRight()), static_cast<float>(clipBounds.getBottom()), 1.5f);
                    const auto handleAlpha = clip->itemID == editHolder.getSelectedClipID() ? 1.0f : 0.62f;
                    g.setColour(EmberColours::bone.withAlpha(handleAlpha));
                    g.fillRoundedRectangle(static_cast<float>(fadeInX - 3), static_cast<float>(clipBounds.getY() + 2),
                                           6.0f, 6.0f, 1.5f);
                    g.fillRoundedRectangle(static_cast<float>(fadeOutX - 3), static_cast<float>(clipBounds.getY() + 2),
                                           6.0f, 6.0f, 1.5f);
                }

                g.setColour(juce::Colours::white);
                g.setFont(juce::Font(juce::FontOptions(10.0f)));
                g.drawText(clip->getName(), clipBounds.reduced(3), juce::Justification::centredLeft);
            }
        }

        trackIndex++;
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

void TimelineComponent::selectToolAt(int x)
{
    for (int index = 0; index < 5; ++index)
    {
        const auto bounds = getToolButtonBounds(index);
        if (x >= bounds.getX() && x < bounds.getRight())
        {
            activeTool = static_cast<Tool>(index);
            repaint(0, 0, trackHeaderWidth, rulerHeight);
            return;
        }
    }
}
