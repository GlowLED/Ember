#include "ExportDialogComponent.h"
#include "EmberLookAndFeel.h"
#include <array>

ExportDialogComponent::ExportDialogComponent(EditHolder& holder)
    : editHolder(holder)
{
    heading.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 14.0f, juce::Font::bold)));
    heading.setColour(juce::Label::textColourId, EmberColours::ember);
    for (auto* label : { &rangeLabel, &sourceLabel, &rateLabel, &depthLabel, &channelsLabel,
                         &tailLabel, &folderLabel, &nameLabel })
        label->setColour(juce::Label::textColourId, EmberColours::mutedBone);

    rangeBox.addItemList({ "Entire Project", "Loop", "Selection" }, 1);
    sourceBox.addItemList({ "Master", "Selected Track", "All Track Stems" }, 1);
    rateBox.addItemList({ "44100 Hz", "48000 Hz", "96000 Hz" }, 1);
    depthBox.addItemList({ "16-bit", "24-bit", "32-bit float" }, 1);
    channelsBox.addItemList({ "Stereo", "Mono" }, 1);
    rangeBox.setSelectedId(1);
    sourceBox.setSelectedId(1);
    rateBox.setSelectedId(2);
    depthBox.setSelectedId(2);
    channelsBox.setSelectedId(1);

    tailSlider.setRange(0.0, 30.0, 0.1);
    tailSlider.setValue(2.0);
    tailSlider.setTextValueSuffix(" s");
    tailSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    tailSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 22);
    masterEffectsButton.setToggleState(true, juce::dontSendNotification);
    ditherButton.setToggleState(false, juce::dontSendNotification);

    auto defaultFolder = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
    if (const auto project = editHolder.getCurrentFile(); project != juce::File{})
        defaultFolder = project.getParentDirectory();
    folderEditor.setText(defaultFolder.getFullPathName());
    nameEditor.setText(editHolder.getCurrentFile() != juce::File{}
        ? editHolder.getCurrentFile().getFileNameWithoutExtension() : "Ember Mix");
    browseButton.onClick = [this] { chooseFolder(); };
    renderButton.onClick = [this] { startRender(); };
    cancelButton.onClick = [this] { editHolder.cancelRender(); };
    revealButton.onClick = [this]
    {
        juce::File(folderEditor.getText()).revealToUser();
    };
    cancelButton.setEnabled(false);
    revealButton.setEnabled(false);
    statusLabel.setColour(juce::Label::textColourId, EmberColours::mutedBone);

    auto show = [this](auto& component) { addAndMakeVisible(component); };
    show(heading); show(rangeLabel); show(sourceLabel); show(rateLabel); show(depthLabel);
    show(channelsLabel); show(tailLabel); show(folderLabel); show(nameLabel);
    show(rangeBox); show(sourceBox); show(rateBox); show(depthBox); show(channelsBox); show(tailSlider);
    show(ditherButton); show(masterEffectsButton); show(folderEditor); show(nameEditor);
    show(browseButton); show(renderButton); show(cancelButton); show(revealButton);
    show(statusLabel); show(progressBar);
    startTimerHz(15);
}

void ExportDialogComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::graphite);
    g.setColour(EmberColours::border);
    g.drawRect(getLocalBounds(), 1);
}

void ExportDialogComponent::resized()
{
    auto area = getLocalBounds().reduced(18);
    heading.setBounds(area.removeFromTop(28));
    area.removeFromTop(8);
    auto row = [&](juce::Label& leftLabel, juce::Component& left,
                   juce::Label& rightLabel, juce::Component& right)
    {
        auto line = area.removeFromTop(50);
        auto leftHalf = line.removeFromLeft(line.getWidth() / 2).reduced(0, 2);
        leftLabel.setBounds(leftHalf.removeFromTop(18));
        left.setBounds(leftHalf.removeFromTop(28).reduced(0, 1));
        auto rightHalf = line.reduced(8, 2);
        rightLabel.setBounds(rightHalf.removeFromTop(18));
        right.setBounds(rightHalf.removeFromTop(28).reduced(0, 1));
    };
    row(rangeLabel, rangeBox, sourceLabel, sourceBox);
    row(rateLabel, rateBox, depthLabel, depthBox);
    row(channelsLabel, channelsBox, tailLabel, tailSlider);
    auto toggles = area.removeFromTop(34);
    ditherButton.setBounds(toggles.removeFromLeft(120));
    masterEffectsButton.setBounds(toggles.removeFromLeft(180));
    folderLabel.setBounds(area.removeFromTop(18));
    auto folder = area.removeFromTop(30);
    browseButton.setBounds(folder.removeFromRight(88));
    folder.removeFromRight(6);
    folderEditor.setBounds(folder);
    area.removeFromTop(8);
    nameLabel.setBounds(area.removeFromTop(18));
    nameEditor.setBounds(area.removeFromTop(30));
    area.removeFromTop(12);
    statusLabel.setBounds(area.removeFromTop(22));
    progressBar.setBounds(area.removeFromTop(18));
    area.removeFromTop(12);
    auto actions = area.removeFromTop(32);
    renderButton.setBounds(actions.removeFromLeft(112));
    actions.removeFromLeft(6);
    cancelButton.setBounds(actions.removeFromLeft(112));
    revealButton.setBounds(actions.removeFromRight(100));
}

void ExportDialogComponent::timerCallback()
{
    const auto progress = editHolder.getRenderProgress();
    progressValue = progress.proportion;
    statusLabel.setText(progress.status, juce::dontSendNotification);
    renderButton.setEnabled(!progress.running);
    cancelButton.setEnabled(progress.canCancel);
    const auto result = editHolder.getRenderResult();
    revealButton.setEnabled(!progress.running && result.success && !result.files.isEmpty());
    repaint(progressBar.getBounds());
}

void ExportDialogComponent::chooseFolder()
{
    auto chooser = std::make_shared<juce::FileChooser>("Export destination", juce::File(folderEditor.getText()));
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [this, chooser](const juce::FileChooser& selected)
        {
            if (selected.getResult().isDirectory())
                folderEditor.setText(selected.getResult().getFullPathName());
        });
}

void ExportDialogComponent::startRender()
{
    auto directory = juce::File(folderEditor.getText());
    if (!directory.isDirectory() && !directory.createDirectory())
    {
        statusLabel.setText("Choose a writable destination folder", juce::dontSendNotification);
        return;
    }
    if (!editHolder.startRender(makeRequest()))
        statusLabel.setText("Unable to start render; check the source and selection", juce::dontSendNotification);
}

RenderRequest ExportDialogComponent::makeRequest() const
{
    RenderRequest request;
    request.range = static_cast<RenderRange>(rangeBox.getSelectedId() - 1);
    request.source = static_cast<RenderSource>(sourceBox.getSelectedId() - 1);
    request.destinationDirectory = juce::File(folderEditor.getText());
    request.fileName = nameEditor.getText();
    const std::array<double, 3> rates { 44100.0, 48000.0, 96000.0 };
    const std::array<int, 3> depths { 16, 24, 32 };
    request.sampleRate = rates[static_cast<size_t>(juce::jlimit(0, 2, rateBox.getSelectedId() - 1))];
    request.bitDepth = depths[static_cast<size_t>(juce::jlimit(0, 2, depthBox.getSelectedId() - 1))];
    request.stereo = channelsBox.getSelectedId() == 1;
    request.tailSeconds = tailSlider.getValue();
    request.dither = ditherButton.getToggleState();
    request.includeMasterEffects = masterEffectsButton.getToggleState();
    return request;
}
