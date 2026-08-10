#include "MainComponent.h"

MainComponent::MainComponent(juce::DocumentWindow* ownerWindow)
    : editHolder(engine),
      titleBar(*ownerWindow, this),
      transportBar(editHolder),
      contentBrowser(editHolder),
      timelineComponent(editHolder),
      inspectorComponent(editHolder),
      pianoRollComponent(editHolder)
{
    juce::PropertiesFile::Options settingsOptions;
    settingsOptions.applicationName = "Ember";
    settingsOptions.filenameSuffix = "settings";
    settingsOptions.folderName = "Ember";
    pluginSettings = std::make_unique<juce::PropertiesFile>(settingsOptions);

    setLookAndFeel(&emberLookAndFeel);
    addAndMakeVisible(titleBar);
    addAndMakeVisible(transportBar);
    addAndMakeVisible(contentBrowser);
    addAndMakeVisible(timelineComponent);
    addAndMakeVisible(inspectorComponent);
    addAndMakeVisible(pianoRollComponent);

    editHolder.addListener(this);

    setSize(1200, 800);
}

MainComponent::~MainComponent()
{
    editHolder.removeListener(this);
    setLookAndFeel(nullptr);
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::soot);
}

void MainComponent::resized()
{
    auto area = getLocalBounds();

    titleBar.setBounds(area.removeFromTop(32));
    transportBar.setBounds(area.removeFromTop(50));

    const int browserWidth = juce::jlimit(190, 250, getWidth() / 5);
    const int inspectorWidth = juce::jlimit(220, 300, getWidth() / 4);
    const int detailHeight = juce::jlimit(180, 300, getHeight() / 3);

    contentBrowser.setBounds(area.removeFromLeft(browserWidth));
    inspectorComponent.setBounds(area.removeFromRight(inspectorWidth));
    auto detailArea = area.removeFromBottom(detailHeight);
    timelineComponent.setBounds(area);
    pianoRollComponent.setBounds(detailArea);
}

juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Transport", "Plugins" };
}

juce::PopupMenu MainComponent::getMenuForIndex(int topLevelMenuIndex, const juce::String& /*menuName*/)
{
    juce::PopupMenu menu;

    if (topLevelMenuIndex == 0)
    {
        menu.addItem(1, "New Project");
        menu.addItem(2, "Open Project...");
        menu.addSeparator();
        menu.addItem(3, "Save Project");
        menu.addItem(4, "Save Project As...");
        menu.addSeparator();
        menu.addItem(5, "Import MIDI...");
        menu.addItem(6, "Export Selected MIDI Clip...", dynamic_cast<te::MidiClip*>(editHolder.getSelectedClip()) != nullptr);
        menu.addSeparator();
        menu.addItem(7, "Audio & MIDI Settings...");
    }
    else if (topLevelMenuIndex == 1)
    {
        menu.addItem(10, "Undo");
        menu.addItem(11, "Redo");
    }
    else if (topLevelMenuIndex == 2)
    {
        menu.addItem(20, "Play");
        menu.addItem(21, "Stop");
        menu.addItem(22, "Record");
        menu.addSeparator();
        menu.addItem(23, "Toggle Loop");
    }
    else if (topLevelMenuIndex == 3)
    {
        menu.addItem(30, "Scan / Manage VST3 Plugins...");
        menu.addSeparator();
        pluginMenuItems.clear();
        const auto types = engine.getEngine().getPluginManager().knownPluginList.getTypes();
        for (const auto& description : types)
            if (description.pluginFormatName == "VST3")
            {
                pluginMenuItems.push_back(description);
                menu.addItem(1000 + static_cast<int>(pluginMenuItems.size()) - 1,
                             description.name, editHolder.getSelectedTrack() != nullptr);
            }
        if (pluginMenuItems.empty())
            menu.addItem(-1, "No VST3 plugins scanned", false);
    }

    return menu;
}

void MainComponent::menuItemSelected(int menuItemID, int /*topLevelMenuIndex*/)
{
    switch (menuItemID)
    {
        case 1:
            editHolder.createNewEdit();
            break;
        case 2:
        {
            auto chooser = std::make_shared<juce::FileChooser>("Open Project", juce::File{}, "*.ember");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this, chooser](const juce::FileChooser& fc)
                {
                    auto file = fc.getResult();
                    if (file != juce::File{})
                        editHolder.loadEdit(file);
                });
            break;
        }
        case 3:
            editHolder.saveCurrentEdit();
            break;
        case 4:
            editHolder.saveEditAs();
            break;
        case 5:
        {
            auto chooser = std::make_shared<juce::FileChooser>("Import MIDI", juce::File{}, "*.mid;*.midi");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this, chooser](const juce::FileChooser& fc)
                {
                    const auto file = fc.getResult();
                    if (file != juce::File{})
                        editHolder.importMidiFile(file, editHolder.getPosition());
                });
            break;
        }
        case 6:
        {
            auto chooser = std::make_shared<juce::FileChooser>("Export MIDI Clip", juce::File{}, "*.mid");
            chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [this, chooser](const juce::FileChooser& fc)
                {
                    const auto file = fc.getResult();
                    if (file != juce::File{})
                        editHolder.exportSelectedMidiFile(file);
                });
            break;
        }
        case 7:
        {
            auto selector = std::make_unique<juce::AudioDeviceSelectorComponent>(
                engine.getDeviceManager().deviceManager, 0, 2, 1, 2, true, true, true, false);
            selector->setSize(620, 520);
            juce::DialogWindow::LaunchOptions options;
            options.dialogTitle = "Audio & MIDI Settings";
            options.dialogBackgroundColour = EmberColours::graphite;
            options.content.setOwned(selector.release());
            options.escapeKeyTriggersCloseButton = true;
            options.useNativeTitleBar = true;
            options.resizable = true;
            options.launchAsync();
            break;
        }
        case 10:
            editHolder.undo();
            break;
        case 11:
            editHolder.redo();
            break;
        case 20:
            editHolder.play();
            break;
        case 21:
            editHolder.stop();
            break;
        case 22:
            editHolder.record();
            break;
        case 23:
            editHolder.toggleLoop();
            break;
        case 30:
        {
            const auto configDirectory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                .getChildFile("Ember");
            configDirectory.createDirectory();
            auto pluginList = std::make_unique<juce::PluginListComponent>(
                engine.getEngine().getPluginManager().pluginFormatManager,
                engine.getEngine().getPluginManager().knownPluginList,
                configDirectory.getChildFile("plugin-scan-deadman.txt"), pluginSettings.get(), false);
            pluginList->setSize(720, 520);
            pluginList->setScanDialogText("Scanning VST3 plugins", "Ember is checking installed plugins...");
            juce::DialogWindow::LaunchOptions options;
            options.dialogTitle = "VST3 Plugin Manager";
            options.dialogBackgroundColour = EmberColours::graphite;
            options.content.setOwned(pluginList.release());
            options.escapeKeyTriggersCloseButton = true;
            options.useNativeTitleBar = true;
            options.resizable = true;
            options.launchAsync();
            break;
        }
        default:
            if (menuItemID >= 1000)
            {
                const int index = menuItemID - 1000;
                if (juce::isPositiveAndBelow(index, static_cast<int>(pluginMenuItems.size())))
                    editHolder.addExternalPluginToTrack(editHolder.getSelectedTrackID(),
                                                        pluginMenuItems[static_cast<size_t>(index)]);
            }
            break;
    }
}
