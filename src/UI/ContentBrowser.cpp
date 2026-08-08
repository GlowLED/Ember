#include "ContentBrowser.h"
#include "EmberLookAndFeel.h"
#include "../Plugins/EmberEffects.h"

ContentBrowser::ContentBrowser(EditHolder& holder)
    : editHolder(holder)
{
    titleLabel.setText("LIBRARY", juce::dontSendNotification);
    titleLabel.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 12.0f, juce::Font::bold)));
    titleLabel.setColour(juce::Label::textColourId, EmberColours::ember);
    searchEditor.setTextToShowWhenEmpty("Search instruments and effects", EmberColours::mutedBone);
    searchEditor.setEscapeAndReturnKeysConsumed(false);
    searchEditor.addListener(this);
    listBox.setModel(this);
    listBox.setRowHeight(44);
    listBox.setOutlineThickness(0);

    juce::PropertiesFile::Options settingsOptions;
    settingsOptions.applicationName = "EmberContent";
    settingsOptions.filenameSuffix = "settings";
    settingsOptions.folderName = "Ember";
    settings = std::make_unique<juce::PropertiesFile>(settingsOptions);
    lastUsedKey = settings->getValue("lastUsedContent");

    allItems = {
        { "Warm Synth", "INSTRUMENT", te::FourOscPlugin::xmlTypeName, {} },
        { "Sampler", "INSTRUMENT", te::SamplerPlugin::xmlTypeName, {} },
        { "Felt Keys", "SAMPLER PRESET", "starterSampler", "feltKeys" },
        { "Soft Percussion", "SAMPLER PRESET", "starterSampler", "softPercussion" },
        { "Sanctuary Pad", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "pad1" },
        { "Amber Horizon", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "pad2" },
        { "Slow Tide", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "pad3" },
        { "Dusk Choir", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "pad4" },
        { "Felt Keys", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "keys1" },
        { "Rain Keys", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "keys2" },
        { "Paper Piano", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "keys3" },
        { "Soft Beacon", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "lead1" },
        { "Breath Lead", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "lead2" },
        { "Night Air", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "texture1" },
        { "Tape Garden", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "texture2" },
        { "Drifting Glass", "SYNTH PRESET", te::FourOscPlugin::xmlTypeName, "texture3" },
        { "Parametric EQ", "EFFECT", te::EqualiserPlugin::xmlTypeName, {} },
        { "Compressor / Limiter", "EFFECT", te::CompressorPlugin::xmlTypeName, {} },
        { "Room Reverb", "EFFECT", te::ReverbPlugin::xmlTypeName, {} },
        { "Delay", "EFFECT", te::DelayPlugin::xmlTypeName, {} },
        { "Chorus", "EFFECT", te::ChorusPlugin::xmlTypeName, {} },
        { "Phaser", "EFFECT", te::PhaserPlugin::xmlTypeName, {} },
        { "Pitch Shift", "EFFECT", te::PitchShiftPlugin::xmlTypeName, {} },
        { "Low-pass Filter", "EFFECT", te::LowPassPlugin::xmlTypeName, {} },
        { "Soft Gate", "EFFECT", EmberGatePlugin::xmlTypeName, {} },
        { "Tape Delay", "EFFECT", EmberTapeDelayPlugin::xmlTypeName, {} },
        { "Tape Haze", "EFFECT PRESET", EmberTapeDelayPlugin::xmlTypeName, "tapeHaze" },
        { "Warm Saturation", "EFFECT PRESET", EmberSaturationPlugin::xmlTypeName, "warmTape" },
        { "Saturation / Tone", "EFFECT", EmberSaturationPlugin::xmlTypeName, {} },
        { "Gain / Stereo Utility", "EFFECT", EmberUtilityPlugin::xmlTypeName, {} }
    };
    const auto favorites = juce::StringArray::fromLines(settings->getValue("favoriteContent"));
    for (auto& item : allItems)
        item.favorite = favorites.contains(getItemKey(item));
    const auto userDirectory = juce::File(settings->getValue("userSampleDirectory"));
    if (userDirectory.isDirectory())
        scanUserDirectory(userDirectory);
    rebuildFilter();

    addTrackButton.onClick = [this]
    {
        editHolder.addTrack("New track");
    };
    importButton.onClick = [this]
    {
        auto chooser = std::make_shared<juce::FileChooser>("Import audio", juce::File{}, "*.wav;*.flac;*.ogg;*.mp3");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, chooser](const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (file == juce::File{})
                    return;
                ensureTrackSelected();
                auto* edit = editHolder.getEdit();
                auto tracks = edit != nullptr ? te::getAudioTracks(*edit) : juce::Array<te::AudioTrack*>();
                const int index = tracks.indexOf(editHolder.getSelectedTrack());
                editHolder.importAudioFile(file, juce::jmax(0, index), editHolder.getPosition());
            });
    };
    addFolderButton.onClick = [this]
    {
        auto chooser = std::make_shared<juce::FileChooser>("Choose a sample folder", juce::File{});
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [this, chooser](const juce::FileChooser& fc)
            {
                const auto directory = fc.getResult();
                if (!directory.isDirectory())
                    return;
                settings->setValue("userSampleDirectory", directory.getFullPathName());
                settings->saveIfNeeded();
                scanUserDirectory(directory);
                rebuildFilter();
            });
    };

    for (auto* child : { static_cast<juce::Component*>(&titleLabel), static_cast<juce::Component*>(&searchEditor),
                         static_cast<juce::Component*>(&listBox), static_cast<juce::Component*>(&addTrackButton),
                         static_cast<juce::Component*>(&importButton), static_cast<juce::Component*>(&addFolderButton) })
        addAndMakeVisible(child);
}

ContentBrowser::~ContentBrowser()
{
    searchEditor.removeListener(this);
    listBox.setModel(nullptr);
}

void ContentBrowser::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::graphite);
    g.setColour(EmberColours::smoke.brighter(0.10f));
    g.drawLine(static_cast<float>(getWidth() - 1), 0.0f, static_cast<float>(getWidth() - 1), static_cast<float>(getHeight()));
}

void ContentBrowser::resized()
{
    auto area = getLocalBounds().reduced(12);
    titleLabel.setBounds(area.removeFromTop(24));
    area.removeFromTop(4);
    searchEditor.setBounds(area.removeFromTop(30));
    area.removeFromTop(10);
    auto footer = area.removeFromBottom(100);
    addTrackButton.setBounds(footer.removeFromTop(28));
    footer.removeFromTop(6);
    importButton.setBounds(footer.removeFromTop(28));
    footer.removeFromTop(6);
    addFolderButton.setBounds(footer.removeFromTop(28));
    listBox.setBounds(area);
}

int ContentBrowser::getNumRows()
{
    return static_cast<int>(filteredItems.size());
}

void ContentBrowser::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (!juce::isPositiveAndBelow(row, static_cast<int>(filteredItems.size())))
        return;
    const auto& item = allItems[static_cast<size_t>(filteredItems[static_cast<size_t>(row)])];
    if (selected)
    {
        g.setColour(EmberColours::smoke);
        g.fillRoundedRectangle(2.0f, 2.0f, static_cast<float>(width - 4), static_cast<float>(height - 4), 4.0f);
        g.setColour(EmberColours::ember);
        g.fillRect(2, 5, 3, height - 10);
    }
    g.setColour(EmberColours::mutedBone);
    g.setFont(juce::Font(juce::FontOptions("IBM Plex Mono", 9.0f, juce::Font::plain)));
    const auto group = getItemKey(item) == lastUsedKey ? "RECENT  •  " + item.group : item.group;
    g.drawText(group, 12, 3, width - 34, 15, juce::Justification::centredLeft);
    if (item.favorite)
    {
        g.setColour(EmberColours::ember);
        g.drawText("★", width - 28, 3, 20, 18, juce::Justification::centred);
    }
    g.setColour(EmberColours::bone);
    g.setFont(juce::Font(juce::FontOptions("Atkinson Hyperlegible", 14.0f, juce::Font::plain)));
    g.drawText(item.name, 12, 17, width - 16, height - 19, juce::Justification::centredLeft);
}

void ContentBrowser::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    if (!juce::isPositiveAndBelow(row, static_cast<int>(filteredItems.size())))
        return;
    ensureTrackSelected();
    auto& item = allItems[static_cast<size_t>(filteredItems[static_cast<size_t>(row)])];
    markLastUsed(item);
    if (item.pluginType == "audioFile")
    {
        ensureTrackSelected();
        const auto tracks = te::getAudioTracks(*editHolder.getEdit());
        editHolder.importAudioFile(juce::File(item.presetID), tracks.indexOf(editHolder.getSelectedTrack()), editHolder.getPosition());
        return;
    }
    if (item.pluginType == "starterSampler")
    {
        editHolder.loadStarterSamplerPreset(item.presetID);
        return;
    }
    auto plugin = editHolder.addPluginToTrack(editHolder.getSelectedTrackID(), item.pluginType);
    if (plugin != nullptr && item.presetID.isNotEmpty())
        editHolder.applyBuiltInPreset(plugin->itemID, item.presetID);
}

void ContentBrowser::listBoxItemClicked(int row, const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu() || !juce::isPositiveAndBelow(row, static_cast<int>(filteredItems.size())))
        return;
    auto& item = allItems[static_cast<size_t>(filteredItems[static_cast<size_t>(row)])];
    item.favorite = !item.favorite;
    juce::StringArray favorites;
    for (const auto& candidate : allItems)
        if (candidate.favorite)
            favorites.addIfNotAlreadyThere(getItemKey(candidate));
    settings->setValue("favoriteContent", favorites.joinIntoString("\n"));
    settings->saveIfNeeded();
    rebuildFilter();
}

void ContentBrowser::textEditorTextChanged(juce::TextEditor&)
{
    rebuildFilter();
}

void ContentBrowser::rebuildFilter()
{
    filteredItems.clear();
    const auto filter = searchEditor.getText().trim().toLowerCase();
    for (int i = 0; i < static_cast<int>(allItems.size()); ++i)
        if (filter.isEmpty() || allItems[static_cast<size_t>(i)].name.toLowerCase().contains(filter)
                             || allItems[static_cast<size_t>(i)].group.toLowerCase().contains(filter))
            filteredItems.push_back(i);
    std::stable_sort(filteredItems.begin(), filteredItems.end(), [this](int a, int b)
    {
        const auto& left = allItems[static_cast<size_t>(a)];
        const auto& right = allItems[static_cast<size_t>(b)];
        if (left.favorite != right.favorite)
            return left.favorite;
        return getItemKey(left) == lastUsedKey && getItemKey(right) != lastUsedKey;
    });
    listBox.updateContent();
    listBox.repaint();
}

void ContentBrowser::scanUserDirectory(const juce::File& directory)
{
    allItems.erase(std::remove_if(allItems.begin(), allItems.end(), [](const Item& item)
    {
        return item.pluginType == "audioFile";
    }), allItems.end());
    juce::Array<juce::File> files;
    for (const auto& pattern : { "*.wav", "*.flac", "*.ogg", "*.mp3" })
        directory.findChildFiles(files, juce::File::findFiles, true, pattern);
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
    {
        return a.getFullPathName().compareNatural(b.getFullPathName()) < 0;
    });
    const auto favorites = juce::StringArray::fromLines(settings->getValue("favoriteContent"));
    for (int index = 0; index < juce::jmin(512, files.size()); ++index)
    {
        Item item { files[index].getFileNameWithoutExtension(), "USER AUDIO", "audioFile",
                    files[index].getFullPathName() };
        item.favorite = favorites.contains(getItemKey(item));
        allItems.push_back(std::move(item));
    }
}

juce::String ContentBrowser::getItemKey(const Item& item) const
{
    return item.pluginType + ":" + (item.presetID.isNotEmpty() ? item.presetID : item.name);
}

void ContentBrowser::markLastUsed(Item& item)
{
    lastUsedKey = getItemKey(item);
    settings->setValue("lastUsedContent", lastUsedKey);
    settings->saveIfNeeded();
    rebuildFilter();
}

void ContentBrowser::ensureTrackSelected()
{
    if (editHolder.getSelectedTrack() != nullptr)
        return;
    if (auto* edit = editHolder.getEdit())
    {
        auto tracks = te::getAudioTracks(*edit);
        if (!tracks.isEmpty())
            editHolder.selectTrack(tracks.getFirst()->itemID);
        else
            editHolder.addTrack("Track 1");
    }
}
