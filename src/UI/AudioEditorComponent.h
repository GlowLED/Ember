#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "../Engine/EditHolder.h"

class AudioEditorComponent : public juce::Component,
                             private EditHolder::Listener,
                             private juce::ChangeListener
{
public:
    explicit AudioEditorComponent(EditHolder&);
    ~AudioEditorComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    { return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group); }

private:
    EditHolder& editHolder;
    std::unique_ptr<juce::AudioThumbnail> thumbnail;
    te::EditItemID loadedClipID;
    juce::TextButton previousTake { "Previous take" };
    juce::TextButton nextTake { "Next take" };
    juce::TextButton compButton { "Create comp" };
    juce::TextButton splitButton { "Split at playhead" };
    juce::TextButton useTakeButton { "Use next take" };
    juce::Slider gainSlider;
    juce::Label gainLabel { {}, "CLIP GAIN" };
    juce::TextButton rangeTool { "Range" };
    juce::TextButton zoomTool { "Zoom" };
    juce::TextButton playTool { "Play" };
    juce::TextButton snapZeroCrossing { "Zero Cross" };
    ProjectTool activeTool = ProjectTool::range;
    juce::Range<double> sampleRange;
    double horizontalZoom = 1.0;
    double horizontalOffset = 0.0;
    bool draggingRange = false;
    double rangeAnchor = 0.0;

    void updateForSelection();
    juce::Rectangle<int> getWaveformArea() const;
    double normalisedTimeAt(int x) const;
    void editChanged() override { updateForSelection(); }
    void selectionChanged() override { updateForSelection(); }
    void changeListenerCallback(juce::ChangeBroadcaster*) override { repaint(); }
};
