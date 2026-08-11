#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Engine/EditHolder.h"

class AudioPartEditorComponent : public juce::Component,
                                 private EditHolder::Listener
{
public:
    explicit AudioPartEditorComponent(EditHolder&);
    ~AudioPartEditorComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    EditHolder& editHolder;
    ProjectTool activeTool = ProjectTool::object;
    te::EditItemID selectedEventID;
    int dragStartX = 0;
    int dragStartY = 0;
    tracktion::TimePosition draggedEventStart;
    bool eventDragActive = false;
    bool dragCopyCreated = false;
    juce::Rectangle<int> localRange;
    double pixelsPerSecond = 110.0;
    std::array<juce::TextButton, 8> toolButtons {
        juce::TextButton("Object"), juce::TextButton("Range"), juce::TextButton("Split"),
        juce::TextButton("Glue"), juce::TextButton("Erase"), juce::TextButton("Zoom"),
        juce::TextButton("Mute"), juce::TextButton("Play")
    };

    te::ContainerClip* getPart() const;
    te::Clip* findEventAt(juce::Point<int>) const;
    juce::Rectangle<int> getEventBounds(const te::Clip&, int lane) const;
    void setTool(ProjectTool);
    void editChanged() override { repaint(); }
    void selectionChanged() override { selectedEventID = {}; repaint(); }
};
