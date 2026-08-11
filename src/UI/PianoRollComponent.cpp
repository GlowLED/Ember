#include "PianoRollComponent.h"
#include "EmberLookAndFeel.h"

PianoRollComponent::PianoRollComponent(EditHolder& holder)
    : editHolder(holder)
{
    setTitle("Piano Roll MIDI editor");
    editHolder.addListener(this);
}

PianoRollComponent::~PianoRollComponent()
{
    editHolder.removeListener(this);
}

void PianoRollComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::graphite);
    drawToolbar(g);
    auto* clip = dynamic_cast<te::MidiClip*>(editHolder.getSelectedClip());
    if (clip == nullptr)
    {
        g.setColour(EmberColours::mutedBone);
        g.setFont(juce::Font(juce::FontOptions("Atkinson Hyperlegible", 14.0f, juce::Font::plain)));
        g.drawText("Select a MIDI clip to edit notes", getLocalBounds(), juce::Justification::centred);
        g.setColour(EmberColours::smoke);
        g.drawHorizontalLine(0, 0.0f, static_cast<float>(getWidth()));
        return;
    }

    const int noteAreaHeight = juce::jmax(0, getHeight() - controllerLaneHeight);
    const int displayedNotes = juce::jmin(visibleNotes,
        static_cast<int>((noteAreaHeight - toolbarHeight) / pixelsPerNote));
    for (int row = 0; row < displayedNotes; ++row)
    {
        const int pitch = topPitch - row;
        const int y = toolbarHeight + static_cast<int>(row * pixelsPerNote);
        const bool black = pitch % 12 == 1 || pitch % 12 == 3 || pitch % 12 == 6 || pitch % 12 == 8 || pitch % 12 == 10;
        g.setColour(black ? EmberColours::graphite.darker(0.18f) : EmberColours::graphite);
        g.fillRect(keyboardWidth, y, getWidth() - keyboardWidth, static_cast<int>(pixelsPerNote));
        g.setColour(EmberColours::smoke);
        g.drawHorizontalLine(y, 0.0f, static_cast<float>(getWidth()));
        g.setColour(black ? EmberColours::smoke : EmberColours::bone);
        g.fillRect(0, y, black ? keyboardWidth - 14 : keyboardWidth, static_cast<int>(pixelsPerNote) - 1);
        if (pitch % 12 == 0)
        {
            g.setColour(EmberColours::soot);
            g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 8.0f, juce::Font::plain)));
            g.drawText("C" + juce::String(pitch / 12 - 1), 3, y, keyboardWidth - 5, static_cast<int>(pixelsPerNote), juce::Justification::centredLeft);
        }
    }

    for (int beat = 0; keyboardWidth + beat * pixelsPerBeat < getWidth(); ++beat)
    {
        g.setColour(beat % 4 == 0 ? EmberColours::smoke.brighter(0.25f) : EmberColours::smoke);
        const float x = static_cast<float>(keyboardWidth + beat * pixelsPerBeat);
        g.drawVerticalLine(static_cast<int>(x), static_cast<float>(toolbarHeight),
                           static_cast<float>(noteAreaHeight));
    }

    for (auto* note : clip->getSequence().getNotes())
    {
        const int row = topPitch - note->getNoteNumber();
        if (!juce::isPositiveAndBelow(row, displayedNotes))
            continue;
        auto bounds = getNoteBounds(*note).reduced(1);
        const bool selected = note->getNoteNumber() == selectedPitch
            && std::abs(note->getStartBeat().inBeats() - selectedStartBeat) < 0.0001;
        auto noteColour = selected ? EmberColours::sage : EmberColours::ember;
        if (note->isMute())
            noteColour = noteColour.withSaturation(0.2f).darker(0.25f);
        g.setColour(noteColour.withAlpha(note->isMute() ? 0.45f : 0.78f));
        g.fillRoundedRectangle(bounds.toFloat(), 2.0f);
        g.setColour((selected ? EmberColours::sage : EmberColours::ember).brighter(0.35f));
        g.drawRoundedRectangle(bounds.toFloat(), 2.0f, 1.0f);
    }

    const auto lane = juce::Rectangle<int>(0, noteAreaHeight, getWidth(), controllerLaneHeight);
    g.setColour(EmberColours::graphite.darker(0.2f));
    g.fillRect(lane);
    g.setColour(EmberColours::smoke.brighter(0.2f));
    g.drawHorizontalLine(noteAreaHeight, 0.0f, static_cast<float>(getWidth()));
    g.setColour(EmberColours::mutedBone);
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::plain)));
    g.drawText("CC 1 MOD", 5, noteAreaHeight, keyboardWidth - 8, controllerLaneHeight, juce::Justification::centredLeft);
    for (auto* controller : clip->getSequence().getControllerEvents())
    {
        if (controller->getType() != 1)
            continue;
        const float x = static_cast<float>(keyboardWidth + controller->getBeatPosition().inBeats() * pixelsPerBeat);
        const float y = static_cast<float>(lane.getBottom() - 3)
            - static_cast<float>(controller->getControllerValue()) / 127.0f * static_cast<float>(controllerLaneHeight - 6);
        g.setColour(EmberColours::sage);
        g.drawLine(x, static_cast<float>(lane.getBottom() - 3), x, y, 2.0f);
        g.fillEllipse(x - 3.0f, y - 3.0f, 6.0f, 6.0f);
    }

    g.setColour(EmberColours::smoke);
    g.drawHorizontalLine(0, 0.0f, static_cast<float>(getWidth()));
}

void PianoRollComponent::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (event.y < toolbarHeight || event.x < keyboardWidth || event.y >= getHeight() - controllerLaneHeight
        || findNoteAt(event.getPosition()) != nullptr)
        return;
    const auto beat = std::round(beatFromX(event.x) * 4.0) / 4.0;
    editHolder.addMidiNote(pitchFromY(event.y), beat, 0.25, 96);
}

void PianoRollComponent::mouseDown(const juce::MouseEvent& event)
{
    if (event.y < toolbarHeight)
    {
        const std::array<ProjectTool, 7> tools {
            ProjectTool::object, ProjectTool::draw, ProjectTool::erase, ProjectTool::split,
            ProjectTool::glue, ProjectTool::mute, ProjectTool::zoom
        };
        const int index = event.x / 64;
        if (juce::isPositiveAndBelow(index, static_cast<int>(tools.size())))
        {
            activeTool = tools[static_cast<size_t>(index)];
            repaint();
        }
        return;
    }
    if (event.y >= getHeight() - controllerLaneHeight && event.x >= keyboardWidth)
    {
        const int value = juce::jlimit(0, 127,
            static_cast<int>(127.0f * (getHeight() - 3 - event.y) / static_cast<float>(controllerLaneHeight - 6)));
        editHolder.setMidiControllerValue(1, std::round(beatFromX(event.x) * 4.0) / 4.0, value);
        return;
    }
    if (auto* note = findNoteAt(event.getPosition()))
    {
        selectedPitch = note->getNoteNumber();
        selectedStartBeat = note->getStartBeat().inBeats();
        selectedLengthBeats = note->getLengthBeats().inBeats();
        selectedVelocity = note->getVelocity();
        const auto bounds = getNoteBounds(*note);
        if (activeTool == ProjectTool::erase)
        {
            editHolder.removeMidiNoteAt(selectedPitch, selectedStartBeat);
            selectedPitch = -1;
            return;
        }
        if (activeTool == ProjectTool::split)
        {
            editHolder.splitMidiNote(selectedPitch, selectedStartBeat,
                                     std::round(beatFromX(event.x) * 4.0) / 4.0);
            return;
        }
        if (activeTool == ProjectTool::glue)
        {
            editHolder.glueMidiNote(selectedPitch, selectedStartBeat);
            return;
        }
        if (activeTool == ProjectTool::mute)
        {
            editHolder.setMidiNoteMuted(selectedPitch, selectedStartBeat, !note->isMute());
            return;
        }
        if (activeTool == ProjectTool::zoom)
        {
            pixelsPerBeat = juce::jlimit(20.0, 600.0,
                pixelsPerBeat * (event.mods.isAltDown() ? 0.72 : 1.38));
            repaint();
            return;
        }
        noteDragMode = event.x >= bounds.getRight() - 6 ? NoteDragMode::resize : NoteDragMode::move;
        if (event.mods.isRightButtonDown())
        {
            editHolder.removeMidiNoteAt(selectedPitch, selectedStartBeat);
            selectedPitch = -1;
            noteDragMode = NoteDragMode::none;
        }
        repaint();
        return;
    }
    if (activeTool == ProjectTool::draw && event.x >= keyboardWidth
        && event.y < getHeight() - controllerLaneHeight)
    {
        editHolder.addMidiNote(pitchFromY(event.y),
            std::round(beatFromX(event.x) * 4.0) / 4.0, 0.25, 96);
        return;
    }
    const int pitch = pitchFromY(event.y);
    if (event.mods.isRightButtonDown())
        editHolder.removeMidiNoteAt(pitch, beatFromX(event.x));
    else if (event.x < keyboardWidth)
        editHolder.addMidiNote(pitch, beatFromX(keyboardWidth), 0.25, 96);
}

void PianoRollComponent::mouseDrag(const juce::MouseEvent& event)
{
    if (noteDragMode == NoteDragMode::none || selectedPitch < 0)
        return;
    const double snappedBeat = std::round(beatFromX(event.x) * 4.0) / 4.0;
    const int oldPitch = selectedPitch;
    const double oldStart = selectedStartBeat;
    int newPitch = selectedPitch;
    double newStart = selectedStartBeat;
    double newLength = selectedLengthBeats;
    if (noteDragMode == NoteDragMode::resize)
        newLength = juce::jmax(0.25, snappedBeat - selectedStartBeat);
    else
    {
        newPitch = pitchFromY(event.y);
        newStart = snappedBeat;
    }
    if (editHolder.editMidiNote(oldPitch, oldStart, newPitch, newStart, newLength))
    {
        selectedPitch = newPitch;
        selectedStartBeat = newStart;
        selectedLengthBeats = newLength;
    }
}

void PianoRollComponent::mouseUp(const juce::MouseEvent&)
{
    noteDragMode = NoteDragMode::none;
}

void PianoRollComponent::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if (auto* note = findNoteAt(event.getPosition()))
    {
        const int velocity = juce::jlimit(1, 127, note->getVelocity() + (wheel.deltaY > 0.0f ? 5 : -5));
        if (editHolder.editMidiNote(note->getNoteNumber(), note->getStartBeat().inBeats(),
                                    note->getNoteNumber(), note->getStartBeat().inBeats(),
                                    note->getLengthBeats().inBeats(), velocity))
            selectedVelocity = velocity;
    }
}

int PianoRollComponent::pitchFromY(int y) const
{
    return juce::jlimit(0, 127, topPitch - static_cast<int>((y - toolbarHeight) / pixelsPerNote));
}

double PianoRollComponent::beatFromX(int x) const
{
    return juce::jmax(0.0, (x - keyboardWidth) / pixelsPerBeat);
}

juce::Rectangle<int> PianoRollComponent::getNoteBounds(const te::MidiNote& note) const
{
    const int x = keyboardWidth + static_cast<int>(note.getStartBeat().inBeats() * pixelsPerBeat);
    const int width = juce::jmax(5, static_cast<int>(note.getLengthBeats().inBeats() * pixelsPerBeat));
    const int y = toolbarHeight + static_cast<int>((topPitch - note.getNoteNumber()) * pixelsPerNote);
    return { x, y, width, static_cast<int>(pixelsPerNote) };
}

te::MidiNote* PianoRollComponent::findNoteAt(juce::Point<int> point) const
{
    auto* clip = dynamic_cast<te::MidiClip*>(editHolder.getSelectedClip());
    if (clip == nullptr || point.y < toolbarHeight || point.x < keyboardWidth
        || point.y >= getHeight() - controllerLaneHeight)
        return nullptr;
    for (auto* note : clip->getSequence().getNotes())
        if (getNoteBounds(*note).contains(point))
            return note;
    return nullptr;
}

void PianoRollComponent::drawToolbar(juce::Graphics& g)
{
    const std::array<juce::String, 7> labels { "Object", "Draw", "Erase", "Split", "Glue", "Mute", "Zoom" };
    const std::array<ProjectTool, 7> tools {
        ProjectTool::object, ProjectTool::draw, ProjectTool::erase, ProjectTool::split,
        ProjectTool::glue, ProjectTool::mute, ProjectTool::zoom
    };
    g.setColour(EmberColours::coal);
    g.fillRect(0, 0, getWidth(), toolbarHeight);
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::bold)));
    for (size_t index = 0; index < labels.size(); ++index)
    {
        const juce::Rectangle<int> bounds(static_cast<int>(index) * 64 + 2, 3, 60, 23);
        g.setColour(tools[index] == activeTool ? EmberColours::ember : EmberColours::smoke);
        g.fillRoundedRectangle(bounds.toFloat(), 2.0f);
        g.setColour(tools[index] == activeTool ? EmberColours::soot : EmberColours::bone);
        g.drawText(labels[index], bounds, juce::Justification::centred);
    }
}
