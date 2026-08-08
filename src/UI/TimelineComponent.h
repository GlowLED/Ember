#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>
#include "../Engine/EditHolder.h"

class TimelineComponent : public juce::Component,
                          public juce::Timer,
                          private EditHolder::Listener,
                          public juce::FileDragAndDropTarget,
                          private juce::ChangeListener
{
public:
    TimelineComponent(EditHolder& editHolder);
    ~TimelineComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseDoubleClick(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void timerCallback() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    void setHorizontalZoom(double pixelsPerSecond);
    double getHorizontalZoom() const { return pixelsPerSecond; }

    void setVerticalZoom(double pixelsPerTrack);
    double getVerticalZoom() const { return pixelsPerTrack; }

private:
    EditHolder& editHolder;

    double pixelsPerSecond = 100.0;
    double pixelsPerTrack = 60.0;
    int trackHeaderWidth = 150;
    int rulerHeight = 30;
    enum class DragMode { none, move, trimStart, trimEnd, fadeIn, fadeOut };
    DragMode dragMode = DragMode::none;
    tracktion::TimePosition dragAnchorTime;
    tracktion::TimeRange originalClipRange;
    juce::AudioFormatManager audioFormatManager;
    juce::AudioThumbnailCache thumbnailCache { 64 };
    std::map<uint64_t, std::unique_ptr<juce::AudioThumbnail>> thumbnails;

    tracktion::TimePosition getTimeFromX(int x) const;
    int getXFromTime(tracktion::TimePosition time) const;
    int getTrackFromY(int y) const;

    void drawTimeRuler(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawTrackHeaders(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawClips(juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawPlayhead(juce::Graphics& g, juce::Rectangle<int> bounds);
    te::Clip* findClipAt(juce::Point<int> point) const;
    juce::Rectangle<int> getClipBounds(const te::Clip& clip, int trackIndex) const;
    juce::AudioThumbnail* getThumbnail(te::WaveAudioClip&);
    void changeListenerCallback(juce::ChangeBroadcaster*) override { repaint(); }
    void editChanged() override { repaint(); }
    void transportChanged() override { repaint(); }
    void selectionChanged() override { repaint(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TimelineComponent)
};
