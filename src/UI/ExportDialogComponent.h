#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Engine/EditHolder.h"

class ExportDialogComponent : public juce::Component,
                              private juce::Timer
{
public:
    explicit ExportDialogComponent(EditHolder&);
    ~ExportDialogComponent() override = default;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    EditHolder& editHolder;
    juce::Label heading { {}, "EXPORT AUDIO" };
    juce::Label rangeLabel { {}, "RANGE" }, sourceLabel { {}, "SOURCE" };
    juce::Label rateLabel { {}, "SAMPLE RATE" }, depthLabel { {}, "BIT DEPTH" };
    juce::Label channelsLabel { {}, "CHANNELS" }, tailLabel { {}, "TAIL" };
    juce::Label folderLabel { {}, "DESTINATION" }, nameLabel { {}, "FILE NAME" };
    juce::ComboBox rangeBox, sourceBox, rateBox, depthBox, channelsBox;
    juce::Slider tailSlider;
    juce::ToggleButton ditherButton { "Dither" };
    juce::ToggleButton masterEffectsButton { "Include Master FX" };
    juce::TextEditor folderEditor, nameEditor;
    juce::TextButton browseButton { "Choose…" };
    juce::TextButton renderButton { "Start render" };
    juce::TextButton cancelButton { "Cancel render" };
    juce::TextButton revealButton { "Open folder" };
    juce::Label statusLabel;
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };

    void timerCallback() override;
    void chooseFolder();
    void startRender();
    RenderRequest makeRequest() const;
};

