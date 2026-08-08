#include "TimelineComponent.h"
#include "EmberLookAndFeel.h"

TimelineComponent::TimelineComponent(EditHolder& eh)
    : editHolder(eh)
{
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

    g.fillAll(juce::Colour(0xff1e1e2e));

    auto rulerBounds = bounds.removeFromTop(30);
    drawTimeRuler(g, rulerBounds);

    auto headerBounds = bounds.removeFromLeft(trackHeaderWidth);
    drawTrackHeaders(g, headerBounds);

    drawClips(g, bounds);
    drawPlayhead(g, bounds);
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
        auto time = getTimeFromX(event.x);
        editHolder.setPosition(time);
        return;
    }

    if (event.x < trackHeaderWidth)
    {
        const int trackIndex = getTrackFromY(event.y - rulerHeight);
        auto tracks = te::getAudioTracks(*edit);
        if (juce::isPositiveAndBelow(trackIndex, tracks.size()))
            editHolder.selectTrack(tracks[trackIndex]->itemID);
        return;
    }

    if (auto* clip = findClipAt(event.getPosition()))
    {
        editHolder.selectClip(clip->itemID);
        originalClipRange = clip->getPosition().time;
        dragAnchorTime = getTimeFromX(event.x - trackHeaderWidth);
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
    auto seconds = juce::jmax(0.0, static_cast<double>(x) / pixelsPerSecond);
    return tracktion::TimePosition::fromSeconds(seconds);
}

juce::Rectangle<int> TimelineComponent::getClipBounds(const te::Clip& clip, int trackIndex) const
{
    const auto x1 = trackHeaderWidth + getXFromTime(clip.getPosition().getStart());
    const auto x2 = trackHeaderWidth + getXFromTime(clip.getPosition().getEnd());
    const auto y = rulerHeight + static_cast<int>(trackIndex * pixelsPerTrack);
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
    return static_cast<int>(time.inSeconds() * pixelsPerSecond);
}

int TimelineComponent::getTrackFromY(int y) const
{
    return static_cast<int>(y / pixelsPerTrack);
}

void TimelineComponent::drawTimeRuler(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour(juce::Colour(0xff2d2d3d));
    g.fillRect(bounds);

    g.setColour(juce::Colour(0xff808090));
    g.setFont(juce::Font(juce::FontOptions(10.0f)));

    auto startTime = getTimeFromX(bounds.getX());
    auto endTime = getTimeFromX(bounds.getRight());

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
        auto x = getXFromTime(pos);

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
    g.setColour(juce::Colour(0xff252535));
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
            bounds.getY() + static_cast<int>(trackIndex * pixelsPerTrack),
            bounds.getWidth(),
            static_cast<int>(pixelsPerTrack));

        g.setColour(juce::Colour(0xff353545));
        g.fillRect(trackBounds);
        g.setColour(juce::Colour(0xff505060));
        g.drawRect(trackBounds, 1);

        g.setColour(juce::Colour(0xffd0d0e0));
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.drawText(track->getName(), trackBounds.reduced(5, 0), juce::Justification::centredLeft);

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
        auto trackY = static_cast<int>(trackIndex * pixelsPerTrack);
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
                auto colour = isAudio ? juce::Colour(0xff4a90d9) : juce::Colour(0xff7b68ee);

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
                    g.setColour(juce::Colour(0xffd88a4b));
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
        g.setColour(juce::Colours::red);
        g.drawLine(static_cast<float>(x), static_cast<float>(bounds.getY()),
                   static_cast<float>(x), static_cast<float>(bounds.getBottom()), 2);
    }
}
