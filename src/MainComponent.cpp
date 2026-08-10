#include "MainComponent.h"

MainComponent::MainComponent(juce::DocumentWindow* ownerWindow)
    : editHolder(engine),
      titleBar(*ownerWindow, this),
      transportBar(editHolder),
      contentBrowser(editHolder),
      timelineComponent(editHolder),
      inspectorComponent(editHolder),
      pianoRollComponent(editHolder),
      browserSplitter(SplitterBar::Orientation::vertical, SplitterBar::CollapseEdge::left,
                      [this](int delta)
                      {
                          browserWidth += delta;
                          updatePanelSizes();
                      },
                      [this]
                      {
                          if (!browserCollapsed)
                          {
                              browserExpandedWidth = juce::jmax(minBrowserWidth, browserWidth);
                              browserCollapsed = true;
                              browserWidth = 0;
                              updatePanelSizes();
                          }
                      },
                      [this](int size) -> bool
                      {
                          if (!browserCollapsed)
                              return false;

                          if (size >= minBrowserWidth)
                          {
                              browserCollapsed = false;
                              browserWidth = juce::jlimit(minBrowserWidth, maxBrowserWidth, size);
                              browserExpandedWidth = browserWidth;
                              updatePanelSizes();
                              return false;
                          }

                          browserWidth = 0;
                          resized();
                          return true;
                      },
                      [this]
                      {
                          if (browserCollapsed)
                          {
                              if (browserWidth >= minBrowserWidth)
                              {
                                  browserCollapsed = false;
                                  browserWidth = juce::jlimit(minBrowserWidth, maxBrowserWidth, browserWidth);
                                  browserExpandedWidth = browserWidth;
                              }
                              else
                              {
                                  browserWidth = 0;
                              }
                              updatePanelSizes();
                              savePanelSizes();
                          }
                      },
                      [this] { savePanelSizes(); }),
      inspectorSplitter(SplitterBar::Orientation::vertical, SplitterBar::CollapseEdge::right,
                        [this](int delta)
                        {
                            inspectorWidth -= delta;
                            updatePanelSizes();
                        },
                        [this]
                        {
                            if (!inspectorCollapsed)
                            {
                                inspectorExpandedWidth = juce::jmax(minInspectorWidth, inspectorWidth);
                                inspectorCollapsed = true;
                                inspectorWidth = 0;
                                updatePanelSizes();
                            }
                        },
                        [this](int size) -> bool
                        {
                            if (!inspectorCollapsed)
                                return false;

                            if (size >= minInspectorWidth)
                            {
                                inspectorCollapsed = false;
                                inspectorWidth = juce::jlimit(minInspectorWidth, maxInspectorWidth, size);
                                inspectorExpandedWidth = inspectorWidth;
                                updatePanelSizes();
                                return false;
                            }

                            inspectorWidth = 0;
                            resized();
                            return true;
                        },
                        [this]
                        {
                            if (inspectorCollapsed)
                            {
                                if (inspectorWidth >= minInspectorWidth)
                                {
                                    inspectorCollapsed = false;
                                    inspectorWidth = juce::jlimit(minInspectorWidth, maxInspectorWidth, inspectorWidth);
                                    inspectorExpandedWidth = inspectorWidth;
                                }
                                else
                                {
                                    inspectorWidth = 0;
                                }
                                updatePanelSizes();
                                savePanelSizes();
                            }
                        },
                        [this] { savePanelSizes(); }),
      pianoRollSplitter(SplitterBar::Orientation::horizontal, SplitterBar::CollapseEdge::bottom,
                        [this](int delta)
                        {
                            detailHeight -= delta;
                            updatePanelSizes();
                        },
                        [this]
                        {
                            if (!detailCollapsed)
                            {
                                detailExpandedHeight = juce::jmax(minDetailHeight, detailHeight);
                                detailCollapsed = true;
                                detailHeight = 0;
                                updatePanelSizes();
                            }
                        },
                        [this](int size) -> bool
                        {
                            if (!detailCollapsed)
                                return false;

                            if (size >= minDetailHeight)
                            {
                                detailCollapsed = false;
                                detailHeight = juce::jlimit(minDetailHeight, maxDetailHeight, size);
                                detailExpandedHeight = detailHeight;
                                updatePanelSizes();
                                return false;
                            }

                            detailHeight = 0;
                            resized();
                            return true;
                        },
                        [this]
                        {
                            if (detailCollapsed)
                            {
                                if (detailHeight >= minDetailHeight)
                                {
                                    detailCollapsed = false;
                                    detailHeight = juce::jlimit(minDetailHeight, maxDetailHeight, detailHeight);
                                    detailExpandedHeight = detailHeight;
                                }
                                else
                                {
                                    detailHeight = 0;
                                }
                                updatePanelSizes();
                                savePanelSizes();
                            }
                        },
                        [this] { savePanelSizes(); })
{
    juce::PropertiesFile::Options settingsOptions;
    settingsOptions.applicationName = "Ember";
    settingsOptions.filenameSuffix = "settings";
    settingsOptions.folderName = "Ember";
    pluginSettings = std::make_unique<juce::PropertiesFile>(settingsOptions);

    browserWidth = pluginSettings->getIntValue("browserWidth", 0);
    inspectorWidth = pluginSettings->getIntValue("inspectorWidth", 0);
    detailHeight = pluginSettings->getIntValue("detailHeight", 0);
    browserCollapsed = pluginSettings->getBoolValue("browserCollapsed", false);
    inspectorCollapsed = pluginSettings->getBoolValue("inspectorCollapsed", false);
    detailCollapsed = pluginSettings->getBoolValue("detailCollapsed", false);
    browserExpandedWidth = pluginSettings->getIntValue("browserExpandedWidth", 0);
    inspectorExpandedWidth = pluginSettings->getIntValue("inspectorExpandedWidth", 0);
    detailExpandedHeight = pluginSettings->getIntValue("detailExpandedHeight", 0);

    setLookAndFeel(&emberLookAndFeel);
    addAndMakeVisible(titleBar);
    addAndMakeVisible(transportBar);
    addAndMakeVisible(contentBrowser);
    addAndMakeVisible(timelineComponent);
    addAndMakeVisible(inspectorComponent);
    addAndMakeVisible(pianoRollComponent);
    addAndMakeVisible(browserSplitter);
    addAndMakeVisible(inspectorSplitter);
    addAndMakeVisible(pianoRollSplitter);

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

    titleBar.setBounds(area.removeFromTop(titleBarHeight));
    transportBar.setBounds(area.removeFromTop(transportBarHeight));

    const int contentTop = titleBarHeight + transportBarHeight;

    if (!panelSizesInitialised)
    {
        panelSizesInitialised = true;

        if (!browserCollapsed && browserWidth == 0)
            browserWidth = juce::jlimit(minBrowserWidth, maxBrowserWidth, getWidth() / 5);
        if (!inspectorCollapsed && inspectorWidth == 0)
            inspectorWidth = juce::jlimit(minInspectorWidth, maxInspectorWidth, getWidth() / 4);
        if (!detailCollapsed && detailHeight == 0)
            detailHeight = juce::jlimit(minDetailHeight, maxDetailHeight, getHeight() / 3);

        if (browserExpandedWidth == 0)
            browserExpandedWidth = juce::jmax(minBrowserWidth, browserWidth);
        if (inspectorExpandedWidth == 0)
            inspectorExpandedWidth = juce::jmax(minInspectorWidth, inspectorWidth);
        if (detailExpandedHeight == 0)
            detailExpandedHeight = juce::jmax(minDetailHeight, detailHeight);
    }

    clampPanelSizes();

    const int inspectorLeft = getWidth() - inspectorWidth;
    const int detailTop = getHeight() - detailHeight;
    const int centerWidth = juce::jmax(0, inspectorLeft - browserWidth);
    const int contentHeight = getHeight() - contentTop;
    const int centerHeight = juce::jmax(0, detailTop - contentTop);

    contentBrowser.setBounds(0, contentTop, browserWidth, contentHeight);
    inspectorComponent.setBounds(inspectorLeft, contentTop, inspectorWidth, contentHeight);
    timelineComponent.setBounds(browserWidth, contentTop, centerWidth, centerHeight);
    pianoRollComponent.setBounds(browserWidth, detailTop, centerWidth, detailHeight);

    const int handleSize = collapsedHandleSize;
    const bool browserFullyCollapsed = browserCollapsed && browserWidth == 0;
    const bool inspectorFullyCollapsed = inspectorCollapsed && inspectorWidth == 0;
    const bool detailFullyCollapsed = detailCollapsed && detailHeight == 0;

    browserSplitter.setBounds(browserFullyCollapsed ? collapsedHandleInset : juce::jmax(0, browserWidth - 3),
                              contentTop,
                              browserFullyCollapsed ? handleSize : 6,
                              contentHeight);
    inspectorSplitter.setBounds(inspectorFullyCollapsed ? getWidth() - collapsedHandleInset - handleSize
                                                        : inspectorLeft - 3,
                                contentTop,
                                inspectorFullyCollapsed ? handleSize : 6,
                                contentHeight);
    pianoRollSplitter.setBounds(browserWidth,
                                detailFullyCollapsed ? getHeight() - collapsedHandleInset - handleSize
                                                     : detailTop - 3,
                                centerWidth,
                                detailFullyCollapsed ? handleSize : 6);

    browserSplitter.setCollapsed(browserFullyCollapsed);
    inspectorSplitter.setCollapsed(inspectorFullyCollapsed);
    pianoRollSplitter.setCollapsed(detailFullyCollapsed);
}

void MainComponent::clampPanelSizes()
{
    const int contentTop = titleBarHeight + transportBarHeight;
    const int minTimelineWidth = 240;
    const int minTimelineHeight = 120;

    if (!browserCollapsed)
        browserWidth = juce::jlimit(minBrowserWidth, maxBrowserWidth, browserWidth);
    if (!inspectorCollapsed)
        inspectorWidth = juce::jlimit(minInspectorWidth, maxInspectorWidth, inspectorWidth);
    if (!detailCollapsed)
        detailHeight = juce::jlimit(minDetailHeight, maxDetailHeight, detailHeight);

    if (!browserCollapsed && !inspectorCollapsed
        && browserWidth + inspectorWidth > getWidth() - minTimelineWidth)
    {
        const int available = juce::jmax(minBrowserWidth, getWidth() - minTimelineWidth - inspectorWidth);
        browserWidth = juce::jmin(browserWidth, available);
    }

    if (!detailCollapsed)
        detailHeight = juce::jmin(detailHeight,
                                  juce::jmax(minDetailHeight, getHeight() - contentTop - minTimelineHeight));
}

void MainComponent::updatePanelSizes()
{
    clampPanelSizes();
    resized();
}

void MainComponent::savePanelSizes()
{
    if (pluginSettings == nullptr)
        return;

    pluginSettings->setValue("browserWidth", browserWidth);
    pluginSettings->setValue("inspectorWidth", inspectorWidth);
    pluginSettings->setValue("detailHeight", detailHeight);
    pluginSettings->setValue("browserCollapsed", browserCollapsed);
    pluginSettings->setValue("inspectorCollapsed", inspectorCollapsed);
    pluginSettings->setValue("detailCollapsed", detailCollapsed);
    pluginSettings->setValue("browserExpandedWidth", browserExpandedWidth);
    pluginSettings->setValue("inspectorExpandedWidth", inspectorExpandedWidth);
    pluginSettings->setValue("detailExpandedHeight", detailExpandedHeight);
    pluginSettings->saveIfNeeded();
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
