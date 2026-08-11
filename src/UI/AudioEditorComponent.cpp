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
    for (auto* button : { &rangeTool, &zoomTool, &playTool, &snapZeroCrossing })
        addAndMakeVisible(*button);
    rangeTool.setToggleState(true, juce::dontSendNotification);
    rangeTool.onClick = [this]
    {
        activeTool = ProjectTool::range;
        rangeTool.setToggleState(true, juce::dontSendNotification);
        zoomTool.setToggleState(false, juce::dontSendNotification);
        playTool.setToggleState(false, juce::dontSendNotification);
    };
    zoomTool.onClick = [this]
    {
        activeTool = ProjectTool::zoom;
        rangeTool.setToggleState(false, juce::dontSendNotification);
        zoomTool.setToggleState(true, juce::dontSendNotification);
        playTool.setToggleState(false, juce::dontSendNotification);
    };
    playTool.onClick = [this]
    {
        activeTool = ProjectTool::play;
        rangeTool.setToggleState(false, juce::dontSendNotification);
        zoomTool.setToggleState(false, juce::dontSendNotification);
        playTool.setToggleState(true, juce::dontSendNotification);
    };
    snapZeroCrossing.setClickingTogglesState(true);
    snapZeroCrossing.setToggleState(true, juce::dontSendNotification);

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
    auto waveformArea = getWaveformArea();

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
        const auto visible = 1.0 / horizontalZoom;
        const auto sourceStart = horizontalOffset * thumbnail->getTotalLength();
        const auto sourceEnd = juce::jmin(thumbnail->getTotalLength(),
            sourceStart + visible * thumbnail->getTotalLength());
        thumbnail->drawChannels(g, waveformArea.reduced(6), sourceStart, sourceEnd, 1.0f);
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

    if (!sampleRange.isEmpty())
    {
        const double visible = 1.0 / horizontalZoom;
        const int x1 = waveformArea.getX() + juce::roundToInt(
            (sampleRange.getStart() - horizontalOffset) / visible * waveformArea.getWidth());
        const int x2 = waveformArea.getX() + juce::roundToInt(
            (sampleRange.getEnd() - horizontalOffset) / visible * waveformArea.getWidth());
        auto selected = juce::Rectangle<int>::leftTopRightBottom(x1, waveformArea.getY(), x2,
                                                                  waveformArea.getBottom())
                            .getIntersection(waveformArea);
        g.setColour(EmberColours::ember.withAlpha(0.14f));
        g.fillRect(selected);
        g.setColour(EmberColours::ember.withAlpha(0.85f));
        g.drawRect(selected, 1);
    }

    g.setColour(EmberColours::mutedBone);
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 10.0f, juce::Font::plain)));
    const auto takeText = "TAKE " + juce::String(clip->getCurrentTake() + 1)
        + " / " + juce::String(juce::jmax(1, clip->getNumTakes(true)));
    g.drawText(takeText, waveformArea.removeFromBottom(20).reduced(8, 0), juce::Justification::bottomRight);
}

void AudioEditorComponent::resized()
{
    auto header = getLocalBounds().removeFromTop(74).reduced(8, 5);
    auto tools = header.removeFromTop(28);
    for (auto* button : { &rangeTool, &zoomTool, &playTool, &snapZeroCrossing })
        button->setBounds(tools.removeFromLeft(button == &snapZeroCrossing ? 84 : 62).reduced(1, 0));
    tools.removeFromLeft(8);
    gainLabel.setBounds(tools.removeFromLeft(68));
    gainSlider.setBounds(tools.removeFromLeft(155));
    auto controls = header.reduced(0, 2);
    for (auto* button : { &previousTake, &nextTake, &compButton, &splitButton, &useTakeButton })
    {
        const auto width = juce::jmax(84, button->getBestWidthForHeight(28));
        button->setBounds(controls.removeFromLeft(width).reduced(2, 0));
    }
}

juce::Rectangle<int> AudioEditorComponent::getWaveformArea() const
{
    return getLocalBounds().withTrimmedTop(74).reduced(12, 10);
}

double AudioEditorComponent::normalisedTimeAt(int x) const
{
    const auto area = getWaveformArea();
    const auto visible = 1.0 / horizontalZoom;
    return juce::jlimit(0.0, 1.0, horizontalOffset
        + static_cast<double>(x - area.getX()) / juce::jmax(1, area.getWidth()) * visible);
}

void AudioEditorComponent::mouseDown(const juce::MouseEvent& event)
{
    auto* clip = dynamic_cast<te::WaveAudioClip*>(editHolder.getSelectedClip());
    if (clip == nullptr || !getWaveformArea().contains(event.getPosition()))
        return;
    const auto normalised = normalisedTimeAt(event.x);
    if (activeTool == ProjectTool::range)
    {
        draggingRange = true;
        rangeAnchor = normalised;
        if (!event.mods.isShiftDown())
            sampleRange = { normalised, normalised };
    }
    else if (activeTool == ProjectTool::zoom)
    {
        horizontalZoom = juce::jlimit(1.0, 64.0,
            horizontalZoom * (event.mods.isAltDown() ? 0.72 : 1.38));
        horizontalOffset = juce::jlimit(0.0, 1.0 - 1.0 / horizontalZoom,
                                        normalised - 0.5 / horizontalZoom);
    }
    else if (activeTool == ProjectTool::play)
    {
        const auto start = clip->getPosition().getStart()
            + clip->getPosition().getLength() * normalised;
        editHolder.startAudition({ start, clip->getPosition().getEnd() });
    }
    repaint();
}

void AudioEditorComponent::mouseDrag(const juce::MouseEvent& event)
{
    if (!draggingRange)
        return;
    const auto current = normalisedTimeAt(event.x);
    sampleRange = { juce::jmin(rangeAnchor, current), juce::jmax(rangeAnchor, current) };
    repaint();
}

void AudioEditorComponent::mouseUp(const juce::MouseEvent&)
{
    draggingRange = false;
}

void AudioEditorComponent::mouseWheelMove(const juce::MouseEvent& event,
                                          const juce::MouseWheelDetails& wheel)
{
    if (!getWaveformArea().contains(event.getPosition()))
        return;
    const auto anchor = normalisedTimeAt(event.x);
    horizontalZoom = juce::jlimit(1.0, 64.0,
        horizontalZoom * (wheel.deltaY > 0.0f ? 1.15 : 1.0 / 1.15));
    horizontalOffset = juce::jlimit(0.0, 1.0 - 1.0 / horizontalZoom,
                                    anchor - 0.5 / horizontalZoom);
    repaint();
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
        sampleRange = {};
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
