#include "MainComponent.h"

MainComponent::SplitterBar::SplitterBar(Orientation orientation_,
                                        std::function<void(int)> resize,
                                        std::function<void()> toggle)
    : orientation(orientation_), onResize(std::move(resize)), onToggle(std::move(toggle))
{
    setMouseCursor(orientation == Orientation::vertical ? juce::MouseCursor::LeftRightResizeCursor
                                                        : juce::MouseCursor::UpDownResizeCursor);
    setWantsKeyboardFocus(false);
}

void MainComponent::SplitterBar::paint(juce::Graphics& g)
{
    g.fillAll(EmberColours::soot);
    g.setColour(isMouseOverOrDragging() ? EmberColours::ember : EmberColours::border);
    if (orientation == Orientation::vertical)
        g.fillRect((getWidth() - 1) / 2, 0, 1, getHeight());
    else
        g.fillRect(0, (getHeight() - 1) / 2, getWidth(), 1);
}

void MainComponent::SplitterBar::mouseDown(const juce::MouseEvent& event)
{
    lastScreenPosition = event.getScreenPosition();
}

void MainComponent::SplitterBar::mouseDrag(const juce::MouseEvent& event)
{
    const auto position = event.getScreenPosition();
    const int delta = orientation == Orientation::vertical ? position.x - lastScreenPosition.x
                                                            : position.y - lastScreenPosition.y;
    lastScreenPosition = position;
    if (delta != 0 && onResize)
        onResize(delta);
}

void MainComponent::SplitterBar::mouseDoubleClick(const juce::MouseEvent&)
{
    if (onToggle)
        onToggle();
}

MainComponent::MainComponent(juce::DocumentWindow* ownerWindow)
    : editHolder(engine),
      titleBar(*ownerWindow, this),
      transportBar(editHolder, commandManager),
      inspectorComponent(editHolder),
      timelineComponent(editHolder),
      contentBrowser(editHolder),
      lowerZone(editHolder),
      statusBar(editHolder),
      leftSplitter(SplitterBar::Orientation::vertical,
                   [this](int delta)
                   {
                       leftWidth += delta;
                       savedLeftWidth = leftWidth;
                       clampWorkspaceLayout();
                       resized();
                       saveWorkspaceLayout();
                   },
                   [this] { setLeftVisible(!leftVisible); }),
      rightSplitter(SplitterBar::Orientation::vertical,
                    [this](int delta)
                    {
                        rightWidth -= delta;
                        savedRightWidth = rightWidth;
                        clampWorkspaceLayout();
                        resized();
                        saveWorkspaceLayout();
                    },
                    [this] { setRightVisible(!rightVisible); }),
      lowerSplitter(SplitterBar::Orientation::horizontal,
                    [this](int delta)
                    {
                        lowerHeight -= delta;
                        savedLowerHeight = lowerHeight;
                        clampWorkspaceLayout();
                        resized();
                        saveWorkspaceLayout();
                    },
                    [this] { setLowerVisible(!lowerVisible); })
{
    juce::PropertiesFile::Options options;
    options.applicationName = "Ember";
    options.filenameSuffix = "settings";
    options.folderName = "Ember";
    settings = std::make_unique<juce::PropertiesFile>(options);
    toolPreferences.showToolboxOnRightClick = settings->getBoolValue("showToolboxOnRightClick", true);
    timelineComponent.setToolPreferences(toolPreferences);
    loadWorkspaceLayout();
    timelineComponent.onTrackHeaderWidthChanged = [this](int) { saveWorkspaceLayout(); };
    timelineComponent.onOpenEditor = [this]
    {
        lowerZone.showTab(LowerZoneComponent::Tab::editor);
        setLowerVisible(true);
    };
    timelineComponent.onContextMessage = [this](juce::String message)
    {
        statusBar.setContextMessage(std::move(message));
    };

    setLookAndFeel(&emberLookAndFeel);
    addAndMakeVisible(titleBar);
    addAndMakeVisible(transportBar);
    addAndMakeVisible(inspectorComponent);
    addAndMakeVisible(timelineComponent);
    addAndMakeVisible(contentBrowser);
    addAndMakeVisible(lowerZone);
    addAndMakeVisible(statusBar);
    addAndMakeVisible(leftSplitter);
    addAndMakeVisible(rightSplitter);
    addAndMakeVisible(lowerSplitter);

    lowerZone.onClose = [this] { setLowerVisible(false); };
    lowerZone.onMaximiseChanged = [this](bool maximised) { setLowerMaximised(maximised); };
    lowerZone.showTab(settings->getValue("workspaceLowerTab") == "mixer"
        ? LowerZoneComponent::Tab::mixer : LowerZoneComponent::Tab::editor);
    if (lowerMaximised)
        lowerZone.setMaximised(true);

    commandManager.registerAllCommandsForTarget(this);
    loadKeyMappings();
    commandManager.setFirstCommandTarget(this);
    addKeyListener(commandManager.getKeyMappings());
    editHolder.addListener(this);
    setWantsKeyboardFocus(true);
    setSize(1280, 800);
}

MainComponent::~MainComponent()
{
    saveKeyMappings();
    saveWorkspaceLayout();
    editHolder.removeListener(this);
    removeKeyListener(commandManager.getKeyMappings());
    commandManager.setFirstCommandTarget(nullptr);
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
    statusBar.setBounds(area.removeFromBottom(statusBarHeight));

    if (!layoutInitialised)
    {
        layoutInitialised = true;
        clampWorkspaceLayout();
    }

    if (lowerMaximised && lowerVisible)
    {
        inspectorComponent.setVisible(false);
        timelineComponent.setVisible(false);
        contentBrowser.setVisible(false);
        leftSplitter.setVisible(false);
        rightSplitter.setVisible(false);
        lowerSplitter.setVisible(false);
        lowerZone.setVisible(true);
        lowerZone.setBounds(area);
        return;
    }

    clampWorkspaceLayout();
    inspectorComponent.setVisible(leftVisible);
    contentBrowser.setVisible(rightVisible);
    lowerZone.setVisible(lowerVisible);
    timelineComponent.setVisible(true);

    auto upper = area;
    if (lowerVisible)
    {
        lowerZone.setBounds(upper.removeFromBottom(lowerHeight));
        lowerSplitter.setVisible(true);
        lowerSplitter.setBounds(upper.removeFromBottom(splitterSize));
    }
    else
    {
        lowerZone.setBounds({});
        lowerSplitter.setVisible(false);
    }

    if (leftVisible)
    {
        inspectorComponent.setBounds(upper.removeFromLeft(leftWidth));
        leftSplitter.setVisible(true);
        leftSplitter.setBounds(upper.removeFromLeft(splitterSize));
    }
    else
    {
        inspectorComponent.setBounds({});
        leftSplitter.setVisible(false);
    }

    if (rightVisible)
    {
        contentBrowser.setBounds(upper.removeFromRight(rightWidth));
        rightSplitter.setVisible(true);
        rightSplitter.setBounds(upper.removeFromRight(splitterSize));
    }
    else
    {
        contentBrowser.setBounds({});
        rightSplitter.setVisible(false);
    }
    timelineComponent.setBounds(upper);
}

void MainComponent::clampWorkspaceLayout()
{
    leftWidth = juce::jlimit(minSideWidth, maxSideWidth, leftWidth);
    rightWidth = juce::jlimit(minSideWidth, maxSideWidth, rightWidth);
    lowerHeight = juce::jlimit(minLowerHeight, maxLowerHeight, lowerHeight);

    const int contentWidth = getWidth();
    if (contentWidth < 1100 && leftVisible && rightVisible)
        rightVisible = false;

    const int splitters = (leftVisible ? splitterSize : 0) + (rightVisible ? splitterSize : 0);
    const int allowedSides = juce::jmax(0, contentWidth - minProjectWidth - splitters);
    if (leftVisible && rightVisible && leftWidth + rightWidth > allowedSides)
        rightWidth = juce::jmax(minSideWidth, allowedSides - leftWidth);
    else if (leftVisible && leftWidth > allowedSides)
        leftWidth = juce::jmax(minSideWidth, allowedSides);
    else if (rightVisible && rightWidth > allowedSides)
        rightWidth = juce::jmax(minSideWidth, allowedSides);

    const int contentHeight = getHeight() - titleBarHeight - transportBarHeight - statusBarHeight;
    lowerHeight = juce::jmin(lowerHeight, juce::jmax(minLowerHeight, contentHeight - 160));
}

void MainComponent::setLeftVisible(bool visible)
{
    leftVisible = visible;
    if (visible)
    {
        leftWidth = savedLeftWidth;
        if (getWidth() < 1100)
            rightVisible = false;
    }
    resized();
    saveWorkspaceLayout();
}

void MainComponent::setRightVisible(bool visible)
{
    rightVisible = visible;
    if (visible)
    {
        rightWidth = savedRightWidth;
        if (getWidth() < 1100)
            leftVisible = false;
    }
    resized();
    saveWorkspaceLayout();
}

void MainComponent::setLowerVisible(bool visible)
{
    lowerVisible = visible;
    if (visible)
        lowerHeight = savedLowerHeight;
    else
        lowerMaximised = false;
    resized();
    saveWorkspaceLayout();
}

void MainComponent::setLowerMaximised(bool maximised)
{
    lowerMaximised = maximised;
    lowerVisible = true;
    if (lowerZone.isMaximised() != maximised)
        lowerZone.setMaximised(maximised);
    resized();
    saveWorkspaceLayout();
}

void MainComponent::loadWorkspaceLayout()
{
    const int version = settings->getIntValue("workspaceLayoutVersion", 0);
    if (version >= 2)
    {
        leftWidth = settings->getIntValue("workspaceLeftWidth", 260);
        rightWidth = settings->getIntValue("workspaceRightWidth", 280);
        lowerHeight = settings->getIntValue("workspaceLowerHeight", 300);
        leftVisible = settings->getBoolValue("workspaceLeftVisible", true);
        rightVisible = settings->getBoolValue("workspaceRightVisible", true);
        lowerVisible = settings->getBoolValue("workspaceLowerVisible", true);
        lowerMaximised = settings->getBoolValue("workspaceLowerMaximised", false);
    }
    else
    {
        leftWidth = settings->getIntValue("inspectorWidth", 260);
        rightWidth = settings->getIntValue("browserWidth", 280);
        lowerHeight = settings->getIntValue("detailHeight", 300);
        leftVisible = !settings->getBoolValue("inspectorCollapsed", false);
        rightVisible = !settings->getBoolValue("browserCollapsed", false);
        lowerVisible = !settings->getBoolValue("detailCollapsed", false);
    }
    savedLeftWidth = juce::jmax(minSideWidth, leftWidth);
    savedRightWidth = juce::jmax(minSideWidth, rightWidth);
    savedLowerHeight = juce::jmax(minLowerHeight, lowerHeight);
    timelineComponent.setTrackHeaderWidth(
        settings->getIntValue("workspaceTrackHeaderWidth", timelineComponent.getTrackHeaderWidth()));
}

void MainComponent::saveWorkspaceLayout()
{
    if (settings == nullptr)
        return;
    settings->setValue("workspaceLayoutVersion", 2);
    settings->setValue("workspaceLeftWidth", leftWidth);
    settings->setValue("workspaceRightWidth", rightWidth);
    settings->setValue("workspaceLowerHeight", lowerHeight);
    settings->setValue("workspaceLeftVisible", leftVisible);
    settings->setValue("workspaceRightVisible", rightVisible);
    settings->setValue("workspaceLowerVisible", lowerVisible);
    settings->setValue("workspaceLowerMaximised", lowerMaximised);
    settings->setValue("workspaceTrackHeaderWidth", timelineComponent.getTrackHeaderWidth());
    settings->setValue("workspaceLowerTab", lowerZone.getActiveTab() == LowerZoneComponent::Tab::mixer ? "mixer" : "editor");
    settings->saveIfNeeded();
}

juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Transport", "Track", "View", "Plugins" };
}

juce::PopupMenu MainComponent::getMenuForIndex(int index, const juce::String&)
{
    juce::PopupMenu menu;
    if (index == 0)
    {
        menu.addCommandItem(&commandManager, EmberCommand::newProject);
        menu.addCommandItem(&commandManager, EmberCommand::openProject);
        menu.addCommandItem(&commandManager, EmberCommand::saveProject);
        menu.addCommandItem(&commandManager, EmberCommand::saveProjectAs);
        menu.addSeparator();
        menu.addItem(100, "Import MIDI…");
        menu.addItem(101, "Export selected MIDI clip…", dynamic_cast<te::MidiClip*>(editHolder.getSelectedClip()) != nullptr);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, EmberCommand::exportAudio);
        menu.addCommandItem(&commandManager, EmberCommand::audioSettings);
    }
    else if (index == 1)
    {
        menu.addCommandItem(&commandManager, EmberCommand::undo);
        menu.addCommandItem(&commandManager, EmberCommand::redo);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, EmberCommand::cutSelection);
        menu.addCommandItem(&commandManager, EmberCommand::copySelection);
        menu.addCommandItem(&commandManager, EmberCommand::pasteSelection);
        menu.addCommandItem(&commandManager, EmberCommand::selectAll);
        menu.addSeparator();
        menu.addCommandItem(&commandManager, EmberCommand::duplicateClip);
        menu.addCommandItem(&commandManager, EmberCommand::splitClip);
        menu.addCommandItem(&commandManager, EmberCommand::deleteSelection);
        menu.addSeparator();
        menu.addItem(102, "Key Commands…");
        menu.addItem(103, "Show Toolbox on Right-Click", true,
                     toolPreferences.showToolboxOnRightClick);
    }
    else if (index == 2)
    {
        menu.addCommandItem(&commandManager, EmberCommand::playPause);
        menu.addCommandItem(&commandManager, EmberCommand::stop);
        menu.addCommandItem(&commandManager, EmberCommand::record);
        menu.addCommandItem(&commandManager, EmberCommand::toggleLoop);
        menu.addCommandItem(&commandManager, EmberCommand::toggleMetronome);
    }
    else if (index == 3)
    {
        menu.addItem(200, "Add Audio Track");
        menu.addItem(201, "Add Instrument Track");
        menu.addItem(202, "Add MIDI Track");
        menu.addItem(203, "Add Group Track");
        menu.addItem(204, "Add FX Channel Track");
    }
    else if (index == 4)
    {
        menu.addCommandItem(&commandManager, EmberCommand::toggleInspector);
        menu.addCommandItem(&commandManager, EmberCommand::showEditor);
        menu.addCommandItem(&commandManager, EmberCommand::showBrowser);
        menu.addCommandItem(&commandManager, EmberCommand::showMixer);
        menu.addCommandItem(&commandManager, EmberCommand::maximiseFocusedZone);
    }
    else if (index == 5)
    {
        menu.addCommandItem(&commandManager, EmberCommand::pluginManager);
        menu.addSeparator();
        pluginMenuItems.clear();
        for (const auto& description : engine.getEngine().getPluginManager().knownPluginList.getTypes())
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

void MainComponent::menuItemSelected(int item, int)
{
    if (item == 100) importMidi();
    else if (item == 101) exportMidi();
    else if (item == 102) showKeyCommands();
    else if (item == 103)
    {
        toolPreferences.showToolboxOnRightClick = !toolPreferences.showToolboxOnRightClick;
        timelineComponent.setToolPreferences(toolPreferences);
        settings->setValue("showToolboxOnRightClick", toolPreferences.showToolboxOnRightClick);
        settings->saveIfNeeded();
    }
    else if (item >= 200 && item <= 204)
        editHolder.addTypedTrack(static_cast<TrackRole>(item - 200));
    else if (item >= 1000)
    {
        const int plugin = item - 1000;
        if (juce::isPositiveAndBelow(plugin, static_cast<int>(pluginMenuItems.size())))
            editHolder.addExternalPluginToTrack(editHolder.getSelectedTrackID(), pluginMenuItems[static_cast<size_t>(plugin)]);
    }
}

void MainComponent::getAllCommands(juce::Array<juce::CommandID>& commands)
{
    commands.addArray({ EmberCommand::newProject, EmberCommand::openProject, EmberCommand::saveProject,
                        EmberCommand::saveProjectAs, EmberCommand::undo, EmberCommand::redo,
                        EmberCommand::playPause, EmberCommand::stop, EmberCommand::record,
                        EmberCommand::toggleLoop, EmberCommand::toggleMetronome,
                        EmberCommand::cutSelection,
                        EmberCommand::copySelection, EmberCommand::pasteSelection,
                        EmberCommand::selectAll, EmberCommand::deleteSelection,
                        EmberCommand::splitClip, EmberCommand::duplicateClip,
                        EmberCommand::toolObject, EmberCommand::toolRange, EmberCommand::toolSplit,
                        EmberCommand::toolGlue, EmberCommand::toolErase, EmberCommand::toolZoom,
                        EmberCommand::toolMute, EmberCommand::toolDraw, EmberCommand::toolPlay,
                        EmberCommand::toolColour, EmberCommand::previousTool, EmberCommand::nextTool,
                        EmberCommand::zoomIn, EmberCommand::zoomOut,
                        EmberCommand::showProject, EmberCommand::showEditor, EmberCommand::showBrowser,
                        EmberCommand::showMixer, EmberCommand::toggleInspector, EmberCommand::toggleLowerZone,
                        EmberCommand::maximiseFocusedZone, EmberCommand::exportAudio,
                        EmberCommand::audioSettings, EmberCommand::pluginManager,
                        EmberCommand::toggleSnap });
}

void MainComponent::getCommandInfo(juce::CommandID command, juce::ApplicationCommandInfo& info)
{
    const auto commandKey = juce::ModifierKeys::commandModifier;
    switch (command)
    {
        case EmberCommand::newProject: info.setInfo("New Project", "Create a new Ember project", "File", 0); info.addDefaultKeypress('n', commandKey); break;
        case EmberCommand::openProject: info.setInfo("Open Project…", "Open an Ember project", "File", 0); info.addDefaultKeypress('o', commandKey); break;
        case EmberCommand::saveProject: info.setInfo("Save Project", "Save the current project", "File", 0); info.addDefaultKeypress('s', commandKey); break;
        case EmberCommand::saveProjectAs: info.setInfo("Save Project As…", "Save to a new project file", "File", 0); info.addDefaultKeypress('s', commandKey | juce::ModifierKeys::shiftModifier); break;
        case EmberCommand::undo: info.setInfo("Undo", "Undo the last edit", "Edit", 0); info.addDefaultKeypress('z', commandKey); break;
        case EmberCommand::redo: info.setInfo("Redo", "Redo the last edit", "Edit", 0); info.addDefaultKeypress('z', commandKey | juce::ModifierKeys::shiftModifier); break;
        case EmberCommand::playPause: info.setInfo("Play / Pause", "Start or pause playback", "Transport", 0); info.addDefaultKeypress(juce::KeyPress::spaceKey, 0); break;
        case EmberCommand::stop: info.setInfo("Stop", "Stop playback and return to the previous position", "Transport", 0); info.addDefaultKeypress(juce::KeyPress::numberPad0, 0); break;
        case EmberCommand::record: info.setInfo("Record", "Start recording armed tracks", "Transport", 0); info.addDefaultKeypress(juce::KeyPress::numberPadMultiply, 0); break;
        case EmberCommand::toggleLoop: info.setInfo("Cycle", "Toggle cycle playback", "Transport", 0); info.addDefaultKeypress(juce::KeyPress::numberPadDivide, 0); break;
        case EmberCommand::toggleMetronome: info.setInfo("Metronome", "Toggle the metronome click", "Transport", 0); info.addDefaultKeypress('c', 0); break;
        case EmberCommand::toggleSnap: info.setInfo("Snap", "Toggle timeline snapping", "Transport", 0); info.addDefaultKeypress('j', 0); break;
        case EmberCommand::cutSelection: info.setInfo("Cut", "Cut selected clips", "Edit", 0); info.addDefaultKeypress('x', commandKey); break;
        case EmberCommand::copySelection: info.setInfo("Copy", "Copy selected clips", "Edit", 0); info.addDefaultKeypress('c', commandKey); break;
        case EmberCommand::pasteSelection: info.setInfo("Paste", "Paste clips at the playhead", "Edit", 0); info.addDefaultKeypress('v', commandKey); break;
        case EmberCommand::selectAll: info.setInfo("Select All Clips", "Select every clip in the Project", "Edit", 0); info.addDefaultKeypress('a', commandKey); break;
        case EmberCommand::deleteSelection: info.setInfo("Delete", "Delete the selected clip or track", "Edit", 0); info.addDefaultKeypress(juce::KeyPress::deleteKey, 0); break;
        case EmberCommand::splitClip: info.setInfo("Split at Playhead", "Split selected clips", "Edit", 0); info.addDefaultKeypress('b', commandKey); break;
        case EmberCommand::duplicateClip: info.setInfo("Duplicate", "Duplicate selected clips or tracks", "Edit", 0); info.addDefaultKeypress('d', commandKey); break;
        case EmberCommand::toolObject: info.setInfo("Object Selection Tool", "Select and edit Events and Parts", "Tools", 0); info.addDefaultKeypress('1', 0); break;
        case EmberCommand::toolRange: info.setInfo("Range Selection Tool", "Select content across time and tracks", "Tools", 0); info.addDefaultKeypress('2', 0); break;
        case EmberCommand::toolSplit: info.setInfo("Split Tool", "Split Events and Parts", "Tools", 0); info.addDefaultKeypress('3', 0); break;
        case EmberCommand::toolGlue: info.setInfo("Glue Tool", "Join adjacent Events or Parts", "Tools", 0); info.addDefaultKeypress('4', 0); break;
        case EmberCommand::toolErase: info.setInfo("Erase Tool", "Remove Events or Parts", "Tools", 0); info.addDefaultKeypress('5', 0); break;
        case EmberCommand::toolZoom: info.setInfo("Zoom Tool", "Zoom the Project display", "Tools", 0); info.addDefaultKeypress('6', 0); break;
        case EmberCommand::toolMute: info.setInfo("Mute Tool", "Mute or unmute Events and Parts", "Tools", 0); info.addDefaultKeypress('7', 0); break;
        case EmberCommand::toolDraw: info.setInfo("Draw Tool", "Draw Audio or MIDI Parts", "Tools", 0); info.addDefaultKeypress('8', 0); break;
        case EmberCommand::toolPlay: info.setInfo("Play Tool", "Audition from the pointer", "Tools", 0); info.addDefaultKeypress('9', 0); break;
        case EmberCommand::toolColour: info.setInfo("Color Tool", "Apply track color to Events and Parts", "Tools", 0); break;
        case EmberCommand::previousTool: info.setInfo("Previous Tool", "Select the previous Project tool", "Tools", 0); info.addDefaultKeypress(juce::KeyPress::F9Key, 0); break;
        case EmberCommand::nextTool: info.setInfo("Next Tool", "Select the next Project tool", "Tools", 0); info.addDefaultKeypress(juce::KeyPress::F10Key, 0); break;
        case EmberCommand::zoomIn: info.setInfo("Zoom In", "Increase Project horizontal zoom", "Zoom", 0); info.addDefaultKeypress('h', 0); break;
        case EmberCommand::zoomOut: info.setInfo("Zoom Out", "Decrease Project horizontal zoom", "Zoom", 0); info.addDefaultKeypress('g', 0); break;
        case EmberCommand::showProject: info.setInfo("Project", "Focus the Project timeline", "View", 0); info.addDefaultKeypress(juce::KeyPress::F5Key, 0); break;
        case EmberCommand::showEditor: info.setInfo("Editor", "Open the contextual lower editor", "View", 0); info.addDefaultKeypress(juce::KeyPress::F7Key, 0); break;
        case EmberCommand::showBrowser: info.setInfo("Browser", "Show or hide the Browser", "View", 0); info.addDefaultKeypress(juce::KeyPress::F8Key, 0); break;
        case EmberCommand::showMixer: info.setInfo("MixConsole", "Open the MixConsole", "View", 0); info.addDefaultKeypress(juce::KeyPress::F3Key, 0); break;
        case EmberCommand::toggleInspector: info.setInfo("Inspector", "Show or hide the Inspector", "View", 0); break;
        case EmberCommand::toggleLowerZone: info.setInfo("Lower Zone", "Show or hide the lower zone", "View", 0); break;
        case EmberCommand::maximiseFocusedZone: info.setInfo("Maximise Current Zone", "Maximise or restore the lower zone", "View", 0); info.addDefaultKeypress(juce::KeyPress::spaceKey, commandKey); break;
        case EmberCommand::exportAudio: info.setInfo("Export Audio…", "Render the project or stems", "File", 0); break;
        case EmberCommand::audioSettings: info.setInfo("Audio & MIDI Settings…", "Configure audio and MIDI devices", "Settings", 0); break;
        case EmberCommand::pluginManager: info.setInfo("VST3 Plugin Manager…", "Scan and manage plugins", "Plugins", 0); break;
        default: break;
    }
}

bool MainComponent::perform(const InvocationInfo& invocation)
{
    switch (invocation.commandID)
    {
        case EmberCommand::newProject: editHolder.createNewEdit(); return true;
        case EmberCommand::openProject: openProject(); return true;
        case EmberCommand::saveProject: editHolder.saveCurrentEdit(); return true;
        case EmberCommand::saveProjectAs: editHolder.saveEditAs(); return true;
        case EmberCommand::undo: editHolder.undo(); return true;
        case EmberCommand::redo: editHolder.redo(); return true;
        case EmberCommand::playPause: editHolder.isPlaying() ? editHolder.stop() : editHolder.play(); return true;
        case EmberCommand::stop: editHolder.stop(); return true;
        case EmberCommand::record: editHolder.record(); return true;
        case EmberCommand::toggleLoop: editHolder.toggleLoop(); return true;
        case EmberCommand::toggleMetronome: editHolder.setMetronomeEnabled(!editHolder.isMetronomeEnabled()); return true;
        case EmberCommand::toggleSnap: editHolder.toggleTimelineSnap(); return true;
        case EmberCommand::cutSelection: return editHolder.getSelectionRange().isValid()
            ? editHolder.cutSelectionRange() : editHolder.cutSelectedClips();
        case EmberCommand::copySelection: return editHolder.getSelectionRange().isValid()
            ? editHolder.copySelectionRange() : editHolder.copySelectedClips();
        case EmberCommand::pasteSelection: return editHolder.pasteClipsAt(editHolder.getPosition());
        case EmberCommand::selectAll: return editHolder.selectAllClips();
        case EmberCommand::deleteSelection:
        {
            if (editHolder.getSelectionRange().isValid())
                return editHolder.deleteSelectionRange();
            if (!editHolder.getSelectedClipIDs().isEmpty()
                || editHolder.getSelectedClipID().isValid())
                return editHolder.deleteSelectedClips();

            auto trackIDs = editHolder.getSelectedTrackIDs();
            if (trackIDs.isEmpty() && editHolder.getSelectedTrackID().isValid())
                trackIDs.add(editHolder.getSelectedTrackID());
            bool nonEmpty = false;
            if (auto* edit = editHolder.getEdit())
                for (auto id : trackIDs)
                    if (auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, id)))
                        nonEmpty = nonEmpty || !track->getClips().isEmpty();
            if (nonEmpty && !juce::AlertWindow::showOkCancelBox(juce::AlertWindow::WarningIcon,
                    "Delete Track", "The selected track set contains clips. Delete it and all of its contents?",
                    "Delete", "Cancel", this))
                return true;
            return editHolder.deleteSelectedTracks();
        }
        case EmberCommand::splitClip: return editHolder.splitSelectedClips(editHolder.getPosition());
        case EmberCommand::duplicateClip:
            if (editHolder.getSelectionRange().isValid())
                return editHolder.duplicateSelectionRange();
            return !editHolder.getSelectedClipIDs().isEmpty()
                ? editHolder.duplicateSelectedClips() : editHolder.duplicateSelectedTracks();
        case EmberCommand::toolObject: timelineComponent.setActiveTool(0); return true;
        case EmberCommand::toolRange: timelineComponent.setActiveTool(1); return true;
        case EmberCommand::toolSplit: timelineComponent.setActiveTool(2); return true;
        case EmberCommand::toolGlue: timelineComponent.setActiveTool(3); return true;
        case EmberCommand::toolErase: timelineComponent.setActiveTool(4); return true;
        case EmberCommand::toolZoom: timelineComponent.setActiveTool(5); return true;
        case EmberCommand::toolMute: timelineComponent.setActiveTool(6); return true;
        case EmberCommand::toolDraw: timelineComponent.setActiveTool(7); return true;
        case EmberCommand::toolPlay: timelineComponent.setActiveTool(8); return true;
        case EmberCommand::toolColour: timelineComponent.setActiveTool(9); return true;
        case EmberCommand::previousTool: timelineComponent.setActiveTool(
            juce::jmax(0, static_cast<int>(timelineComponent.getActiveTool()) - 1)); return true;
        case EmberCommand::nextTool: timelineComponent.setActiveTool(
            juce::jmin(9, static_cast<int>(timelineComponent.getActiveTool()) + 1)); return true;
        case EmberCommand::zoomIn: timelineComponent.setHorizontalZoom(
            timelineComponent.getHorizontalZoom() * 1.25); return true;
        case EmberCommand::zoomOut: timelineComponent.setHorizontalZoom(
            timelineComponent.getHorizontalZoom() / 1.25); return true;
        case EmberCommand::showProject: setLowerMaximised(false); timelineComponent.grabKeyboardFocus(); return true;
        case EmberCommand::showEditor: lowerZone.showTab(LowerZoneComponent::Tab::editor); setLowerVisible(true); return true;
        case EmberCommand::showBrowser: setRightVisible(!rightVisible); return true;
        case EmberCommand::showMixer: lowerZone.showTab(LowerZoneComponent::Tab::mixer); setLowerVisible(true); return true;
        case EmberCommand::toggleInspector: setLeftVisible(!leftVisible); return true;
        case EmberCommand::toggleLowerZone: setLowerVisible(!lowerVisible); return true;
        case EmberCommand::maximiseFocusedZone: setLowerMaximised(!lowerMaximised); return true;
        case EmberCommand::exportAudio:
        {
            auto exportDialog = std::make_unique<ExportDialogComponent>(editHolder);
            exportDialog->setSize(620, 500);
            juce::DialogWindow::LaunchOptions options;
            options.dialogTitle = "Ember — Export Audio";
            options.dialogBackgroundColour = EmberColours::graphite;
            options.content.setOwned(exportDialog.release());
            options.escapeKeyTriggersCloseButton = true;
            options.useNativeTitleBar = true;
            options.resizable = false;
            options.launchAsync();
            return true;
        }
        case EmberCommand::audioSettings: showAudioSettings(); return true;
        case EmberCommand::pluginManager: showPluginManager(); return true;
        default: return false;
    }
}

void MainComponent::openProject()
{
    auto chooser = std::make_shared<juce::FileChooser>("Open Project", juce::File{}, "*.ember");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this, chooser](const juce::FileChooser& selected)
        {
            if (selected.getResult() != juce::File{})
                editHolder.loadEdit(selected.getResult());
        });
}

void MainComponent::importMidi()
{
    auto chooser = std::make_shared<juce::FileChooser>("Import MIDI", juce::File{}, "*.mid;*.midi");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this, chooser](const juce::FileChooser& selected)
        {
            if (selected.getResult() != juce::File{})
                editHolder.importMidiFile(selected.getResult(), editHolder.getPosition());
        });
}

void MainComponent::exportMidi()
{
    auto chooser = std::make_shared<juce::FileChooser>("Export MIDI Clip", juce::File{}, "*.mid");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [this, chooser](const juce::FileChooser& selected)
        {
            if (selected.getResult() != juce::File{})
                editHolder.exportSelectedMidiFile(selected.getResult());
        });
}

void MainComponent::loadKeyMappings()
{
    auto* mappings = commandManager.getKeyMappings();
    if (mappings == nullptr || settings == nullptr)
        return;
    mappings->resetToDefaultMappings();
    const auto xmlText = settings->getValue("keyCommands");
    if (xmlText.isNotEmpty())
        if (auto xml = juce::parseXML(xmlText))
            mappings->restoreFromXml(*xml);
}

void MainComponent::saveKeyMappings()
{
    auto* mappings = commandManager.getKeyMappings();
    if (mappings == nullptr || settings == nullptr)
        return;
    if (auto xml = mappings->createXml(true))
        settings->setValue("keyCommands", xml->toString());
    settings->saveIfNeeded();
}

void MainComponent::showKeyCommands()
{
    auto* mappings = commandManager.getKeyMappings();
    if (mappings == nullptr)
        return;
    auto editor = std::make_unique<juce::KeyMappingEditorComponent>(*mappings, true);
    editor->setSize(720, 560);
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Ember — Key Commands";
    options.dialogBackgroundColour = EmberColours::graphite;
    options.content.setOwned(editor.release());
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.launchAsync();
}

void MainComponent::showAudioSettings()
{
    auto selector = std::make_unique<juce::AudioDeviceSelectorComponent>(
        engine.getDeviceManager().deviceManager, 0, 2, 1, 2, true, true, true, false);
    selector->setSize(640, 520);
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Ember — Audio & MIDI Settings";
    options.dialogBackgroundColour = EmberColours::graphite;
    options.content.setOwned(selector.release());
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.launchAsync();
}

void MainComponent::showPluginManager()
{
    const auto directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Ember");
    directory.createDirectory();
    auto list = std::make_unique<juce::PluginListComponent>(
        engine.getEngine().getPluginManager().pluginFormatManager,
        engine.getEngine().getPluginManager().knownPluginList,
        directory.getChildFile("plugin-scan-deadman.txt"), settings.get(), false);
    list->setSize(760, 540);
    list->setScanDialogText("Scanning VST3 plugins", "Ember is checking installed plugins…");
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Ember — VST3 Plugin Manager";
    options.dialogBackgroundColour = EmberColours::graphite;
    options.content.setOwned(list.release());
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.launchAsync();
}

void MainComponent::editChanged()
{
    commandManager.commandStatusChanged();
    repaint();
}

void MainComponent::selectionChanged()
{
    commandManager.commandStatusChanged();
}
