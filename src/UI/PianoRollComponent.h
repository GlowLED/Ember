#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Engine/EditHolder.h"

class PianoRollComponent : public juce::Component,
                           private EditHolder::Listener
{
public:
    explicit PianoRollComponent(EditHolder&);
    ~PianoRollComponent() override;

    void paint(juce::Graphics&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    { return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group); }

private:
    EditHolder& editHolder;
    double pixelsPerBeat = 80.0;
    float pixelsPerNote = 12.0f;
    int keyboardWidth = 52;
    int topPitch = 84;
    int visibleNotes = 25;
    int controllerLaneHeight = 54;
    int toolbarHeight = 30;
    ProjectTool activeTool = ProjectTool::object;
    enum class NoteDragMode { none, move, resize };
    NoteDragMode noteDragMode = NoteDragMode::none;
    int selectedPitch = -1;
    int selectedVelocity = 96;
    double selectedStartBeat = 0.0;
    double selectedLengthBeats = 0.25;

    int pitchFromY(int y) const;
    double beatFromX(int x) const;
    te::MidiNote* findNoteAt(juce::Point<int>) const;
    juce::Rectangle<int> getNoteBounds(const te::MidiNote&) const;
    void drawToolbar(juce::Graphics&);
    void editChanged() override { repaint(); }
    void selectionChanged() override { repaint(); }
};
