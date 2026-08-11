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
    const int displayedNotes = juce::jmin(visibleNotes, static_cast<int>(noteAreaHeight / pixelsPerNote));
    for (int row = 0; row < displayedNotes; ++row)
    {
        const int pitch = topPitch - row;
        const int y = static_cast<int>(row * pixelsPerNote);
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
        g.drawVerticalLine(static_cast<int>(x), 0.0f, static_cast<float>(noteAreaHeight));
    }

    for (auto* note : clip->getSequence().getNotes())
    {
        const int row = topPitch - note->getNoteNumber();
        if (!juce::isPositiveAndBelow(row, displayedNotes))
            continue;
        auto bounds = getNoteBounds(*note).reduced(1);
        const bool selected = note->getNoteNumber() == selectedPitch
            && std::abs(note->getStartBeat().inBeats() - selectedStartBeat) < 0.0001;
        g.setColour((selected ? EmberColours::sage : EmberColours::ember).withAlpha(0.78f));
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
    if (event.x < keyboardWidth || event.y >= getHeight() - controllerLaneHeight
        || findNoteAt(event.getPosition()) != nullptr)
        return;
    const auto beat = std::round(beatFromX(event.x) * 4.0) / 4.0;
    editHolder.addMidiNote(pitchFromY(event.y), beat, 0.25, 96);
}

void PianoRollComponent::mouseDown(const juce::MouseEvent& event)
{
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
    return juce::jlimit(0, 127, topPitch - static_cast<int>(y / pixelsPerNote));
}

double PianoRollComponent::beatFromX(int x) const
{
    return juce::jmax(0.0, (x - keyboardWidth) / pixelsPerBeat);
}

juce::Rectangle<int> PianoRollComponent::getNoteBounds(const te::MidiNote& note) const
{
    const int x = keyboardWidth + static_cast<int>(note.getStartBeat().inBeats() * pixelsPerBeat);
    const int width = juce::jmax(5, static_cast<int>(note.getLengthBeats().inBeats() * pixelsPerBeat));
    const int y = static_cast<int>((topPitch - note.getNoteNumber()) * pixelsPerNote);
    return { x, y, width, static_cast<int>(pixelsPerNote) };
}

te::MidiNote* PianoRollComponent::findNoteAt(juce::Point<int> point) const
{
    auto* clip = dynamic_cast<te::MidiClip*>(editHolder.getSelectedClip());
    if (clip == nullptr || point.x < keyboardWidth || point.y >= getHeight() - controllerLaneHeight)
        return nullptr;
    for (auto* note : clip->getSequence().getNotes())
        if (getNoteBounds(*note).contains(point))
            return note;
    return nullptr;
}
