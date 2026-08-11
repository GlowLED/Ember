#include "AudioEditorComponent.h"
#include "EmberLookAndFeel.h"

AudioEditorComponent::AudioEditorComponent(EditHolder& holder)
    : editHolder(holder)
{
    setTitle("Audio clip editor");
    auto& engine = editHolder.getEngine().getEngine();
    thumbnail = std::make_unique<juce::AudioThumbnail>(256,
        engine.getAudioFileFormatManager().readFormatManager,
        engine.getAudioFileManager().getAudioThumbnailCache());
    thumbnail->addChangeListener(this);

    for (auto* button : { &previousTake, &nextTake, &compButton, &splitButton, &useTakeButton })
        addAndMakeVisible(*button);

    previousTake.onClick = [this] { editHolder.cycleSelectedTake(); };
    nextTake.onClick = [this] { editHolder.cycleSelectedTake(); };
    compButton.onClick = [this] { editHolder.createCompForSelectedClip(); };
    splitButton.onClick = [this] { editHolder.splitCompAtPlayhead(); };
    useTakeButton.onClick = [this] { editHolder.useNextTakeForCompAtPlayhead(); };

    gainSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    gainSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 22);
    gainSlider.setRange(-60.0, 12.0, 0.1);
    gainSlider.setTextValueSuffix(" dB");
    gainSlider.setDoubleClickReturnValue(true, 0.0);
    gainSlider.onDragEnd = [this]
    {
        editHolder.setSelectedClipGain(static_cast<float>(gainSlider.getValue()));
    };
    addAndMakeVisible(gainLabel);
    addAndMakeVisible(gainSlider);

    editHolder.addListener(this);
    updateForSelection();
}

AudioEditorComponent::~AudioEditorComponent()
{
    editHolder.removeListener(this);
    if (thumbnail != nullptr)
        thumbnail->removeChangeListener(this);
}

void AudioEditorComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::graphite);
    auto* clip = dynamic_cast<te::WaveAudioClip*>(editHolder.getSelectedClip());
    auto waveformArea = getLocalBounds().withTrimmedTop(44).reduced(12, 10);

    if (clip == nullptr)
    {
        g.setColour(EmberColours::mutedBone);
        g.setFont(juce::Font(juce::FontOptions("Atkinson Hyperlegible", 13.0f, juce::Font::plain)));
        g.drawText("Select an audio clip to edit its waveform, gain, fades and takes",
                   waveformArea, juce::Justification::centred);
        return;
    }

    g.setColour(EmberColours::coal);
    g.fillRoundedRectangle(waveformArea.toFloat(), 3.0f);
    g.setColour(EmberColours::border);
    g.drawRoundedRectangle(waveformArea.toFloat(), 3.0f, 1.0f);

    if (thumbnail != nullptr && thumbnail->getTotalLength() > 0.0)
    {
        thumbnail->drawChannels(g, waveformArea.reduced(6), 0.0,
                                thumbnail->getTotalLength(), 1.0f);
    }
    else
    {
        g.setColour(EmberColours::mutedBone);
        g.drawText("Loading waveform…", waveformArea, juce::Justification::centred);
    }

    const auto fadeWidth = juce::jmin(56, waveformArea.getWidth() / 5);
    g.setColour(EmberColours::sage.withAlpha(0.75f));
    g.drawLine(static_cast<float>(waveformArea.getX()), static_cast<float>(waveformArea.getBottom()),
               static_cast<float>(waveformArea.getX() + fadeWidth), static_cast<float>(waveformArea.getY()), 2.0f);
    g.drawLine(static_cast<float>(waveformArea.getRight() - fadeWidth), static_cast<float>(waveformArea.getY()),
               static_cast<float>(waveformArea.getRight()), static_cast<float>(waveformArea.getBottom()), 2.0f);

    g.setColour(EmberColours::mutedBone);
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 10.0f, juce::Font::plain)));
    const auto takeText = "TAKE " + juce::String(clip->getCurrentTake() + 1)
        + " / " + juce::String(juce::jmax(1, clip->getNumTakes(true)));
    g.drawText(takeText, waveformArea.removeFromBottom(20).reduced(8, 0), juce::Justification::bottomRight);
}

void AudioEditorComponent::resized()
{
    auto controls = getLocalBounds().removeFromTop(44).reduced(8, 7);
    gainLabel.setBounds(controls.removeFromLeft(68));
    gainSlider.setBounds(controls.removeFromLeft(155));
    controls.removeFromLeft(8);
    for (auto* button : { &previousTake, &nextTake, &compButton, &splitButton, &useTakeButton })
    {
        const auto width = juce::jmax(84, button->getBestWidthForHeight(28));
        button->setBounds(controls.removeFromLeft(width).reduced(2, 0));
    }
}

void AudioEditorComponent::updateForSelection()
{
    auto* clip = dynamic_cast<te::WaveAudioClip*>(editHolder.getSelectedClip());
    const bool hasAudio = clip != nullptr;
    for (auto* button : { &previousTake, &nextTake, &compButton, &splitButton, &useTakeButton })
        button->setEnabled(hasAudio);
    gainSlider.setEnabled(hasAudio);

    if (clip == nullptr)
    {
        loadedClipID = {};
        thumbnail->clear();
        repaint();
        return;
    }

    if (loadedClipID != clip->itemID)
    {
        loadedClipID = clip->itemID;
        thumbnail->setSource(new juce::FileInputSource(clip->getOriginalFile()));
    }
    repaint();
}
