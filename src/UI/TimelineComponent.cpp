#include "TimelineComponent.h"
#include "EmberLookAndFeel.h"
#include <array>

TimelineComponent::TimelineComponent(EditHolder& eh)
    : editHolder(eh)
{
    setTitle("Project timeline");
    setWantsKeyboardFocus(true);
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

    g.fillAll(EmberColours::soot);

    auto rulerBounds = bounds.removeFromTop(30);
    drawTimeRuler(g, rulerBounds);

    auto headerBounds = bounds.removeFromLeft(trackHeaderWidth);
    drawTrackHeaders(g, headerBounds);

    drawClips(g, bounds);
    drawPlayhead(g, bounds);
    drawOverview(g);
}

void TimelineComponent::resized()
{
}

void TimelineComponent::mouseDown(const juce::MouseEvent& event)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    grabKeyboardFocus();

    if (event.y < rulerHeight && event.mods.isLeftButtonDown())
    {
        if (event.x < trackHeaderWidth)
        {
            selectToolAt(event.x);
            return;
        }
        auto time = getTimeFromX(event.x - trackHeaderWidth);
        editHolder.setPosition(time);
        return;
    }

    if (event.x < trackHeaderWidth)
    {
        const int trackIndex = getTrackFromY(event.y - rulerHeight);
        auto tracks = te::getAudioTracks(*edit);
        if (juce::isPositiveAndBelow(trackIndex, tracks.size()))
        {
            editHolder.selectTrack(tracks[trackIndex]->itemID);
            const int controlX = event.x - (trackHeaderWidth - 88);
            if (controlX >= 0 && event.y % static_cast<int>(pixelsPerTrack) >= static_cast<int>(pixelsPerTrack) - 28)
            {
                if (controlX < 28) editHolder.toggleSelectedTrackMute();
                else if (controlX < 56) editHolder.toggleSelectedTrackSolo();
                else editHolder.toggleSelectedTrackArm();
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
            editHolder.splitSelectedClip(clickTime);
            return;
        }
        if (activeTool == Tool::mute)
        {
            editHolder.setSelectedClipMuted(!clip->isMuted());
            return;
        }
        originalClipRange = clip->getPosition().time;
        dragAnchorTime = clickTime;
        auto tracks = te::getAudioTracks(*edit);
        const int trackIndex = tracks.indexOf(dynamic_cast<te::AudioTrack*>(clip->getTrack()));
        const auto bounds = getClipBounds(*clip, trackIndex);
        constexpr int handle = 8;
        if (event.x <= bounds.getX() + handle)
            dragMode = event.mods.isAltDown() ? DragMode::fadeIn : DragMode::trimStart;
        else if (event.x >= bounds.getRight() - handle)
            dragMode = event.mods.isAltDown() ? DragMode::fadeOut : DragMode::trimEnd;
        else
            dragMode = DragMode::move;
    }
    else
    {
        if (activeTool == Tool::range)
        {
            rangeAnchor = getTimeFromX(event.x - trackHeaderWidth);
            dragMode = DragMode::range;
            editHolder.setLoopRange({ rangeAnchor, rangeAnchor + tracktion::TimeDuration::fromSeconds(0.01) });
            return;
        }
        if (activeTool == Tool::draw)
        {
            const int trackIndex = getTrackFromY(event.y - rulerHeight);
            const auto start = getTimeFromX(event.x - trackHeaderWidth);
            editHolder.createMidiClip(trackIndex, { start, tracktion::TimeDuration::fromSeconds(4.0) });
            return;
        }
        editHolder.clearSelection();
        editHolder.setPosition(getTimeFromX(event.x - trackHeaderWidth));
    }
}

void TimelineComponent::mouseDrag(const juce::MouseEvent& event)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    if (event.mods.isLeftButtonDown() && dragMode != DragMode::none)
    {
        const auto current = getTimeFromX(event.x - trackHeaderWidth);
        if (dragMode == DragMode::range)
        {
            const auto start = juce::jmin(rangeAnchor, current);
            const auto end = juce::jmax(rangeAnchor, current);
            if (end > start)
                editHolder.setLoopRange({ start, end });
            return;
        }
        const auto delta = current - dragAnchorTime;
        if (dragMode == DragMode::move)
            editHolder.moveSelectedClip(originalClipRange.getStart() + delta);
        else if (dragMode == DragMode::trimStart)
            editHolder.trimSelectedClip(current, originalClipRange.getEnd());
        else if (dragMode == DragMode::trimEnd)
            editHolder.trimSelectedClip(originalClipRange.getStart(), current);
        else if (auto* audio = dynamic_cast<te::AudioClipBase*>(editHolder.getSelectedClip()))
        {
            const auto length = originalClipRange.getLength();
            const auto fadeIn = dragMode == DragMode::fadeIn
                ? juce::jlimit(tracktion::TimeDuration(), length, current - originalClipRange.getStart())
                : audio->getFadeIn();
            const auto fadeOut = dragMode == DragMode::fadeOut
                ? juce::jlimit(tracktion::TimeDuration(), length, originalClipRange.getEnd() - current)
                : audio->getFadeOut();
            editHolder.setSelectedClipFades(fadeIn, fadeOut);
        }
    }
}

void TimelineComponent::mouseUp(const juce::MouseEvent&)
{
    dragMode = DragMode::none;
}

void TimelineComponent::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (event.x <= trackHeaderWidth || event.y <= rulerHeight || findClipAt(event.getPosition()) != nullptr)
        return;
    const int trackIndex = getTrackFromY(event.y - rulerHeight);
    const auto start = getTimeFromX(event.x - trackHeaderWidth);
    editHolder.createMidiClip(trackIndex, { start, tracktion::TimeDuration::fromSeconds(4.0) });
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
        verticalOffsetPixels = juce::jmax(0.0, verticalOffsetPixels - wheel.deltaY * 240.0);
    }
    repaint();
}

bool TimelineComponent::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        return editHolder.deleteSelectedClip();
    if (key.getTextCharacter() == 's' || key.getTextCharacter() == 'S')
        return editHolder.splitSelectedClip(editHolder.getPosition());
    if (key.getTextCharacter() == 'd' || key.getTextCharacter() == 'D')
        return editHolder.duplicateSelectedClip();
    if (key.getTextCharacter() == 'x' || key.getTextCharacter() == 'X')
        return editHolder.crossfadeSelectedClip();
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
    auto position = getTimeFromX(x - trackHeaderWidth);
    for (const auto& path : files)
    {
        const juce::File file(path);
        const auto extension = file.getFileExtension().toLowerCase();
        if ((extension == ".mid" || extension == ".midi") && editHolder.getEdit() != nullptr)
        {
            const auto tracks = te::getAudioTracks(*editHolder.getEdit());
            if (juce::isPositiveAndBelow(trackIndex, tracks.size()))
                editHolder.selectTrack(tracks[trackIndex]->itemID);
        }
        auto* clip = extension == ".mid" || extension == ".midi"
            ? static_cast<te::Clip*>(editHolder.importMidiFile(file, position))
            : static_cast<te::Clip*>(editHolder.importAudioFile(file, trackIndex, position));
        if (clip != nullptr)
            position = clip->getPosition().getEnd();
    }
}

void TimelineComponent::timerCallback()
{
    if (editHolder.isPlaying())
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
    repaint();
}

tracktion::TimePosition TimelineComponent::getTimeFromX(int x) const
{
    auto seconds = juce::jmax(0.0, horizontalOffsetSeconds + static_cast<double>(x) / pixelsPerSecond);
    return tracktion::TimePosition::fromSeconds(seconds);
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
    auto tracks = te::getAudioTracks(*edit);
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

void TimelineComponent::drawTimeRuler(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour(EmberColours::graphite);
    g.fillRect(bounds);

    g.setColour(EmberColours::mutedBone);
    g.setFont(juce::Font(juce::FontOptions(10.0f)));

    g.setColour(EmberColours::coal);
    g.fillRect(bounds.removeFromLeft(trackHeaderWidth));
    const std::array<juce::String, 5> tools { "SEL", "RNG", "DRW", "CUT", "MUT" };
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::bold)));
    for (int index = 0; index < static_cast<int>(tools.size()); ++index)
    {
        auto toolBounds = juce::Rectangle<int>(4 + index * 34, 3, 32, 24);
        g.setColour(index == static_cast<int>(activeTool) ? EmberColours::ember : EmberColours::smoke);
        g.fillRoundedRectangle(toolBounds.toFloat(), 2.0f);
        g.setColour(index == static_cast<int>(activeTool) ? EmberColours::soot : EmberColours::bone);
        g.drawText(tools[static_cast<size_t>(index)], toolBounds, juce::Justification::centred);
    }

    auto startTime = getTimeFromX(0);
    auto endTime = getTimeFromX(bounds.getWidth());

    auto majorInterval = 1.0;
    auto minorInterval = 0.25;

    if (pixelsPerSecond < 50)
    {
        majorInterval = 5.0;
        minorInterval = 1.0;
    }
    else if (pixelsPerSecond < 100)
    {
        majorInterval = 2.0;
        minorInterval = 0.5;
    }

    auto startBeat = std::floor(startTime.inSeconds() / minorInterval) * minorInterval;
    for (auto time = startBeat; time <= endTime.inSeconds(); time += minorInterval)
    {
        auto pos = tracktion::TimePosition::fromSeconds(time);
        auto x = trackHeaderWidth + getXFromTime(pos);

        bool isMajor = (std::fmod(time, majorInterval) < 0.001);
        auto lineHeight = isMajor ? 15 : 8;

        g.drawLine(static_cast<float>(x), static_cast<float>(bounds.getBottom() - lineHeight),
                   static_cast<float>(x), static_cast<float>(bounds.getBottom()), 1);

        if (isMajor)
        {
            auto minutes = static_cast<int>(time / 60.0);
            auto seconds = std::fmod(time, 60.0);
            auto text = juce::String(minutes) + ":" + juce::String(seconds, 1).paddedLeft('0', 4);
            g.drawText(text, x + 2, bounds.getY(), 50, bounds.getHeight(), juce::Justification::centredLeft);
        }
    }
}

void TimelineComponent::drawTrackHeaders(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour(EmberColours::graphite);
    g.fillRect(bounds);

    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    auto audioTracks = te::getAudioTracks(*edit);
    int trackIndex = 0;

    for (auto* track : audioTracks)
    {
        auto trackBounds = juce::Rectangle<int>(
            bounds.getX(),
            bounds.getY() + static_cast<int>(trackIndex * pixelsPerTrack - verticalOffsetPixels),
            bounds.getWidth(),
            static_cast<int>(pixelsPerTrack));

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
        g.drawText(track->getName(), trackBounds.reduced(10, 3).removeFromTop(24), juce::Justification::centredLeft);
        auto controls = trackBounds.removeFromBottom(27).removeFromRight(88);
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

        trackIndex++;
    }
}

void TimelineComponent::drawClips(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    auto* edit = editHolder.getEdit();
    if (edit == nullptr)
        return;

    auto audioTracks = te::getAudioTracks(*edit);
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
    }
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
    for (auto* track : te::getAudioTracks(*edit))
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
    const int index = (x - 4) / 34;
    if (juce::isPositiveAndBelow(index, 5))
    {
        activeTool = static_cast<Tool>(index);
        repaint(0, 0, trackHeaderWidth, rulerHeight);
    }
}
