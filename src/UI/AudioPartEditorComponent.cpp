#include "AudioPartEditorComponent.h"
#include "EmberLookAndFeel.h"

AudioPartEditorComponent::AudioPartEditorComponent(EditHolder& holder)
    : editHolder(holder)
{
    setTitle("Audio Part Editor");
    const std::array<ProjectTool, 8> tools {
        ProjectTool::object, ProjectTool::range, ProjectTool::split, ProjectTool::glue,
        ProjectTool::erase, ProjectTool::zoom, ProjectTool::mute, ProjectTool::play
    };
    for (size_t index = 0; index < toolButtons.size(); ++index)
    {
        addAndMakeVisible(toolButtons[index]);
        toolButtons[index].onClick = [this, tool = tools[index]] { setTool(tool); };
    }
    toolButtons[0].setToggleState(true, juce::dontSendNotification);
    editHolder.addListener(this);
}

AudioPartEditorComponent::~AudioPartEditorComponent()
{
    editHolder.removeListener(this);
}

te::ContainerClip* AudioPartEditorComponent::getPart() const
{
    return dynamic_cast<te::ContainerClip*>(editHolder.getSelectedClip());
}

void AudioPartEditorComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::graphite);
    auto area = getLocalBounds().withTrimmedTop(34);
    auto* part = getPart();
    if (part == nullptr)
    {
        g.setColour(EmberColours::mutedBone);
        g.drawText("Select an Audio Part to edit its Events", area, juce::Justification::centred);
        return;
    }

    g.setColour(EmberColours::coal);
    g.fillRect(area);
    g.setColour(EmberColours::border);
    for (int lane = 1; lane < 3; ++lane)
        g.drawHorizontalLine(area.getY() + lane * area.getHeight() / 3,
                             0.0f, static_cast<float>(getWidth()));
    for (int second = static_cast<int>(part->getPosition().getStart().inSeconds());
         second <= static_cast<int>(part->getPosition().getEnd().inSeconds()); ++second)
    {
        const int x = 12 + juce::roundToInt((second - part->getPosition().getStart().inSeconds())
                                            * pixelsPerSecond);
        g.setColour(EmberColours::border.withAlpha(0.45f));
        g.drawVerticalLine(x, static_cast<float>(area.getY()), static_cast<float>(area.getBottom()));
    }

    int lane = 0;
    for (auto* event : part->getClips())
    {
        const auto bounds = getEventBounds(*event, lane++ % 3);
        auto colour = editHolder.getTrackColour(part->getTrack()->itemID)
            .interpolatedWith(EmberColours::sage, 0.35f);
        if (event->isMuted())
            colour = colour.darker(0.35f).withSaturation(0.25f);
        g.setColour(colour.withAlpha(event->isMuted() ? 0.45f : 0.78f));
        g.fillRoundedRectangle(bounds.toFloat(), 3.0f);
        g.setColour(event->itemID == selectedEventID ? EmberColours::ember : EmberColours::bone.withAlpha(0.65f));
        g.drawRoundedRectangle(bounds.toFloat(), 3.0f, event->itemID == selectedEventID ? 2.0f : 1.0f);
        g.setColour(EmberColours::bone);
        g.drawFittedText(event->getName(), bounds.reduced(6, 2), juce::Justification::topLeft, 1);
    }
    if (!localRange.isEmpty())
    {
        g.setColour(EmberColours::sage.withAlpha(0.16f));
        g.fillRect(localRange);
        g.setColour(EmberColours::sage);
        g.drawRect(localRange, 1);
    }
}

void AudioPartEditorComponent::resized()
{
    auto row = getLocalBounds().removeFromTop(34).reduced(6, 4);
    for (auto& button : toolButtons)
        button.setBounds(row.removeFromLeft(68).reduced(1, 0));
}

void AudioPartEditorComponent::mouseDown(const juce::MouseEvent& event)
{
    auto* part = getPart();
    auto* child = findEventAt(event.getPosition());
    if (part == nullptr)
        return;
    if (activeTool == ProjectTool::range)
    {
        localRange = { event.x, event.y, 1, 1 };
        dragStartX = event.x;
        dragStartY = event.y;
        repaint();
        return;
    }
    if (child == nullptr)
        return;
    selectedEventID = child->itemID;
    const auto pointerTime = tracktion::TimePosition::fromSeconds(
        part->getPosition().getStart().inSeconds() + (event.x - 12) / pixelsPerSecond);
    if (activeTool == ProjectTool::split)
        editHolder.splitClipAt(child->itemID, pointerTime);
    else if (activeTool == ProjectTool::glue)
        editHolder.glueClipWithNext(child->itemID, event.mods.isAltDown());
    else if (activeTool == ProjectTool::erase)
        editHolder.eraseClipAndFollowing(child->itemID, event.mods.isAltDown());
    else if (activeTool == ProjectTool::mute)
        editHolder.setClipMuted(child->itemID, !child->isMuted());
    else if (activeTool == ProjectTool::play)
        editHolder.startAudition({ pointerTime, part->getPosition().getEnd() });
    else if (activeTool == ProjectTool::zoom)
        pixelsPerSecond = juce::jlimit(30.0, 900.0,
            pixelsPerSecond * (event.mods.isAltDown() ? 0.72 : 1.38));
    else if (activeTool == ProjectTool::object)
    {
        eventDragActive = true;
        dragCopyCreated = false;
        dragStartX = event.x;
        draggedEventStart = child->getPosition().getStart();
        editHolder.beginClipEditGesture(event.mods.isAltDown() ? "Copy Audio Event" : "Move Audio Event");
    }
    repaint();
}

void AudioPartEditorComponent::mouseDrag(const juce::MouseEvent& event)
{
    if (activeTool == ProjectTool::range && !localRange.isEmpty())
    {
        localRange = juce::Rectangle<int>::leftTopRightBottom(
            juce::jmin(dragStartX, event.x), juce::jmin(dragStartY, event.y),
            juce::jmax(dragStartX, event.x), juce::jmax(dragStartY, event.y));
        repaint();
        return;
    }
    if (!eventDragActive || selectedEventID.isInvalid())
        return;
    const auto delta = (event.x - dragStartX) / pixelsPerSecond;
    const auto unsnapped = juce::jmax(0.0, draggedEventStart.inSeconds() + delta);
    const auto newStart = tracktion::TimePosition::fromSeconds(std::round(unsnapped * 4.0) / 4.0);
    const bool shouldCopy = event.mods.isAltDown() && !dragCopyCreated;
    if (auto movedID = editHolder.moveClipInParent(selectedEventID, newStart, shouldCopy, false);
        movedID.isValid())
    {
        selectedEventID = movedID;
        dragCopyCreated = dragCopyCreated || shouldCopy;
    }
}

void AudioPartEditorComponent::mouseUp(const juce::MouseEvent&)
{
    eventDragActive = false;
    dragCopyCreated = false;
}

void AudioPartEditorComponent::mouseWheelMove(const juce::MouseEvent&,
                                               const juce::MouseWheelDetails& wheel)
{
    pixelsPerSecond = juce::jlimit(30.0, 900.0,
        pixelsPerSecond * (wheel.deltaY > 0.0f ? 1.12 : 1.0 / 1.12));
    repaint();
}

juce::Rectangle<int> AudioPartEditorComponent::getEventBounds(const te::Clip& event, int lane) const
{
    auto* part = getPart();
    if (part == nullptr)
        return {};
    const int top = 38;
    const int laneHeight = juce::jmax(18, (getHeight() - top - 4) / 3);
    const int x = 12 + juce::roundToInt((event.getPosition().getStart()
        - part->getPosition().getStart()).inSeconds() * pixelsPerSecond);
    const int width = juce::jmax(5, juce::roundToInt(event.getPosition().getLength().inSeconds()
                                                     * pixelsPerSecond));
    return { x, top + lane * laneHeight, width, laneHeight - 4 };
}

te::Clip* AudioPartEditorComponent::findEventAt(juce::Point<int> point) const
{
    auto* part = getPart();
    if (part == nullptr)
        return nullptr;
    int lane = 0;
    for (auto* event : part->getClips())
        if (getEventBounds(*event, lane++ % 3).contains(point))
            return event;
    return nullptr;
}

void AudioPartEditorComponent::setTool(ProjectTool tool)
{
    activeTool = tool;
    const std::array<ProjectTool, 8> tools {
        ProjectTool::object, ProjectTool::range, ProjectTool::split, ProjectTool::glue,
        ProjectTool::erase, ProjectTool::zoom, ProjectTool::mute, ProjectTool::play
    };
    for (size_t index = 0; index < toolButtons.size(); ++index)
        toolButtons[index].setToggleState(tools[index] == activeTool, juce::dontSendNotification);
    repaint();
}
