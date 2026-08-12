#include "EditHolder.h"
#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include "../Plugins/EmberEffects.h"
#include "../Content/StarterContent.h"
#include <random>

namespace
{
    const juce::Identifier emberRoleProperty { "emberRole" };
    const juce::Identifier emberColourProperty { "emberColour" };
    const juce::Identifier emberTrackOrderProperty { "emberTrackOrder" };
    const juce::Identifier emberClipColourProperty { "emberClipColour" };
    const juce::Identifier emberSharedPartProperty { "emberSharedPart" };

    juce::String roleToString(TrackRole role)
    {
        switch (role)
        {
            case TrackRole::audio:       return "audio";
            case TrackRole::instrument:  return "instrument";
            case TrackRole::midi:        return "midi";
            case TrackRole::group:       return "group";
            case TrackRole::fxChannel:   return "fx";
        }
        return "audio";
    }

    TrackRole roleFromString(const juce::String& value)
    {
        if (value == "instrument") return TrackRole::instrument;
        if (value == "midi") return TrackRole::midi;
        if (value == "bus" || value == "group") return TrackRole::group;
        if (value == "return" || value == "fx") return TrackRole::fxChannel;
        return TrackRole::audio;
    }

    juce::Colour fallbackTrackColour(const juce::String& name)
    {
        static const std::array<juce::Colour, 8> palette {
            juce::Colour(0xff7fa79a), juce::Colour(0xffd88a4b), juce::Colour(0xff829ac7), juce::Colour(0xffbd7f91),
            juce::Colour(0xff9b8bc2), juce::Colour(0xffc3a46f), juce::Colour(0xff76a7b7), juce::Colour(0xffa58e79)
        };
        return palette[static_cast<size_t>(std::abs(name.hashCode()) % static_cast<int>(palette.size()))];
    }

    te::AutomatableParameter* findAutomationParameter(te::Edit* edit,
                                                       const AutomationTarget& target)
    {
        if (edit == nullptr || target.pluginID.isInvalid())
            return nullptr;
        auto plugin = edit->getPluginCache().getPluginFor(target.pluginID);
        if (plugin == nullptr || plugin->getOwnerTrack() == nullptr
            || plugin->getOwnerTrack()->itemID != target.trackID)
            return nullptr;
        for (auto* parameter : plugin->getAutomatableParameters())
            if (parameter != nullptr && parameter->paramID == target.parameterID)
                return parameter;
        return nullptr;
    }
}

struct EditHolder::MeterConnection
{
    MeterConnection(te::EditItemID trackID_, te::LevelMeterPlugin* meter_)
        : trackID(trackID_), plugin(meter_)
    {
        if (auto* meter = dynamic_cast<te::LevelMeterPlugin*>(plugin.get()))
            meter->measurer.addClient(client);
    }

    ~MeterConnection()
    {
        if (auto* meter = dynamic_cast<te::LevelMeterPlugin*>(plugin.get()))
            meter->measurer.removeClient(client);
    }

    te::EditItemID trackID;
    te::Plugin::Ptr plugin;
    te::LevelMeasurer::Client client;
    float leftDb = -100.0f;
    float rightDb = -100.0f;
    float averageDb = -100.0f;
    bool clipped = false;
};

EditHolder::EditHolder(EmberEngine& engine)
    : emberEngine(engine)
{
    createNewEdit();
    emberEngine.getDeviceManager().deviceManager.addMidiInputDeviceCallback({}, this);
    startTimerHz(30);
}

EditHolder::~EditHolder()
{
    *renderOwnerAlive = false;
    if (renderHandle != nullptr)
        renderHandle->cancel();
    renderHandle.reset();
    stopTimer();
    cancelPendingUpdate();
    emberEngine.getDeviceManager().deviceManager.removeMidiInputDeviceCallback({}, this);
    clearMeterConnections();
    if (edit != nullptr)
    {
        edit->getTransport().stop(true, true);
    }
}

void EditHolder::createNewEdit()
{
    clearMeterConnections();
    projectViewState = {};
    edit = emberEngine.createNewEdit();
    currentFile = juce::File{};
    selectedTrackID = {};
    selectedClipID = {};
    selectedTrackIDs.clear();
    selectedClipIDs.clear();
    selectionRange = {};
    clipClipboard.clear();
    setupEdit();

    notifyEditChanged();
    notifySelectionChanged();
    notifyTimelineSettingsChanged();
}

void EditHolder::loadEdit(const juce::File& file)
{
    clearMeterConnections();
    edit = emberEngine.loadEdit(file, &projectViewState);
    currentFile = file;
    selectedTrackID = {};
    selectedClipID = {};
    selectedTrackIDs.clear();
    selectedClipIDs.clear();
    selectionRange = {};
    clipClipboard.clear();
    setupEdit();
    notifyEditChanged();
    notifySelectionChanged();
    notifyTimelineSettingsChanged();
}

bool EditHolder::saveEdit(const juce::File& file)
{
    if (edit != nullptr)
    {
        for (auto* track : getAudioTracks())
        {
            if (!track->state.hasProperty(emberRoleProperty))
                track->state.setProperty(emberRoleProperty, roleToString(getTrackRole(track->itemID)), nullptr);
            if (!track->state.hasProperty(emberColourProperty))
                track->state.setProperty(emberColourProperty,
                    static_cast<juce::int64>(fallbackTrackColour(track->getName()).getARGB()), nullptr);
        }
        const bool saved = emberEngine.saveEdit(*edit, file, projectViewState);
        if (saved)
            currentFile = file.withFileExtension("ember");
        return saved;
    }
    return false;
}

bool EditHolder::saveCurrentEdit()
{
    return currentFile != juce::File{} ? saveEdit(currentFile) : saveEditAs();
}

bool EditHolder::saveEditAs()
{
    auto chooser = std::make_shared<juce::FileChooser>("Save Edit", juce::File{}, "*.ember");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [this, chooser](const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file != juce::File{})
                saveEdit(file);
        });
    return false;
}

void EditHolder::setupEdit()
{
    if (edit == nullptr)
        return;

    edit->playInStopEnabled = true;

    auto physicalTracks = te::getAudioTracks(*edit);
    int nextOrder = 0;
    for (auto* track : physicalTracks)
        if (track->state.hasProperty(emberTrackOrderProperty))
            nextOrder = juce::jmax(nextOrder,
                static_cast<int>(track->state.getProperty(emberTrackOrderProperty)) + 1);
    for (auto* track : physicalTracks)
        if (!track->state.hasProperty(emberTrackOrderProperty))
            track->state.setProperty(emberTrackOrderProperty, nextOrder++, nullptr);

    emberEngine.initialiseAudioDevices();

    edit->getTransport().ensureContextAllocated();
    restoreMidiLearnMappings();

    int trackNum = 0;
    for (auto instance : edit->getAllInputDevices())
    {
        if (instance->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
        {
            auto audioTracks = getAudioTracks();
            if (trackNum < audioTracks.size())
            {
                if (auto* t = audioTracks[trackNum])
                {
                    const auto result = instance->setTarget(t->itemID, true, &edit->getUndoManager(), 0);
                    juce::ignoreUnused(result);
                    instance->setRecordingEnabled(t->itemID, true);
                    trackNum++;
                }
            }
        }
    }

    rebuildMeterConnections();
}

void EditHolder::play()
{
    if (edit != nullptr)
    {
        edit->getTransport().play(false);
        notifyTransportChanged();
    }
}

void EditHolder::stop()
{
    if (auditionActive)
    {
        cancelAudition();
        return;
    }
    if (edit != nullptr)
    {
        edit->getTransport().stop(false, false);
        notifyTransportChanged();
    }
}

void EditHolder::record()
{
    if (edit != nullptr)
    {
        edit->getTransport().record(false);
        notifyTransportChanged();
    }
}

void EditHolder::toggleLoop()
{
    if (edit != nullptr)
    {
        auto& transport = edit->getTransport();
        transport.looping = !transport.looping;
        notifyTransportChanged();
    }
}

void EditHolder::undo()
{
    if (edit != nullptr)
    {
        edit->undo();
        synchroniseVolumeParameters();
        notifyEditChanged();
    }
}

void EditHolder::redo()
{
    if (edit != nullptr)
    {
        edit->redo();
        synchroniseVolumeParameters();
        notifyEditChanged();
    }
}

bool EditHolder::isPlaying() const
{
    return edit != nullptr && edit->getTransport().isPlaying();
}

bool EditHolder::isRecording() const
{
    return edit != nullptr && edit->getTransport().isRecording();
}

bool EditHolder::isLooping() const
{
    return edit != nullptr && edit->getTransport().looping;
}

double EditHolder::getTempo() const
{
    return edit != nullptr ? edit->tempoSequence.getTempoAt(tracktion::TimePosition()).getBpm() : 120.0;
}

void EditHolder::setTempo(double bpm)
{
    if (edit == nullptr)
        return;
    beginTransaction("Set tempo");
    edit->tempoSequence.getTempoAt(tracktion::TimePosition()).setBpm(
        juce::jlimit(te::TempoSetting::minBPM, te::TempoSetting::maxBPM, bpm));
    notifyEditChanged();
}

bool EditHolder::isMetronomeEnabled() const
{
    return edit != nullptr && edit->clickTrackEnabled.get();
}

void EditHolder::setMetronomeEnabled(bool enabled)
{
    if (edit == nullptr || isMetronomeEnabled() == enabled)
        return;
    beginTransaction("Toggle metronome");
    edit->clickTrackEnabled.setValue(enabled, &edit->getUndoManager());
    notifyTransportChanged();
}

bool EditHolder::isPunchEnabled() const
{
    return edit != nullptr && edit->recordingPunchInOut.get();
}

void EditHolder::setPunchEnabled(bool enabled)
{
    if (edit == nullptr || isPunchEnabled() == enabled)
        return;
    edit->recordingPunchInOut = enabled;
    notifyTransportChanged();
}

tracktion::TimePosition EditHolder::getPosition() const
{
    if (edit != nullptr)
        return edit->getTransport().getPosition();
    return {};
}

void EditHolder::setPosition(tracktion::TimePosition pos)
{
    if (edit != nullptr)
    {
        edit->getTransport().setPosition(pos);
        notifyTransportChanged();
    }
}

void EditHolder::startAudition(tracktion::TimeRange range)
{
    if (edit == nullptr || range.isEmpty())
        return;
    if (auditionActive)
        cancelAudition();
    auditionWasPlaying = edit->getTransport().isPlaying();
    auditionReturnPosition = edit->getTransport().getPosition();
    auditionEnd = range.getEnd();
    auditionActive = true;
    edit->getTransport().setPosition(range.getStart());
    edit->getTransport().play(false);
    notifyTransportChanged();
}

void EditHolder::cancelAudition()
{
    if (edit == nullptr || !auditionActive)
        return;
    const bool resume = auditionWasPlaying;
    const auto returnPosition = auditionReturnPosition;
    auditionActive = false;
    auditionWasPlaying = false;
    edit->getTransport().stop(false, false);
    edit->getTransport().setPosition(returnPosition);
    if (resume)
        edit->getTransport().play(false);
    notifyTransportChanged();
}

tracktion::TimeRange EditHolder::getLoopRange() const
{
    if (edit != nullptr)
        return edit->getTransport().getLoopRange();
    return {};
}

void EditHolder::setLoopRange(tracktion::TimeRange range)
{
    if (edit != nullptr)
    {
        edit->getTransport().setLoopRange(range);
        notifyTransportChanged();
    }
}

void EditHolder::setSelectionRange(SelectionRange range)
{
    if (range.time.getStart() < tracktion::TimePosition())
        range.time = range.time.movedToStartAt({});
    selectionRange = std::move(range);
    notifySelectionChanged();
}

void EditHolder::clearSelectionRange()
{
    if (!selectionRange.isValid())
        return;
    selectionRange = {};
    notifySelectionChanged();
}

void EditHolder::armTrackForRecording(int trackIndex, bool arm)
{
    if (edit == nullptr)
        return;

    auto audioTracks = getAudioTracks();
    if (trackIndex >= 0 && trackIndex < audioTracks.size())
    {
        if (auto* track = audioTracks[trackIndex])
        {
            for (auto instance : edit->getAllInputDevices())
            {
                if (instance->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
                {
                    if (arm)
                    {
                        const auto result = instance->setTarget(track->itemID, true, &edit->getUndoManager(), 0);
                        juce::ignoreUnused(result);
                    }
                    instance->setRecordingEnabled(track->itemID, arm);
                }
            }
            notifyTransportChanged();
        }
    }
}

bool EditHolder::isTrackArmed(int trackIndex) const
{
    if (edit == nullptr)
        return false;

    auto audioTracks = getAudioTracks();
    if (trackIndex >= 0 && trackIndex < audioTracks.size())
    {
        if (auto* track = audioTracks[trackIndex])
        {
            for (auto instance : edit->getAllInputDevices())
            {
                if (instance->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
                {
                    return instance->isRecordingEnabled(track->itemID);
                }
            }
        }
    }
    return false;
}

void EditHolder::addListener(Listener* listener)
{
    listeners.add(listener);
}

void EditHolder::removeListener(Listener* listener)
{
    listeners.remove(listener);
}

te::AudioTrack* EditHolder::getTrackAt(int trackIndex) const
{
    auto tracks = getAudioTracks();
    return juce::isPositiveAndBelow(trackIndex, tracks.size()) ? tracks[trackIndex] : nullptr;
}

juce::Array<te::AudioTrack*> EditHolder::getAudioTracks() const
{
    if (edit == nullptr)
        return {};

    auto tracks = te::getAudioTracks(*edit);
    std::stable_sort(tracks.begin(), tracks.end(), [](const auto* left, const auto* right)
    {
        const int leftOrder = left->state.hasProperty(emberTrackOrderProperty)
            ? static_cast<int>(left->state.getProperty(emberTrackOrderProperty))
            : std::numeric_limits<int>::max();
        const int rightOrder = right->state.hasProperty(emberTrackOrderProperty)
            ? static_cast<int>(right->state.getProperty(emberTrackOrderProperty))
            : std::numeric_limits<int>::max();
        return leftOrder < rightOrder;
    });
    return tracks;
}

int EditHolder::getNextTrackOrder() const
{
    int nextOrder = 0;
    if (edit != nullptr)
        for (auto* track : te::getAudioTracks(*edit))
            if (track->state.hasProperty(emberTrackOrderProperty))
                nextOrder = juce::jmax(nextOrder,
                    static_cast<int>(track->state.getProperty(emberTrackOrderProperty)) + 1);
    return nextOrder;
}

void EditHolder::normaliseTrackOrder()
{
    if (edit == nullptr)
        return;
    int index = 0;
    for (auto* track : te::getAudioTracks(*edit))
        track->state.setProperty(emberTrackOrderProperty, index++, &edit->getUndoManager());
}

void EditHolder::pruneSelection()
{
    if (edit == nullptr)
    {
        selectedTrackIDs.clear();
        selectedClipIDs.clear();
        selectedTrackID = {};
        selectedClipID = {};
        return;
    }
    selectedTrackIDs.removeIf([this](auto id)
    {
        return dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, id)) == nullptr;
    });
    selectedClipIDs.removeIf([this](auto id) { return te::findClipForID(*edit, id) == nullptr; });
    if (selectedClipID.isValid() && te::findClipForID(*edit, selectedClipID) == nullptr)
        selectedClipID = selectedClipIDs.isEmpty() ? te::EditItemID{} : selectedClipIDs.getLast();
    if (selectedTrackID.isValid()
        && dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, selectedTrackID)) == nullptr)
        selectedTrackID = selectedTrackIDs.isEmpty() ? te::EditItemID{} : selectedTrackIDs.getLast();
}

te::AudioTrack* EditHolder::getSelectedTrack() const
{
    if (edit == nullptr || selectedTrackID.isInvalid())
        return nullptr;
    return dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, selectedTrackID));
}

te::Clip* EditHolder::getSelectedClip() const
{
    if (edit == nullptr || selectedClipID.isInvalid())
        return nullptr;
    return te::findClipForID(*edit, selectedClipID);
}

SelectionSnapshot EditHolder::getSelectionSnapshot() const
{
    return { selectedTrackIDs, selectedClipIDs, selectedTrackID, selectedClipID, selectionRange };
}

bool EditHolder::isTrackSelected(te::EditItemID trackID) const
{
    if (selectedTrackIDs.contains(trackID))
        return true;
    if (edit != nullptr)
        for (auto clipID : selectedClipIDs)
            if (auto* clip = te::findClipForID(*edit, clipID))
                if (clip->getTrack() != nullptr && clip->getTrack()->itemID == trackID)
                    return true;
    return false;
}

bool EditHolder::isClipSelected(te::EditItemID clipID) const
{
    return selectedClipIDs.contains(clipID);
}

void EditHolder::setSelectedTracks(const juce::Array<te::EditItemID>& trackIDs,
                                   te::EditItemID primary)
{
    selectedTrackIDs.clear();
    selectedClipIDs.clear();
    selectedClipID = {};
    if (edit != nullptr)
        for (auto id : trackIDs)
            if (dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, id)) != nullptr
                && !selectedTrackIDs.contains(id))
                selectedTrackIDs.add(id);
    selectedTrackID = selectedTrackIDs.contains(primary) ? primary
                    : selectedTrackIDs.isEmpty() ? te::EditItemID{} : selectedTrackIDs.getLast();
    notifySelectionChanged();
}

void EditHolder::setSelectedClips(const juce::Array<te::EditItemID>& clipIDs,
                                  te::EditItemID primary)
{
    selectedTrackIDs.clear();
    selectedClipIDs.clear();
    if (edit != nullptr)
        for (auto id : clipIDs)
            if (te::findClipForID(*edit, id) != nullptr && !selectedClipIDs.contains(id))
                selectedClipIDs.add(id);
    selectedClipID = selectedClipIDs.contains(primary) ? primary
                   : selectedClipIDs.isEmpty() ? te::EditItemID{} : selectedClipIDs.getLast();
    selectedTrackID = {};
    if (auto* clip = getSelectedClip())
        if (auto* track = clip->getTrack())
            selectedTrackID = track->itemID;
    notifySelectionChanged();
}

void EditHolder::selectTrack(te::EditItemID trackID, SelectionMode mode)
{
    if (edit == nullptr || dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID)) == nullptr)
        return;

    auto next = selectedTrackIDs;
    if (mode == SelectionMode::replace || !selectedClipIDs.isEmpty())
        next = { trackID };
    else if (mode == SelectionMode::toggle)
    {
        if (next.contains(trackID)) next.removeAllInstancesOf(trackID);
        else next.add(trackID);
    }
    else
    {
        auto tracks = getAudioTracks();
        const int anchor = tracks.indexOf(dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, selectedTrackID)));
        const int target = tracks.indexOf(dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID)));
        if (anchor >= 0 && target >= 0)
        {
            next.clear();
            for (int index = juce::jmin(anchor, target); index <= juce::jmax(anchor, target); ++index)
                next.add(tracks[index]->itemID);
        }
        else
            next = { trackID };
    }
    setSelectedTracks(next, next.contains(trackID) ? trackID : te::EditItemID{});
}

void EditHolder::selectClip(te::EditItemID clipID, SelectionMode mode)
{
    if (edit == nullptr || te::findClipForID(*edit, clipID) == nullptr)
        return;

    auto next = selectedClipIDs;
    if (mode == SelectionMode::replace || !selectedTrackIDs.isEmpty())
        next = { clipID };
    else if (mode == SelectionMode::toggle)
    {
        if (next.contains(clipID)) next.removeAllInstancesOf(clipID);
        else next.add(clipID);
    }
    else
    {
        std::vector<te::Clip*> ordered;
        for (auto* track : getAudioTracks())
            for (auto* clip : track->getClips())
                ordered.push_back(clip);
        std::stable_sort(ordered.begin(), ordered.end(), [](const auto* left, const auto* right)
        {
            return left->getPosition().getStart() < right->getPosition().getStart();
        });
        const auto anchor = std::find_if(ordered.begin(), ordered.end(), [this](const auto* clip)
        {
            return clip->itemID == selectedClipID;
        });
        const auto target = std::find_if(ordered.begin(), ordered.end(), [clipID](const auto* clip)
        {
            return clip->itemID == clipID;
        });
        if (anchor != ordered.end() && target != ordered.end())
        {
            next.clear();
            const auto first = juce::jmin(std::distance(ordered.begin(), anchor), std::distance(ordered.begin(), target));
            const auto last = juce::jmax(std::distance(ordered.begin(), anchor), std::distance(ordered.begin(), target));
            for (auto index = first; index <= last; ++index)
                next.add(ordered[static_cast<size_t>(index)]->itemID);
        }
        else
            next = { clipID };
    }
    setSelectedClips(next, next.contains(clipID) ? clipID : te::EditItemID{});
}

bool EditHolder::selectAllClips()
{
    juce::Array<te::EditItemID> ids;
    for (auto* track : getAudioTracks())
        for (auto* clip : track->getClips())
            ids.add(clip->itemID);
    setSelectedClips(ids, ids.isEmpty() ? te::EditItemID{} : ids.getLast());
    return !ids.isEmpty();
}

void EditHolder::clearSelection()
{
    selectedTrackID = {};
    selectedClipID = {};
    selectedTrackIDs.clear();
    selectedClipIDs.clear();
    notifySelectionChanged();
}

void EditHolder::setTimelineSettings(const TimelineSettings& settings)
{
    if (projectViewState.timeline == settings)
        return;
    projectViewState.timeline = settings;
    notifyTimelineSettingsChanged();
}

void EditHolder::setTimelineSnapEnabled(bool enabled)
{
    auto settings = projectViewState.timeline;
    settings.snapEnabled = enabled;
    setTimelineSettings(settings);
}

void EditHolder::toggleTimelineSnap()
{
    setTimelineSnapEnabled(!projectViewState.timeline.snapEnabled);
}

void EditHolder::beginTransaction(const juce::String& name)
{
    if (edit != nullptr)
        edit->getUndoManager().beginNewTransaction(name);
}

void EditHolder::synchroniseSharedMidiPart(te::MidiClip& source)
{
    if (edit == nullptr)
        return;
    const auto sharedID = source.state.getProperty(emberSharedPartProperty).toString();
    if (sharedID.isEmpty())
        return;
    for (auto* track : getAudioTracks())
        for (auto* candidate : te::getClipsOfTypeRecursive<te::MidiClip>(*track))
            if (candidate != &source
                && candidate->state.getProperty(emberSharedPartProperty).toString() == sharedID)
                candidate->getSequence().copyFrom(source.getSequence(), &edit->getUndoManager());
}

void EditHolder::synchroniseSharedAudioPart(te::ContainerClip& source)
{
    if (edit == nullptr)
        return;
    const auto sharedID = source.state.getProperty(emberSharedPartProperty).toString();
    if (sharedID.isEmpty())
        return;

    std::vector<juce::ValueTree> sourceStates;
    for (auto* child : source.getClips())
        sourceStates.push_back(child->state.createCopy());
    for (auto* track : getAudioTracks())
        for (auto* candidate : te::getClipsOfTypeRecursive<te::ContainerClip>(*track))
        {
            if (candidate == &source
                || candidate->state.getProperty(emberSharedPartProperty).toString() != sharedID)
                continue;
            std::vector<te::Clip*> oldChildren;
            for (auto* child : candidate->getClips())
                oldChildren.push_back(child);
            for (auto* child : oldChildren)
                child->removeFromParent();
            const auto delta = candidate->getPosition().getStart() - source.getPosition().getStart();
            for (auto state : sourceStates)
            {
                te::EditItemID::remapIDs(state, &edit->getUndoManager(), *edit);
                if (auto* child = te::insertClipWithState(*candidate, state))
                {
                    auto position = child->getPosition();
                    position.time = position.time + delta;
                    child->setPosition(position);
                }
            }
        }
}

te::AudioTrack* EditHolder::addTrack(const juce::String& name)
{
    return addTypedTrack(TrackRole::audio, name);
}

te::AudioTrack* EditHolder::addTypedTrack(TrackRole role, const juce::String& name)
{
    if (edit == nullptr)
        return nullptr;

    beginTransaction("Add " + roleToString(role) + " track");
    auto insertPoint = getSelectedTrack() != nullptr
        ? te::TrackInsertPoint(*getSelectedTrack(), false)
        : te::TrackInsertPoint::getEndOfTracks(*edit);
    auto track = edit->insertNewAudioTrack(insertPoint, nullptr);
    if (track != nullptr)
    {
        const auto defaultName = role == TrackRole::instrument ? "Instrument"
                               : role == TrackRole::midi ? "MIDI"
                               : role == TrackRole::group ? "Group"
                               : role == TrackRole::fxChannel ? "FX Channel"
                               : "Audio";
        track->setName(name.isNotEmpty() ? name : defaultName);
        track->state.setProperty(emberRoleProperty, roleToString(role), &edit->getUndoManager());
        track->state.setProperty(emberColourProperty,
                                 static_cast<juce::int64>(fallbackTrackColour(track->getName()).getARGB()),
                                 &edit->getUndoManager());
        track->state.setProperty(emberTrackOrderProperty, getNextTrackOrder(), &edit->getUndoManager());

        if (role == TrackRole::fxChannel)
        {
            int nextBus = 0;
            for (auto* existing : getAudioTracks())
                for (auto* plugin : existing->pluginList)
                    if (auto* aux = dynamic_cast<te::AuxReturnPlugin*>(plugin))
                        nextBus = juce::jmax(nextBus, aux->busNumber.get() + 1);
            auto returnPlugin = edit->getPluginCache().createNewPlugin(te::AuxReturnPlugin::xmlTypeName, {});
            if (returnPlugin != nullptr)
            {
                if (auto* auxReturn = dynamic_cast<te::AuxReturnPlugin*>(returnPlugin.get()))
                    auxReturn->busNumber = nextBus;
                track->pluginList.insertPlugin(returnPlugin, 0, nullptr);
            }
        }
        normaliseTrackOrder();
        selectedTrackIDs = { track->itemID };
        selectedClipIDs.clear();
        selectedTrackID = track->itemID;
        selectedClipID = {};
        notifyEditChanged();
        notifySelectionChanged();
    }
    return track.get();
}

bool EditHolder::deleteSelectedTrack()
{
    return deleteSelectedTracks();
}

bool EditHolder::deleteSelectedTracks()
{
    if (edit == nullptr)
        return false;

    auto ids = selectedTrackIDs;
    if (ids.isEmpty() && selectedTrackID.isValid())
        ids.add(selectedTrackID);
    juce::Array<te::AudioTrack*> tracks;
    for (auto id : ids)
        if (auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, id)))
            tracks.addIfNotAlreadyThere(track);
    if (tracks.isEmpty())
        return false;

    beginTransaction(tracks.size() > 1 ? "Delete tracks" : "Delete track");
    for (auto* track : tracks)
        edit->deleteTrack(track);
    selectedTrackIDs.clear();
    selectedClipIDs.clear();
    selectedTrackID = {};
    selectedClipID = {};
    normaliseTrackOrder();
    notifyEditChanged();
    notifySelectionChanged();
    return true;
}

bool EditHolder::duplicateSelectedTracks()
{
    if (edit == nullptr)
        return false;
    auto ids = selectedTrackIDs;
    if (ids.isEmpty() && selectedTrackID.isValid())
        ids.add(selectedTrackID);
    auto orderedTracks = getAudioTracks();
    std::vector<te::AudioTrack*> sources;
    for (auto* track : orderedTracks)
        if (ids.contains(track->itemID))
            sources.push_back(track);
    if (sources.empty())
        return false;

    beginTransaction(sources.size() > 1 ? "Duplicate tracks" : "Duplicate track");
    juce::Array<te::EditItemID> duplicates;
    for (auto* source : sources)
        if (auto copy = edit->copyTrack(source, te::TrackInsertPoint(*source, false)))
        {
            copy->setName(source->getName() + " Copy");
            duplicates.add(copy->itemID);
        }
    if (duplicates.isEmpty())
        return false;
    normaliseTrackOrder();
    selectedTrackIDs = duplicates;
    selectedClipIDs.clear();
    selectedTrackID = duplicates.getLast();
    selectedClipID = {};
    notifyEditChanged();
    notifySelectionChanged();
    return true;
}

bool EditHolder::renameTrack(te::EditItemID trackID, const juce::String& name)
{
    if (edit == nullptr || name.trim().isEmpty())
        return false;
    if (auto* track = te::findTrackForID(*edit, trackID))
    {
        beginTransaction("Rename track");
        track->setName(name.trim());
        notifyEditChanged();
        return true;
    }
    return false;
}

bool EditHolder::reorderTrack(te::EditItemID trackID, int targetIndex)
{
    return reorderTracks({ trackID }, targetIndex);
}

bool EditHolder::reorderTracks(const juce::Array<te::EditItemID>& trackIDs, int insertionIndex)
{
    if (edit == nullptr || trackIDs.isEmpty())
        return false;
    auto tracks = getAudioTracks();
    juce::Array<te::AudioTrack*> moving, remaining;
    for (auto* track : tracks)
        (trackIDs.contains(track->itemID) ? moving : remaining).add(track);
    if (moving.isEmpty())
        return false;
    insertionIndex = juce::jlimit(0, remaining.size(), insertionIndex);

    beginTransaction(moving.size() > 1 ? "Reorder tracks" : "Reorder track");
    te::Track* preceding = insertionIndex > 0 ? remaining[insertionIndex - 1] : nullptr;
    te::Track* following = insertionIndex < remaining.size() ? remaining[insertionIndex] : nullptr;
    for (auto* track : moving)
    {
        if (preceding != nullptr)
            edit->moveTrack(track, te::TrackInsertPoint(nullptr, preceding));
        else if (following != nullptr)
            edit->moveTrack(track, te::TrackInsertPoint(*following, true));
        preceding = track;
    }
    normaliseTrackOrder();
    notifyEditChanged();
    return true;
}

std::vector<TrackUiState> EditHolder::getTrackUiStates() const
{
    std::vector<TrackUiState> result;
    if (edit == nullptr)
        return result;

    auto tracks = getAudioTracks();
    result.reserve(static_cast<size_t>(tracks.size()));
    for (int index = 0; index < tracks.size(); ++index)
    {
        auto* track = tracks[index];
        if (track == nullptr)
            continue;
        TrackUiState state;
        state.id = track->itemID;
        state.name = track->getName();
        state.role = getTrackRole(track->itemID);
        state.colour = getTrackColour(track->itemID);
        state.muted = track->isMuted(false);
        state.solo = track->isSolo(false);
        state.armed = isTrackArmed(index);
        if (auto* volume = track->getVolumePlugin())
        {
            state.volumeDb = volume->getVolumeDb();
            state.pan = volume->getPan();
        }
        state.outputName = track->getOutput().getDescriptiveOutputName();
        result.push_back(std::move(state));
    }
    return result;
}

TrackRole EditHolder::getTrackRole(te::EditItemID trackID) const
{
    if (edit == nullptr)
        return TrackRole::audio;
    auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID));
    if (track == nullptr)
        return TrackRole::audio;
    const auto stored = track->state.getProperty(emberRoleProperty).toString();
    if (stored.isNotEmpty())
        return roleFromString(stored);
    for (auto* plugin : track->pluginList)
    {
        if (dynamic_cast<te::AuxReturnPlugin*>(plugin) != nullptr)
            return TrackRole::fxChannel;
        if (plugin->isSynth())
            return TrackRole::instrument;
    }
    for (auto* clip : track->getClips())
        if (dynamic_cast<te::MidiClip*>(clip) != nullptr)
            return TrackRole::instrument;
    return TrackRole::audio;
}

bool EditHolder::setTrackRole(te::EditItemID trackID, TrackRole role)
{
    if (edit == nullptr)
        return false;
    if (auto* track = te::findTrackForID(*edit, trackID))
    {
        beginTransaction("Change track role");
        track->state.setProperty(emberRoleProperty, roleToString(role), &edit->getUndoManager());
        notifyEditChanged();
        return true;
    }
    return false;
}

juce::Colour EditHolder::getTrackColour(te::EditItemID trackID) const
{
    if (edit != nullptr)
        if (auto* track = te::findTrackForID(*edit, trackID))
        {
            const auto value = static_cast<juce::uint32>(static_cast<juce::int64>(track->state.getProperty(emberColourProperty)));
            if (value != 0)
                return juce::Colour(value);
            return fallbackTrackColour(track->getName());
        }
    return fallbackTrackColour(trackID.toString());
}

bool EditHolder::setTrackColour(te::EditItemID trackID, juce::Colour colour)
{
    if (edit == nullptr)
        return false;
    if (auto* track = te::findTrackForID(*edit, trackID))
    {
        beginTransaction("Change track colour");
        track->state.setProperty(emberColourProperty, static_cast<juce::int64>(colour.getARGB()),
                                 &edit->getUndoManager());
        notifyEditChanged();
        return true;
    }
    return false;
}

bool EditHolder::setTrackVolumeDb(te::EditItemID trackID, float volumeDb)
{
    if (edit == nullptr)
        return false;
    auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID));
    if (track == nullptr || track->getVolumePlugin() == nullptr)
        return false;
    beginTransaction("Change track volume");
    const auto sliderPosition = te::decibelsToVolumeFaderPosition(
        juce::jlimit(-60.0f, 12.0f, volumeDb));
    track->getVolumePlugin()->volume = sliderPosition;
    track->getVolumePlugin()->setSliderPos(sliderPosition);
    notifyEditChanged();
    return true;
}

bool EditHolder::setTrackPan(te::EditItemID trackID, float pan)
{
    if (edit == nullptr)
        return false;
    auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID));
    if (track == nullptr || track->getVolumePlugin() == nullptr)
        return false;
    beginTransaction("Change track pan");
    const auto panPosition = juce::jlimit(-1.0f, 1.0f, pan);
    track->getVolumePlugin()->pan = panPosition;
    track->getVolumePlugin()->setPan(panPosition);
    notifyEditChanged();
    return true;
}

bool EditHolder::routeTrackTo(te::EditItemID sourceTrackID, te::EditItemID destinationTrackID)
{
    if (edit == nullptr || sourceTrackID == destinationTrackID)
        return false;
    auto* source = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, sourceTrackID));
    auto* destination = destinationTrackID.isValid()
        ? dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, destinationTrackID)) : nullptr;
    if (source == nullptr || (destination != nullptr && destination->getOutput().feedsInto(source)))
        return false;
    beginTransaction("Route track");
    if (destination != nullptr)
        source->getOutput().setOutputToTrack(destination);
    else
        source->getOutput().setOutputToDefaultDevice(false);
    notifyEditChanged();
    return true;
}

MeterSnapshot EditHolder::getMeterSnapshot(te::EditItemID trackID)
{
    const auto found = meterConnections.find(trackID.getRawID());
    if (found == meterConnections.end())
        return {};
    auto& meter = *found->second;
    const auto left = meter.client.getAndClearAudioLevel(0).dB;
    const auto right = meter.client.getNumChannelsUsed() > 1
        ? meter.client.getAndClearAudioLevel(1).dB : left;
    const auto smooth = [](float current, float incoming)
    {
        if (incoming > current)
            return incoming;
        return juce::jmax(-100.0f, current - 1.8f);
    };
    meter.leftDb = smooth(meter.leftDb, left);
    meter.rightDb = smooth(meter.rightDb, right);
    const auto instantAverage = 0.5f * (meter.leftDb + meter.rightDb);
    meter.averageDb += (instantAverage - meter.averageDb) * 0.12f;
    meter.clipped = meter.clipped || meter.client.getAndClearOverload()
                              || meter.leftDb >= -0.1f || meter.rightDb >= -0.1f;
    return { meter.leftDb, meter.rightDb, meter.averageDb, meter.clipped };
}

void EditHolder::clearMeterClip(te::EditItemID trackID)
{
    if (const auto found = meterConnections.find(trackID.getRawID()); found != meterConnections.end())
    {
        found->second->clipped = false;
        found->second->client.reset();
    }
}

float EditHolder::getMasterVolumeDb() const
{
    if (edit != nullptr)
        if (auto master = edit->getMasterVolumePlugin())
            return master->getVolumeDb();
    return 0.0f;
}

bool EditHolder::setMasterVolumeDb(float volumeDb)
{
    if (edit == nullptr || edit->getMasterVolumePlugin() == nullptr)
        return false;
    beginTransaction("Change master volume");
    const auto sliderPosition = te::decibelsToVolumeFaderPosition(
        juce::jlimit(-60.0f, 12.0f, volumeDb));
    edit->getMasterVolumePlugin()->volume = sliderPosition;
    edit->getMasterVolumePlugin()->setSliderPos(sliderPosition);
    notifyEditChanged();
    return true;
}

std::vector<PluginUiState> EditHolder::getPluginUiStates(te::EditItemID trackID) const
{
    std::vector<PluginUiState> result;
    if (edit == nullptr)
        return result;
    auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID));
    if (track == nullptr)
        return result;
    result.reserve(static_cast<size_t>(track->pluginList.size()));
    for (auto* plugin : track->pluginList)
        if (plugin != nullptr)
            result.push_back({ plugin->itemID, trackID, plugin->getName(), plugin->getPluginType(),
                               plugin->isEnabled(),
                               dynamic_cast<te::ExternalPlugin*>(plugin) != nullptr });
    return result;
}

std::vector<AutomationTarget> EditHolder::getAutomationTargets(te::EditItemID trackID) const
{
    std::vector<AutomationTarget> result;
    if (edit == nullptr)
        return result;
    auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID));
    if (track == nullptr)
        return result;
    for (auto* plugin : track->pluginList)
        if (plugin != nullptr)
            for (auto* parameter : plugin->getAutomatableParameters())
                if (parameter != nullptr)
                    result.push_back({ trackID, plugin->itemID, parameter->paramID,
                                       plugin->getName() + " / " + parameter->getParameterName() });
    return result;
}

std::vector<AutomationPointState> EditHolder::getAutomationPoints(const AutomationTarget& target) const
{
    std::vector<AutomationPointState> result;
    if (auto* parameter = findAutomationParameter(edit.get(), target))
    {
        auto& curve = parameter->getCurve();
        result.reserve(static_cast<size_t>(curve.getNumPoints()));
        for (int index = 0; index < curve.getNumPoints(); ++index)
        {
            const auto point = curve.getPoint(index);
            result.push_back({ point.time, point.value, point.curve });
        }
    }
    return result;
}

bool EditHolder::addAutomationPoint(const AutomationTarget& target, tracktion::TimePosition time,
                                    float value, float tension)
{
    auto* parameter = findAutomationParameter(edit.get(), target);
    if (parameter == nullptr)
        return false;
    beginTransaction("Add automation point");
    parameter->getCurve().addPoint(juce::jmax(tracktion::TimePosition(), time),
                                   parameter->valueRange.snapToLegalValue(value),
                                   juce::jlimit(-1.0f, 1.0f, tension));
    notifyEditChanged();
    return true;
}

bool EditHolder::moveAutomationPoint(const AutomationTarget& target, int index,
                                     tracktion::TimePosition time, float value)
{
    auto* parameter = findAutomationParameter(edit.get(), target);
    if (parameter == nullptr || !juce::isPositiveAndBelow(index, parameter->getCurve().getNumPoints()))
        return false;
    beginTransaction("Move automation point");
    parameter->getCurve().movePoint(index, juce::jmax(tracktion::TimePosition(), time),
                                    parameter->valueRange.snapToLegalValue(value), true);
    notifyEditChanged();
    return true;
}

bool EditHolder::removeAutomationPoint(const AutomationTarget& target, int index)
{
    auto* parameter = findAutomationParameter(edit.get(), target);
    if (parameter == nullptr || !juce::isPositiveAndBelow(index, parameter->getCurve().getNumPoints()))
        return false;
    beginTransaction("Delete automation point");
    parameter->getCurve().removePoint(index);
    notifyEditChanged();
    return true;
}

bool EditHolder::setAutomationPointTension(const AutomationTarget& target, int index, float tension)
{
    auto* parameter = findAutomationParameter(edit.get(), target);
    if (parameter == nullptr || !juce::isPositiveAndBelow(index, parameter->getCurve().getNumPoints()))
        return false;
    beginTransaction("Change automation curve");
    parameter->getCurve().setCurveValue(index, juce::jlimit(-1.0f, 1.0f, tension));
    notifyEditChanged();
    return true;
}

bool EditHolder::isReadingAutomation() const
{
    return edit != nullptr && edit->getAutomationRecordManager().isReadingAutomation();
}

bool EditHolder::isWritingAutomation() const
{
    return edit != nullptr && edit->getAutomationRecordManager().isWritingAutomation();
}

void EditHolder::setReadingAutomation(bool enabled)
{
    if (edit == nullptr || enabled == isReadingAutomation())
        return;
    beginTransaction("Change automation read mode");
    edit->getAutomationRecordManager().setReadingAutomation(enabled);
    notifyEditChanged();
}

void EditHolder::setWritingAutomation(bool enabled)
{
    if (edit == nullptr || enabled == isWritingAutomation())
        return;
    beginTransaction("Change automation write mode");
    edit->getAutomationRecordManager().setWritingAutomation(enabled);
    notifyEditChanged();
}

ClipKind EditHolder::getClipKind(const te::Clip& clip) const
{
    if (dynamic_cast<const te::ContainerClip*>(&clip) != nullptr)
        return ClipKind::audioPart;
    if (dynamic_cast<const te::WaveAudioClip*>(&clip) != nullptr)
        return ClipKind::audioEvent;
    if (dynamic_cast<const te::MidiClip*>(&clip) != nullptr)
        return ClipKind::midiPart;
    return ClipKind::unsupported;
}

bool EditHolder::canPlaceClipKindOnTrack(ClipKind kind, te::EditItemID trackID) const
{
    if (edit == nullptr || trackID.isInvalid())
        return false;
    const auto role = getTrackRole(trackID);
    return ((kind == ClipKind::audioEvent || kind == ClipKind::audioPart)
                && role == TrackRole::audio)
        || (kind == ClipKind::midiPart
                && (role == TrackRole::instrument || role == TrackRole::midi));
}

bool EditHolder::canPlaceClipOnTrack(const te::Clip& clip, te::EditItemID trackID) const
{
    return canPlaceClipKindOnTrack(getClipKind(clip), trackID);
}

te::WaveAudioClip* EditHolder::importAudioFile(const juce::File& file, int trackIndex,
                                               tracktion::TimePosition position)
{
    auto* track = getTrackAt(trackIndex);
    if (track == nullptr || !file.existsAsFile()
        || !canPlaceClipKindOnTrack(ClipKind::audioEvent, track->itemID))
        return nullptr;

    te::AudioFile audioFile(emberEngine.getEngine(), file);
    const auto length = tracktion::TimeDuration::fromSeconds(audioFile.getLength());
    if (length <= tracktion::TimeDuration())
        return nullptr;

    beginTransaction("Import audio");
    auto clip = track->insertWaveClip(file.getFileNameWithoutExtension(), file,
        te::ClipPosition{ tracktion::TimeRange(position, length) }, false);
    if (clip != nullptr)
    {
        selectedTrackIDs.clear();
        selectedClipIDs = { clip->itemID };
        selectedTrackID = track->itemID;
        selectedClipID = clip->itemID;
        notifyEditChanged();
        notifySelectionChanged();
    }
    return clip.get();
}

te::MidiClip* EditHolder::importMidiFile(const juce::File& file, tracktion::TimePosition position)
{
    if (edit == nullptr || !file.existsAsFile())
        return nullptr;

    std::unique_ptr<juce::FileInputStream> input(file.createInputStream());
    juce::MidiFile midiFile;
    if (input == nullptr || !midiFile.readFrom(*input))
        return nullptr;
    midiFile.convertTimestampTicksToSeconds();

    juce::MidiMessageSequence merged;
    for (int trackIndex = 0; trackIndex < midiFile.getNumTracks(); ++trackIndex)
        if (const auto* sequence = midiFile.getTrack(trackIndex))
            for (int eventIndex = 0; eventIndex < sequence->getNumEvents(); ++eventIndex)
                merged.addEvent(sequence->getEventPointer(eventIndex)->message);
    merged.updateMatchedPairs();
    if (merged.getNumEvents() == 0)
        return nullptr;

    auto* track = getSelectedTrack();
    if (track == nullptr || !canPlaceClipKindOnTrack(ClipKind::midiPart, track->itemID))
    {
        track = nullptr;
        for (auto* candidate : getAudioTracks())
            if (canPlaceClipKindOnTrack(ClipKind::midiPart, candidate->itemID))
            {
                track = candidate;
                break;
            }
    }
    if (track == nullptr)
        return nullptr;

    const auto duration = tracktion::TimeDuration::fromSeconds(juce::jmax(1.0, merged.getEndTime() + 0.25));
    beginTransaction("Import MIDI");
    auto clip = track->insertMIDIClip(file.getFileNameWithoutExtension(), { position, duration }, nullptr);
    if (clip == nullptr)
        return nullptr;
    clip->getSequence().importMidiSequence(merged, edit.get(), position, &edit->getUndoManager());
    selectedTrackIDs.clear();
    selectedClipIDs = { clip->itemID };
    selectedTrackID = track->itemID;
    selectedClipID = clip->itemID;
    notifyEditChanged();
    notifySelectionChanged();
    return clip.get();
}

bool EditHolder::exportSelectedMidiFile(const juce::File& file)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (edit == nullptr || clip == nullptr)
        return false;

    constexpr int ticksPerQuarter = 960;
    const auto source = clip->getSequence().exportToPlaybackMidiSequence(
        *clip, te::MidiList::TimeBase::beatsRaw, false);
    const double startBeat = edit->tempoSequence.toBeats(clip->getPosition().getStart()).inBeats();
    juce::MidiMessageSequence destination;
    for (int index = 0; index < source.getNumEvents(); ++index)
    {
        auto message = source.getEventPointer(index)->message;
        message.setTimeStamp(juce::jmax(0.0, message.getTimeStamp() - startBeat) * ticksPerQuarter);
        destination.addEvent(message);
    }
    destination.updateMatchedPairs();

    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(ticksPerQuarter);
    midiFile.addTrack(destination);
    juce::TemporaryFile temporary(file.withFileExtension("mid"));
    auto output = temporary.getFile().createOutputStream();
    if (output == nullptr || !midiFile.writeTo(*output))
        return false;
    output.reset();
    return temporary.overwriteTargetFileWithTemporary();
}

te::MidiClip* EditHolder::createMidiClip(int trackIndex, tracktion::TimeRange range,
                                         const juce::String& name)
{
    auto* track = getTrackAt(trackIndex);
    if (track == nullptr || range.isEmpty()
        || !canPlaceClipKindOnTrack(ClipKind::midiPart, track->itemID))
        return nullptr;
    beginTransaction("Create MIDI clip");
    auto clip = track->insertMIDIClip(name, range, nullptr);
    if (clip != nullptr)
    {
        selectedTrackIDs.clear();
        selectedClipIDs = { clip->itemID };
        selectedTrackID = track->itemID;
        selectedClipID = clip->itemID;
        notifyEditChanged();
        notifySelectionChanged();
    }
    return clip.get();
}

te::ContainerClip* EditHolder::createAudioPart(int trackIndex, tracktion::TimeRange range,
                                               const juce::String& name)
{
    auto* track = getTrackAt(trackIndex);
    if (track == nullptr || range.isEmpty()
        || !canPlaceClipKindOnTrack(ClipKind::audioPart, track->itemID))
        return nullptr;

    beginTransaction("Create Audio Part");
    auto* part = dynamic_cast<te::ContainerClip*>(
        track->insertNewClip(te::TrackItem::Type::container, name, range, nullptr));
    if (part == nullptr)
        return nullptr;

    selectedTrackIDs.clear();
    selectedClipIDs = { part->itemID };
    selectedTrackID = track->itemID;
    selectedClipID = part->itemID;
    selectionRange = {};
    notifyEditChanged();
    notifySelectionChanged();
    return part;
}

te::Clip* EditHolder::createPartForTrack(int trackIndex, tracktion::TimeRange range)
{
    auto* track = getTrackAt(trackIndex);
    if (track == nullptr)
        return nullptr;
    const auto role = getTrackRole(track->itemID);
    if (role == TrackRole::audio)
        return createAudioPart(trackIndex, range);
    if (role == TrackRole::instrument || role == TrackRole::midi)
        return createMidiClip(trackIndex, range, "MIDI Part");
    return nullptr;
}

bool EditHolder::convertSelectedAudioEventsToPart()
{
    if (edit == nullptr)
        return false;
    auto ids = selectedClipIDs;
    if (ids.isEmpty() && selectedClipID.isValid())
        ids.add(selectedClipID);

    std::vector<te::WaveAudioClip*> events;
    te::AudioTrack* track = nullptr;
    tracktion::TimePosition start = tracktion::TimePosition::fromSeconds(std::numeric_limits<double>::max());
    tracktion::TimePosition end;
    for (auto id : ids)
    {
        auto* event = dynamic_cast<te::WaveAudioClip*>(te::findClipForID(*edit, id));
        auto* owner = event != nullptr ? dynamic_cast<te::AudioTrack*>(event->getTrack()) : nullptr;
        if (event == nullptr || owner == nullptr || (track != nullptr && owner != track))
            return false;
        track = owner;
        events.push_back(event);
        start = juce::jmin(start, event->getPosition().getStart());
        end = juce::jmax(end, event->getPosition().getEnd());
    }
    if (events.empty() || track == nullptr || end <= start)
        return false;

    std::vector<juce::ValueTree> states;
    states.reserve(events.size());
    for (auto* event : events)
        states.push_back(event->state.createCopy());

    beginTransaction(events.size() > 1 ? "Events to Part" : "Event to Part");
    auto* part = dynamic_cast<te::ContainerClip*>(
        track->insertNewClip(te::TrackItem::Type::container, "Audio Part", { start, end }, nullptr));
    if (part == nullptr)
        return false;
    for (auto* event : events)
        event->removeFromParent();
    for (auto& state : states)
        if (te::insertClipWithState(*part, state) == nullptr)
        {
            edit->getUndoManager().undoCurrentTransactionOnly();
            return false;
        }

    selectedTrackIDs.clear();
    selectedClipIDs = { part->itemID };
    selectedTrackID = track->itemID;
    selectedClipID = part->itemID;
    notifyEditChanged();
    notifySelectionChanged();
    return true;
}

bool EditHolder::dissolveSelectedAudioPart()
{
    auto* part = dynamic_cast<te::ContainerClip*>(getSelectedClip());
    auto* track = part != nullptr ? dynamic_cast<te::AudioTrack*>(part->getTrack()) : nullptr;
    if (edit == nullptr || part == nullptr || track == nullptr)
        return false;

    std::vector<juce::ValueTree> states;
    for (auto* child : part->getClips())
        states.push_back(child->state.createCopy());
    if (states.empty())
        return false;

    beginTransaction("Dissolve Part");
    part->removeFromParent();
    juce::Array<te::EditItemID> dissolved;
    for (auto& state : states)
        if (auto* child = track->insertClipWithState(state))
            dissolved.add(child->itemID);
        else
        {
            edit->getUndoManager().undoCurrentTransactionOnly();
            return false;
        }

    selectedTrackIDs.clear();
    selectedClipIDs = dissolved;
    selectedTrackID = track->itemID;
    selectedClipID = dissolved.getLast();
    notifyEditChanged();
    notifySelectionChanged();
    return true;
}

bool EditHolder::glueSelectedClips(bool includeFollowing)
{
    auto* selected = getSelectedClip();
    auto* track = selected != nullptr ? dynamic_cast<te::AudioTrack*>(selected->getTrack()) : nullptr;
    if (edit == nullptr || selected == nullptr || track == nullptr)
        return false;

    std::vector<te::Clip*> ordered;
    for (auto* clip : track->getClips())
        ordered.push_back(clip);
    std::sort(ordered.begin(), ordered.end(), [](auto* a, auto* b)
    {
        return a->getPosition().getStart() < b->getPosition().getStart();
    });
    const auto selectedIt = std::find(ordered.begin(), ordered.end(), selected);
    if (selectedIt == ordered.end() || std::next(selectedIt) == ordered.end())
        return false;
    const auto lastIt = includeFollowing ? ordered.end() : std::next(selectedIt, 2);

    juce::Array<te::MidiClip*> midi;
    juce::Array<te::EditItemID> audioIDs;
    for (auto it = selectedIt; it != lastIt; ++it)
        if (auto* clip = dynamic_cast<te::MidiClip*>(*it))
            midi.add(clip);
        else if (dynamic_cast<te::WaveAudioClip*>(*it) != nullptr)
            audioIDs.add((*it)->itemID);
        else
            return false;

    if (!midi.isEmpty())
    {
        if (midi.size() != std::distance(selectedIt, lastIt))
            return false;
        const auto mergedStart = midi.getFirst()->getPosition().getStart();
        const auto mergedEnd = midi.getLast()->getPosition().getEnd();
        beginTransaction(includeFollowing ? "Glue following MIDI Parts" : "Glue MIDI Parts");
        const auto result = te::mergeMidiClips(midi, nullptr);
        if (result.failed())
            return false;
        selectedClipIDs.clear();
        selectedClipID = {};
        for (auto* candidate : track->getClips())
            if (dynamic_cast<te::MidiClip*>(candidate) != nullptr
                && candidate->getPosition().getStart() == mergedStart
                && candidate->getPosition().getEnd() == mergedEnd)
            {
                selectedClipIDs.add(candidate->itemID);
                selectedClipID = candidate->itemID;
                break;
            }
        notifyEditChanged();
        notifySelectionChanged();
        return true;
    }

    std::vector<te::WaveAudioClip*> audio;
    audio.reserve(audioIDs.size());
    for (auto id : audioIDs)
        if (auto* event = dynamic_cast<te::WaveAudioClip*>(te::findClipForID(*edit, id)))
            audio.push_back(event);
    const bool canRestoreSingleEvent = audio.size() == audioIDs.size() && audio.size() > 1
        && std::all_of(std::next(audio.begin()), audio.end(), [first = audio.front()](auto* event)
        {
            return event->getOriginalFile() == first->getOriginalFile()
                && event->getPosition().getStartOfSource() == first->getPosition().getStartOfSource();
        })
        && std::adjacent_find(audio.begin(), audio.end(), [](auto* left, auto* right)
        {
            return left->getPosition().getEnd() != right->getPosition().getStart();
        }) == audio.end();
    if (canRestoreSingleEvent)
    {
        beginTransaction(includeFollowing ? "Glue following Audio Events" : "Glue Audio Events");
        auto mergedPosition = audio.front()->getPosition();
        mergedPosition.time = { mergedPosition.getStart(), audio.back()->getPosition().getEnd() };
        audio.front()->setPosition(mergedPosition);
        for (auto it = std::next(audio.begin()); it != audio.end(); ++it)
            (*it)->removeFromParent();
        selectedClipIDs = { audio.front()->itemID };
        selectedClipID = audio.front()->itemID;
        selectedTrackID = track->itemID;
        notifyEditChanged();
        notifySelectionChanged();
        return true;
    }

    setSelectedClips(audioIDs, audioIDs.getFirst());
    return convertSelectedAudioEventsToPart();
}

bool EditHolder::eraseClipAndFollowing(te::EditItemID clipID, bool includeFollowing)
{
    if (edit == nullptr)
        return false;
    auto* clip = te::findClipForID(*edit, clipID);
    auto* parent = clip != nullptr ? clip->getParent() : nullptr;
    if (clip == nullptr || parent == nullptr)
        return false;

    std::vector<te::Clip*> toDelete;
    for (auto* candidate : parent->getClips())
        if (candidate == clip || (includeFollowing
            && candidate->getPosition().getStart() >= clip->getPosition().getStart()))
            toDelete.push_back(candidate);
    beginTransaction(includeFollowing ? "Erase Event and Following" : "Erase Event");
    for (auto* candidate : toDelete)
        candidate->removeFromParent();
    if (auto* part = dynamic_cast<te::ContainerClip*>(parent))
        synchroniseSharedAudioPart(*part);
    clearSelection();
    notifyEditChanged();
    return true;
}

bool EditHolder::glueClipWithNext(te::EditItemID clipID, bool includeFollowing)
{
    if (edit == nullptr)
        return false;
    auto* selected = te::findClipForID(*edit, clipID);
    auto* parent = selected != nullptr ? selected->getParent() : nullptr;
    if (selected == nullptr || parent == nullptr)
        return false;
    std::vector<te::WaveAudioClip*> ordered;
    for (auto* candidate : parent->getClips())
        if (auto* event = dynamic_cast<te::WaveAudioClip*>(candidate))
            ordered.push_back(event);
    std::sort(ordered.begin(), ordered.end(), [](auto* left, auto* right)
    {
        return left->getPosition().getStart() < right->getPosition().getStart();
    });
    const auto selectedIt = std::find(ordered.begin(), ordered.end(), selected);
    if (selectedIt == ordered.end() || std::next(selectedIt) == ordered.end())
        return false;
    const auto lastIt = includeFollowing ? ordered.end() : std::next(selectedIt, 2);
    auto* first = *selectedIt;
    auto previousEnd = first->getPosition().getEnd();
    for (auto it = std::next(selectedIt); it != lastIt; ++it)
    {
        if ((*it)->getOriginalFile() != first->getOriginalFile()
            || (*it)->getPosition().getStartOfSource() != first->getPosition().getStartOfSource()
            || (*it)->getPosition().getStart() != previousEnd)
            return false;
        previousEnd = (*it)->getPosition().getEnd();
    }
    beginTransaction(includeFollowing ? "Glue following Audio Events" : "Glue Audio Events");
    auto position = first->getPosition();
    position.time = { position.getStart(), previousEnd };
    first->setPosition(position);
    for (auto it = std::next(selectedIt); it != lastIt; ++it)
        (*it)->removeFromParent();
    if (auto* part = dynamic_cast<te::ContainerClip*>(parent))
        synchroniseSharedAudioPart(*part);
    notifyEditChanged();
    return true;
}

te::EditItemID EditHolder::moveClipInParent(te::EditItemID clipID,
                                             tracktion::TimePosition newStart,
                                             bool copy, bool startNewTransaction)
{
    if (edit == nullptr)
        return {};
    auto* clip = te::findClipForID(*edit, clipID);
    auto* parent = clip != nullptr ? clip->getParent() : nullptr;
    auto* part = dynamic_cast<te::ContainerClip*>(parent);
    if (clip == nullptr || parent == nullptr || part == nullptr || newStart < part->getPosition().getStart()
        || newStart + clip->getPosition().getLength() > part->getPosition().getEnd())
        return {};
    if (startNewTransaction)
        beginTransaction(copy ? "Copy Audio Event" : "Move Audio Event");
    te::Clip* result = clip;
    if (copy)
    {
        auto state = clip->state.createCopy();
        te::EditItemID::remapIDs(state, &edit->getUndoManager(), *edit);
        result = te::insertClipWithState(*parent, state);
        if (result == nullptr)
            return {};
    }
    auto position = result->getPosition();
    position.time = position.time.movedToStartAt(newStart);
    result->setPosition(position);
    synchroniseSharedAudioPart(*part);
    notifyEditChanged();
    return result->itemID;
}

void EditHolder::beginClipEditGesture(const juce::String& name)
{
    beginTransaction(name);
}

void EditHolder::cancelClipEditGesture()
{
    if (edit == nullptr)
        return;

    edit->getUndoManager().undoCurrentTransactionOnly();
    notifyEditChanged();
}

tracktion::TimeDuration EditHolder::getMinimumClipLength() const
{
    constexpr double fallbackSampleRate = 48000.0;
    const auto deviceSampleRate = edit != nullptr
        ? edit->engine.getDeviceManager().getSampleRate() : 0.0;
    const auto sampleRate = deviceSampleRate > 0.0 ? deviceSampleRate : fallbackSampleRate;
    return tracktion::TimeDuration::fromSeconds(1.0 / sampleRate);
}

bool EditHolder::placeSelectedClips(const std::vector<ClipPlacement>& placements, bool copy,
                                    bool startNewTransaction, bool sharedCopy)
{
    if (edit == nullptr || placements.empty())
        return false;

    struct ResolvedPlacement
    {
        te::Clip* clip = nullptr;
        te::AudioTrack* target = nullptr;
        tracktion::TimePosition start;
    };
    std::vector<ResolvedPlacement> resolved;
    resolved.reserve(placements.size());
    std::set<uint64_t> seen;
    for (const auto& placement : placements)
    {
        auto* clip = te::findClipForID(*edit, placement.clipID);
        auto* target = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, placement.targetTrackID));
        auto* source = clip != nullptr ? dynamic_cast<te::AudioTrack*>(clip->getTrack()) : nullptr;
        const bool remainsOnLegacyTrack = !copy && source == target;
        if (clip == nullptr || target == nullptr || placement.newStart < tracktion::TimePosition()
            || (!remainsOnLegacyTrack && !canPlaceClipOnTrack(*clip, target->itemID))
            || !seen.insert(placement.clipID.getRawID()).second)
            return false;
        resolved.push_back({ clip, target, placement.newStart });
    }

    if (startNewTransaction)
        beginTransaction(copy ? "Copy clips" : "Move clips");

    juce::Array<te::EditItemID> resultIDs;
    te::EditItemID newPrimary;
    const auto oldPrimary = selectedClipID;
    for (const auto& item : resolved)
    {
        auto* sourceTrack = dynamic_cast<te::AudioTrack*>(item.clip->getTrack());
        if (!copy && sourceTrack == item.target)
        {
            auto position = item.clip->getPosition();
            position.time = position.time.movedToStartAt(item.start);
            item.clip->setPosition(position);
            resultIDs.add(item.clip->itemID);
            if (item.clip->itemID == oldPrimary)
                newPrimary = item.clip->itemID;
            continue;
        }

        if (copy && sharedCopy
            && (getClipKind(*item.clip) == ClipKind::midiPart
                || getClipKind(*item.clip) == ClipKind::audioPart))
        {
            auto sharedID = item.clip->state.getProperty(emberSharedPartProperty).toString();
            if (sharedID.isEmpty())
            {
                sharedID = juce::Uuid().toString();
                item.clip->state.setProperty(emberSharedPartProperty, sharedID,
                                             &edit->getUndoManager());
            }
        }
        auto state = item.clip->state.createCopy();
        te::EditItemID::remapIDs(state, &edit->getUndoManager(), *edit);
        auto* inserted = item.target->insertClipWithState(state);
        if (inserted == nullptr)
        {
            if (startNewTransaction)
                edit->getUndoManager().undoCurrentTransactionOnly();
            return false;
        }
        auto position = inserted->getPosition();
        position.time = position.time.movedToStartAt(item.start);
        inserted->setPosition(position);
        resultIDs.add(inserted->itemID);
        if (item.clip->itemID == oldPrimary)
            newPrimary = inserted->itemID;
        if (!copy)
            item.clip->removeFromParent();
    }

    selectedTrackIDs.clear();
    selectedClipIDs = resultIDs;
    selectedClipID = newPrimary.isValid() ? newPrimary : resultIDs.getLast();
    selectedTrackID = {};
    if (auto* primary = getSelectedClip())
        if (primary->getTrack() != nullptr)
            selectedTrackID = primary->getTrack()->itemID;
    notifyEditChanged();
    notifySelectionChanged();
    return true;
}

bool EditHolder::moveSelectedClip(tracktion::TimePosition newStart, bool startNewTransaction)
{
    auto* clip = getSelectedClip();
    if (clip == nullptr)
        return false;
    if (startNewTransaction)
        beginTransaction("Move clip");
    auto position = clip->getPosition();
    position.time = position.time.movedToStartAt(newStart);
    clip->setPosition(position);
    notifyEditChanged();
    return true;
}

bool EditHolder::trimSelectedClip(tracktion::TimePosition newStart, tracktion::TimePosition newEnd,
                                  bool startNewTransaction)
{
    auto* clip = getSelectedClip();
    if (clip == nullptr)
        return false;

    return trimClips({ { clip->itemID, newStart, newEnd } }, startNewTransaction);
}

bool EditHolder::trimClips(const std::vector<ClipTrim>& trims, bool startNewTransaction)
{
    if (edit == nullptr || trims.empty())
        return false;

    struct ResolvedTrim
    {
        te::Clip* clip = nullptr;
        tracktion::TimePosition start;
        tracktion::TimePosition end;
    };

    const auto minimumLength = getMinimumClipLength();
    const auto maximumEnd = te::Edit::getMaximumEditEnd();
    std::vector<ResolvedTrim> resolved;
    resolved.reserve(trims.size());
    std::set<uint64_t> seen;
    bool changed = false;

    for (const auto& trim : trims)
    {
        auto* clip = te::findClipForID(*edit, trim.clipID);
        if (clip == nullptr
            || trim.newStart < tracktion::TimePosition()
            || trim.newEnd > maximumEnd
            || trim.newEnd - trim.newStart < minimumLength
            || !seen.insert(trim.clipID.getRawID()).second)
            return false;

        const auto current = clip->getPosition().time;
        changed = changed || current.getStart() != trim.newStart || current.getEnd() != trim.newEnd;
        resolved.push_back({ clip, trim.newStart, trim.newEnd });
    }

    if (!changed)
        return false;

    if (startNewTransaction)
        beginTransaction(resolved.size() > 1 ? "Trim clips" : "Trim clip");

    for (const auto& trim : resolved)
    {
        trim.clip->setStart(trim.start, true, false);
        trim.clip->setEnd(trim.end, true);
    }
    notifyEditChanged();
    return true;
}

bool EditHolder::shuffleSelectedClip(tracktion::TimePosition desiredStart, bool startNewTransaction)
{
    auto* selected = getSelectedClip();
    auto* track = selected != nullptr ? dynamic_cast<te::ClipTrack*>(selected->getTrack()) : nullptr;
    if (selected == nullptr || track == nullptr)
        return false;

    std::vector<te::Clip*> clips;
    for (auto* clip : track->getClips())
        clips.push_back(clip);
    std::sort(clips.begin(), clips.end(), [](const auto* left, const auto* right)
    {
        return left->getPosition().getStart() < right->getPosition().getStart();
    });

    auto selectedIndex = std::find(clips.begin(), clips.end(), selected);
    if (selectedIndex == clips.end())
        return false;
    if (startNewTransaction)
        beginTransaction("Shuffle clips");

    constexpr double adjacencyToleranceSeconds = 0.001;
    bool changed = false;
    auto index = static_cast<int>(std::distance(clips.begin(), selectedIndex));

    while (index + 1 < static_cast<int>(clips.size()))
    {
        auto* next = clips[static_cast<size_t>(index + 1)];
        const auto selectedPosition = selected->getPosition();
        const auto nextPosition = next->getPosition();
        if (std::abs((nextPosition.getStart() - selectedPosition.getEnd()).inSeconds())
                > adjacencyToleranceSeconds
            || desiredStart < nextPosition.getStart())
            break;

        const auto blockStart = selectedPosition.getStart();
        auto movedNext = nextPosition;
        movedNext.time = movedNext.time.movedToStartAt(blockStart);
        auto movedSelected = selectedPosition;
        movedSelected.time = movedSelected.time.movedToStartAt(blockStart + nextPosition.getLength());
        next->setPosition(movedNext);
        selected->setPosition(movedSelected);
        std::swap(clips[static_cast<size_t>(index)], clips[static_cast<size_t>(index + 1)]);
        ++index;
        changed = true;
    }

    while (index > 0)
    {
        auto* previous = clips[static_cast<size_t>(index - 1)];
        const auto selectedPosition = selected->getPosition();
        const auto previousPosition = previous->getPosition();
        if (std::abs((selectedPosition.getStart() - previousPosition.getEnd()).inSeconds())
                > adjacencyToleranceSeconds
            || desiredStart > previousPosition.getStart())
            break;

        const auto blockStart = previousPosition.getStart();
        auto movedSelected = selectedPosition;
        movedSelected.time = movedSelected.time.movedToStartAt(blockStart);
        auto movedPrevious = previousPosition;
        movedPrevious.time = movedPrevious.time.movedToStartAt(blockStart + selectedPosition.getLength());
        selected->setPosition(movedSelected);
        previous->setPosition(movedPrevious);
        std::swap(clips[static_cast<size_t>(index)], clips[static_cast<size_t>(index - 1)]);
        --index;
        changed = true;
    }

    if (changed)
        notifyEditChanged();
    return changed;
}

bool EditHolder::splitSelectedClip(tracktion::TimePosition at)
{
    auto* clip = getSelectedClip();
    auto* track = clip != nullptr ? dynamic_cast<te::ClipTrack*>(clip->getTrack()) : nullptr;
    if (clip == nullptr || track == nullptr || !clip->getPosition().time.contains(at))
        return false;
    beginTransaction("Split clip");
    if (auto* right = track->splitClip(*clip, at))
    {
        selectedTrackIDs.clear();
        selectedClipIDs = { clip->itemID, right->itemID };
        selectedClipID = right->itemID;
        notifyEditChanged();
        notifySelectionChanged();
        return true;
    }
    return false;
}

bool EditHolder::splitSelectedClips(tracktion::TimePosition at)
{
    if (edit == nullptr)
        return false;
    auto ids = selectedClipIDs;
    if (ids.isEmpty() && selectedClipID.isValid())
        ids.add(selectedClipID);
    std::vector<te::Clip*> clips;
    for (auto id : ids)
        if (auto* clip = te::findClipForID(*edit, id); clip != nullptr
            && clip->getPosition().time.reduced(tracktion::TimeDuration::fromSeconds(0.001)).contains(at))
            clips.push_back(clip);
    if (clips.empty())
        return false;

    beginTransaction(clips.size() > 1 ? "Split clips" : "Split clip");
    juce::Array<te::EditItemID> resultIDs;
    for (auto* clip : clips)
        if (auto* track = dynamic_cast<te::ClipTrack*>(clip->getTrack()))
            if (auto* right = track->splitClip(*clip, at))
            {
                resultIDs.add(clip->itemID);
                resultIDs.add(right->itemID);
            }
    if (resultIDs.isEmpty())
        return false;
    selectedTrackIDs.clear();
    selectedClipIDs = resultIDs;
    selectedClipID = resultIDs.getLast();
    if (auto* primary = getSelectedClip())
        selectedTrackID = primary->getTrack() != nullptr ? primary->getTrack()->itemID : te::EditItemID{};
    notifyEditChanged();
    notifySelectionChanged();
    return true;
}

bool EditHolder::splitClipAt(te::EditItemID clipID, tracktion::TimePosition at)
{
    if (edit == nullptr)
        return false;
    auto* clip = te::findClipForID(*edit, clipID);
    auto* parent = clip != nullptr ? clip->getParent() : nullptr;
    if (clip == nullptr || parent == nullptr || !clip->getPosition().time.contains(at))
        return false;
    beginTransaction("Split Event");
    const auto created = te::split(*parent, at);
    if (created.isEmpty())
        return false;
    if (auto* part = dynamic_cast<te::ContainerClip*>(parent))
        synchroniseSharedAudioPart(*part);
    notifyEditChanged();
    return true;
}

bool EditHolder::duplicateSelectedClip()
{
    auto* clip = getSelectedClip();
    auto* track = clip != nullptr ? dynamic_cast<te::ClipTrack*>(clip->getTrack()) : nullptr;
    if (edit == nullptr || clip == nullptr || track == nullptr)
        return false;
    beginTransaction("Duplicate clip");
    auto state = clip->state.createCopy();
    te::EditItemID::remapIDs(state, &edit->getUndoManager(), *edit);
    if (auto* duplicate = track->insertClipWithState(state))
    {
        auto position = duplicate->getPosition();
        position.time = position.time.movedToStartAt(clip->getPosition().getEnd());
        duplicate->setPosition(position);
        selectedTrackIDs.clear();
        selectedClipIDs = { duplicate->itemID };
        selectedClipID = duplicate->itemID;
        notifyEditChanged();
        notifySelectionChanged();
        return true;
    }
    return false;
}

bool EditHolder::duplicateSelectedClips()
{
    if (edit == nullptr)
        return false;
    auto ids = selectedClipIDs;
    if (ids.isEmpty() && selectedClipID.isValid())
        ids.add(selectedClipID);
    if (ids.isEmpty())
        return false;
    tracktion::TimePosition earliest = tracktion::TimePosition::fromSeconds(std::numeric_limits<double>::max());
    tracktion::TimePosition latest;
    std::vector<ClipPlacement> placements;
    for (auto id : ids)
        if (auto* clip = te::findClipForID(*edit, id))
        {
            earliest = juce::jmin(earliest, clip->getPosition().getStart());
            latest = juce::jmax(latest, clip->getPosition().getEnd());
        }
    const auto delta = latest - earliest;
    if (delta <= tracktion::TimeDuration())
        return false;
    for (auto id : ids)
        if (auto* clip = te::findClipForID(*edit, id); clip != nullptr && clip->getTrack() != nullptr)
            placements.push_back({ id, clip->getTrack()->itemID, clip->getPosition().getStart() + delta });
    return placeSelectedClips(placements, true, true);
}

bool EditHolder::deleteSelectedClip()
{
    return deleteSelectedClips();
}

bool EditHolder::deleteSelectedClips()
{
    if (edit == nullptr)
        return false;
    auto ids = selectedClipIDs;
    if (ids.isEmpty() && selectedClipID.isValid())
        ids.add(selectedClipID);
    std::vector<te::Clip*> clips;
    for (auto id : ids)
        if (auto* clip = te::findClipForID(*edit, id))
            clips.push_back(clip);
    if (clips.empty())
        return false;
    beginTransaction(clips.size() > 1 ? "Delete clips" : "Delete clip");
    for (auto* clip : clips)
        clip->removeFromParent();
    selectedTrackIDs.clear();
    selectedClipIDs.clear();
    selectedClipID = {};
    notifyEditChanged();
    notifySelectionChanged();
    return true;
}

bool EditHolder::deleteSelection()
{
    return !selectedClipIDs.isEmpty() || selectedClipID.isValid()
        ? deleteSelectedClips() : deleteSelectedTracks();
}

bool EditHolder::copySelectedClips()
{
    if (edit == nullptr)
        return false;
    auto ids = selectedClipIDs;
    if (ids.isEmpty() && selectedClipID.isValid())
        ids.add(selectedClipID);
    std::vector<te::Clip*> clips;
    tracktion::TimePosition base = tracktion::TimePosition::fromSeconds(std::numeric_limits<double>::max());
    for (auto id : ids)
        if (auto* clip = te::findClipForID(*edit, id); clip != nullptr && clip->getTrack() != nullptr)
        {
            clips.push_back(clip);
            base = juce::jmin(base, clip->getPosition().getStart());
        }
    if (clips.empty())
        return false;
    clipClipboard.clear();
    for (auto* clip : clips)
        clipClipboard.push_back({ clip->state.createCopy(), clip->getTrack()->itemID,
                                  clip->getPosition().getStart() - base, getClipKind(*clip) });
    return true;
}

bool EditHolder::cutSelectedClips()
{
    return copySelectedClips() && deleteSelectedClips();
}

bool EditHolder::pasteClipsAt(tracktion::TimePosition position)
{
    if (edit == nullptr || clipClipboard.empty())
        return false;
    struct Target { const ClipboardClip* source; te::AudioTrack* track; ClipKind kind; };
    std::vector<Target> targets;
    for (const auto& item : clipClipboard)
    {
        auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, item.sourceTrackID));
        if (track == nullptr || !canPlaceClipKindOnTrack(item.kind, track->itemID))
            return false;
        targets.push_back({ &item, track, item.kind });
    }

    beginTransaction(targets.size() > 1 ? "Paste clips" : "Paste clip");
    juce::Array<te::EditItemID> pasted;
    for (const auto& target : targets)
    {
        auto state = target.source->state.createCopy();
        te::EditItemID::remapIDs(state, &edit->getUndoManager(), *edit);
        auto* clip = target.track->insertClipWithState(state);
        if (clip == nullptr)
        {
            edit->getUndoManager().undoCurrentTransactionOnly();
            return false;
        }
        auto clipPosition = clip->getPosition();
        clipPosition.time = clipPosition.time.movedToStartAt(position + target.source->relativeStart);
        clip->setPosition(clipPosition);
        pasted.add(clip->itemID);
    }
    selectedTrackIDs.clear();
    selectedClipIDs = pasted;
    selectedClipID = pasted.getLast();
    if (auto* primary = getSelectedClip())
        selectedTrackID = primary->getTrack() != nullptr ? primary->getTrack()->itemID : te::EditItemID{};
    notifyEditChanged();
    notifySelectionChanged();
    return true;
}

bool EditHolder::setSelectedClipFades(tracktion::TimeDuration fadeIn, tracktion::TimeDuration fadeOut,
                                      bool startNewTransaction)
{
    auto* clip = dynamic_cast<te::AudioClipBase*>(getSelectedClip());
    if (clip == nullptr)
        return false;
    if (startNewTransaction)
        beginTransaction("Set clip fades");
    clip->setFadeIn(fadeIn);
    clip->setFadeOut(fadeOut);
    notifyEditChanged();
    return true;
}

bool EditHolder::crossfadeSelectedClip()
{
    auto* selected = dynamic_cast<te::AudioClipBase*>(getSelectedClip());
    auto* track = selected != nullptr ? dynamic_cast<te::ClipTrack*>(selected->getTrack()) : nullptr;
    if (selected == nullptr || track == nullptr)
        return false;
    for (auto* candidate : track->getClips())
    {
        auto* other = dynamic_cast<te::AudioClipBase*>(candidate);
        if (other == nullptr || other == selected)
            continue;
        const auto overlap = selected->getPosition().time.getIntersectionWith(other->getPosition().time);
        if (overlap.isEmpty())
            continue;
        beginTransaction("Crossfade clips");
        if (selected->getPosition().getStart() < other->getPosition().getStart())
        {
            selected->setFadeOut(overlap.getLength());
            other->setFadeIn(overlap.getLength());
        }
        else
        {
            selected->setFadeIn(overlap.getLength());
            other->setFadeOut(overlap.getLength());
        }
        notifyEditChanged();
        return true;
    }
    return false;
}

bool EditHolder::setSelectedClipGain(float gainDb)
{
    auto* clip = dynamic_cast<te::AudioClipBase*>(getSelectedClip());
    if (clip == nullptr)
        return false;
    beginTransaction("Set clip gain");
    clip->setGainDB(juce::jlimit(-60.0f, 12.0f, gainDb));
    notifyEditChanged();
    return true;
}

bool EditHolder::setSelectedClipMuted(bool muted)
{
    auto* clip = getSelectedClip();
    if (clip == nullptr)
        return false;
    beginTransaction(muted ? "Mute clip" : "Unmute clip");
    clip->setMuted(muted);
    if (auto* part = dynamic_cast<te::ContainerClip*>(clip->getParent()))
        synchroniseSharedAudioPart(*part);
    notifyEditChanged();
    return true;
}

bool EditHolder::setClipMuted(te::EditItemID clipID, bool muted)
{
    if (edit == nullptr)
        return false;
    auto* clip = te::findClipForID(*edit, clipID);
    if (clip == nullptr)
        return false;
    beginTransaction(muted ? "Mute Event" : "Unmute Event");
    clip->setMuted(muted);
    if (auto* part = dynamic_cast<te::ContainerClip*>(clip->getParent()))
        synchroniseSharedAudioPart(*part);
    notifyEditChanged();
    return true;
}

bool EditHolder::setSelectedClipsMuted(bool muted, bool startNewTransaction)
{
    if (edit == nullptr)
        return false;
    auto ids = selectedClipIDs;
    if (ids.isEmpty() && selectedClipID.isValid())
        ids.add(selectedClipID);
    std::vector<te::Clip*> clips;
    for (auto id : ids)
        if (auto* clip = te::findClipForID(*edit, id))
            clips.push_back(clip);
    if (clips.empty())
        return false;
    if (startNewTransaction)
        beginTransaction(muted ? "Mute clips" : "Unmute clips");
    for (auto* clip : clips)
        clip->setMuted(muted);
    notifyEditChanged();
    return true;
}

bool EditHolder::setSelectedClipsColour(juce::Colour colour)
{
    if (edit == nullptr)
        return false;
    auto ids = selectedClipIDs;
    if (ids.isEmpty() && selectedClipID.isValid())
        ids.add(selectedClipID);
    if (ids.isEmpty())
        return false;
    beginTransaction(ids.size() > 1 ? "Colour Events" : "Colour Event");
    bool changed = false;
    for (auto id : ids)
        if (auto* clip = te::findClipForID(*edit, id))
        {
            clip->state.setProperty(emberClipColourProperty,
                static_cast<juce::int64>(colour.getARGB()), &edit->getUndoManager());
            changed = true;
        }
    if (changed)
        notifyEditChanged();
    return changed;
}

bool EditHolder::deleteSelectionRange()
{
    if (edit == nullptr || !selectionRange.isValid())
        return false;
    beginTransaction("Delete Range");
    bool changed = false;
    for (auto trackID : selectionRange.trackIDs)
        if (auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID)))
        {
            for (auto* clip : track->getClips())
                changed = changed || clip->getPosition().time.overlaps(selectionRange.time);
            te::deleteRegion(*track, selectionRange.time);
        }
    if (changed)
        notifyEditChanged();
    return changed;
}

bool EditHolder::copySelectionRange()
{
    if (edit == nullptr || !selectionRange.isValid())
        return false;
    beginTransaction("Copy Range");
    for (auto trackID : selectionRange.trackIDs)
        if (auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID)))
        {
            te::split(*track, selectionRange.time.getStart());
            te::split(*track, selectionRange.time.getEnd());
        }

    std::vector<ClipboardClip> copied;
    for (auto trackID : selectionRange.trackIDs)
        if (auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID)))
            for (auto* clip : track->getClips())
                if (selectionRange.time.contains(clip->getPosition().getStart())
                    && clip->getPosition().getEnd() <= selectionRange.time.getEnd())
                    copied.push_back({ clip->state.createCopy(), trackID,
                        clip->getPosition().getStart() - selectionRange.time.getStart(),
                        getClipKind(*clip) });
    edit->getUndoManager().undoCurrentTransactionOnly();
    if (copied.empty())
        return false;
    clipClipboard = std::move(copied);
    notifyEditChanged();
    return true;
}

bool EditHolder::cutSelectionRange()
{
    return copySelectionRange() && deleteSelectionRange();
}

bool EditHolder::duplicateSelectionRange()
{
    if (edit == nullptr || !selectionRange.isValid())
        return false;

    beginTransaction("Duplicate Range");
    std::vector<ClipPlacement> placements;
    for (auto trackID : selectionRange.trackIDs)
        if (auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID)))
        {
            te::split(*track, selectionRange.time.getStart());
            te::split(*track, selectionRange.time.getEnd());
            for (auto* clip : track->getClips())
                if (selectionRange.time.contains(clip->getPosition().getStart())
                    && clip->getPosition().getEnd() <= selectionRange.time.getEnd())
                    placements.push_back({ clip->itemID, trackID,
                        clip->getPosition().getStart() + selectionRange.time.getLength() });
        }
    if (placements.empty())
        return false;
    const bool result = placeSelectedClips(placements, true, false);
    if (result)
    {
        selectionRange.time = selectionRange.time + selectionRange.time.getLength();
        notifySelectionChanged();
    }
    return result;
}

bool EditHolder::moveSelectionRange(tracktion::TimePosition newStart,
                                    const juce::Array<te::EditItemID>& targetTracks, bool copy)
{
    if (edit == nullptr || !selectionRange.isValid()
        || targetTracks.size() != selectionRange.trackIDs.size() || newStart < tracktion::TimePosition())
        return false;
    beginTransaction(copy ? "Copy Range" : "Move Range");
    std::vector<ClipPlacement> placements;
    for (int index = 0; index < selectionRange.trackIDs.size(); ++index)
        if (auto* track = dynamic_cast<te::AudioTrack*>(
                te::findTrackForID(*edit, selectionRange.trackIDs[index])))
        {
            te::split(*track, selectionRange.time.getStart());
            te::split(*track, selectionRange.time.getEnd());
            for (auto* clip : track->getClips())
                if (selectionRange.time.contains(clip->getPosition().getStart())
                    && clip->getPosition().getEnd() <= selectionRange.time.getEnd())
                    placements.push_back({ clip->itemID, targetTracks[index],
                        newStart + (clip->getPosition().getStart() - selectionRange.time.getStart()) });
        }
    if (placements.empty() || !placeSelectedClips(placements, copy, false))
    {
        edit->getUndoManager().undoCurrentTransactionOnly();
        return false;
    }
    selectionRange.time = selectionRange.time.movedToStartAt(newStart);
    selectionRange.trackIDs = targetTracks;
    notifySelectionChanged();
    return true;
}

bool EditHolder::insertSilenceAtSelectionRange()
{
    if (edit == nullptr || !selectionRange.isValid())
        return false;
    beginTransaction("Insert Silence");
    std::vector<ClipPlacement> placements;
    for (auto trackID : selectionRange.trackIDs)
        if (auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID)))
        {
            te::split(*track, selectionRange.time.getStart());
            for (auto* clip : track->getClips())
                if (clip->getPosition().getStart() >= selectionRange.time.getStart())
                    placements.push_back({ clip->itemID, trackID,
                        clip->getPosition().getStart() + selectionRange.time.getLength() });
        }
    if (placements.empty())
        return false;
    return placeSelectedClips(placements, false, false);
}

te::Plugin::Ptr EditHolder::addPluginToTrack(te::EditItemID trackID, const juce::String& pluginType)
{
    if (edit == nullptr)
        return {};
    auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID));
    if (track == nullptr)
        return {};
    beginTransaction("Add " + pluginType);
    auto plugin = edit->getPluginCache().createNewPlugin(pluginType, {});
    if (plugin != nullptr)
    {
        track->pluginList.insertPlugin(plugin, -1, nullptr);
        notifyEditChanged();
    }
    return plugin;
}

te::Plugin::Ptr EditHolder::addExternalPluginToTrack(te::EditItemID trackID,
                                                      const juce::PluginDescription& description)
{
    if (edit == nullptr)
        return {};
    auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, trackID));
    if (track == nullptr)
        return {};
    beginTransaction("Add " + description.name);
    auto plugin = edit->getPluginCache().createNewPlugin(te::ExternalPlugin::xmlTypeName, description);
    if (plugin != nullptr)
    {
        track->pluginList.insertPlugin(plugin, -1, nullptr);
        notifyEditChanged();
    }
    return plugin;
}

bool EditHolder::removePlugin(te::EditItemID pluginID)
{
    if (edit == nullptr)
        return false;
    auto plugin = te::findPluginForID(*edit, pluginID);
    if (plugin == nullptr)
        return false;
    beginTransaction("Remove plugin");
    plugin->deleteFromParent();
    notifyEditChanged();
    return true;
}

bool EditHolder::addWarmSynthToSelectedTrack()
{
    return addPluginToTrack(selectedTrackID, te::FourOscPlugin::xmlTypeName) != nullptr;
}

bool EditHolder::addSamplerToSelectedTrack()
{
    return addPluginToTrack(selectedTrackID, te::SamplerPlugin::xmlTypeName) != nullptr;
}

bool EditHolder::loadStarterSamplerPreset(const juce::String& presetID)
{
    auto plugin = addPluginToTrack(selectedTrackID, te::SamplerPlugin::xmlTypeName);
    auto* sampler = dynamic_cast<te::SamplerPlugin*>(plugin.get());
    if (sampler == nullptr)
        return false;
    beginTransaction("Load " + presetID);
    if (presetID == "feltKeys")
    {
        const int rootNotes[] { 36, 48, 60, 72, 84 };
        auto files = StarterContent::getFeltKeySamples();
        for (int index = 0; index < files.size(); ++index)
        {
            const auto file = files[index];
            te::AudioFile audioFile(emberEngine.getEngine(), file);
            if (sampler->addSound(file.getFullPathName(), "Felt " + juce::MidiMessage::getMidiNoteName(rootNotes[index], true, true, 3),
                                  0.0, audioFile.getLength(), -2.0f).isEmpty())
            {
                const int minNote = index == 0 ? 0 : (rootNotes[index - 1] + rootNotes[index]) / 2 + 1;
                const int maxNote = index == files.size() - 1 ? 127 : (rootNotes[index] + rootNotes[index + 1]) / 2;
                sampler->setSoundParams(sampler->getNumSounds() - 1, rootNotes[index], minNote, maxNote);
            }
        }
    }
    else if (presetID == "softPercussion")
    {
        auto files = StarterContent::getPercussionSamples();
        for (int index = 0; index < files.size(); ++index)
        {
            const auto file = files[index];
            te::AudioFile audioFile(emberEngine.getEngine(), file);
            if (sampler->addSound(file.getFullPathName(), "Soft percussion " + juce::String(index + 1),
                                  0.0, audioFile.getLength(), -3.0f).isEmpty())
            {
                const int note = 36 + index;
                sampler->setSoundParams(sampler->getNumSounds() - 1, note, note, note);
            }
        }
    }
    else
    {
        return false;
    }
    sampler->flushPluginStateToValueTree();
    notifyEditChanged();
    return true;
}

bool EditHolder::addEffectToSelectedTrack(const juce::String& pluginType)
{
    return addPluginToTrack(selectedTrackID, pluginType) != nullptr;
}

bool EditHolder::createReverbSendForSelectedTrack()
{
    if (edit == nullptr || getSelectedTrack() == nullptr)
        return false;
    beginTransaction("Create reverb send");
    auto tracks = getAudioTracks();
    te::AudioTrack* returnTrack = nullptr;
    for (auto* track : tracks)
        if (track->getName() == "Reverb return")
            returnTrack = track;

    if (returnTrack == nullptr)
    {
        const int trackOrder = getNextTrackOrder();
        auto newTrack = edit->insertNewAudioTrack(te::TrackInsertPoint::getEndOfTracks(*edit), nullptr);
        returnTrack = newTrack.get();
        returnTrack->setName("Reverb return");
        returnTrack->state.setProperty(emberTrackOrderProperty, trackOrder, &edit->getUndoManager());
        returnTrack->pluginList.insertPlugin(edit->getPluginCache().createNewPlugin(te::AuxReturnPlugin::xmlTypeName, {}), 0, nullptr);
        returnTrack->pluginList.insertPlugin(edit->getPluginCache().createNewPlugin(te::ReverbPlugin::xmlTypeName, {}), 1, nullptr);
    }

    auto* source = getSelectedTrack();
    auto send = edit->getPluginCache().createNewPlugin(te::AuxSendPlugin::xmlTypeName, {});
    source->pluginList.insertPlugin(send, -1, nullptr);
    notifyEditChanged();
    return true;
}

bool EditHolder::setPluginParameter(te::EditItemID pluginID, const juce::String& parameterID, float value)
{
    if (edit == nullptr)
        return false;
    auto plugin = te::findPluginForID(*edit, pluginID);
    if (plugin == nullptr)
        return false;
    for (auto parameter : plugin->getAutomatableParameters())
    {
        if (parameter->paramID == parameterID)
        {
            beginTransaction("Change " + parameter->getParameterName());
            parameter->parameterChangeGestureBegin();
            parameter->setParameter(parameter->valueRange.snapToLegalValue(value), juce::sendNotificationSync);
            parameter->parameterChangeGestureEnd();
            return true;
        }
    }
    return false;
}

bool EditHolder::beginMidiLearn(te::EditItemID pluginID, const juce::String& parameterID)
{
    if (edit == nullptr || parameterID.isEmpty() || te::findPluginForID(*edit, pluginID) == nullptr)
        return false;
    midiLearnPluginID = pluginID;
    midiLearnParameterID = parameterID;
    return true;
}

void EditHolder::cancelMidiLearn()
{
    midiLearnPluginID = {};
    midiLearnParameterID.clear();
}

void EditHolder::handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message)
{
    if (!message.isController())
        return;
    pendingControllerMessage.store((message.getControllerNumber() << 8) | message.getControllerValue(),
                                   std::memory_order_release);
    triggerAsyncUpdate();
}

void EditHolder::handleAsyncUpdate()
{
    const int packed = pendingControllerMessage.exchange(-1, std::memory_order_acq_rel);
    if (packed < 0 || edit == nullptr)
        return;
    const int controller = (packed >> 8) & 0x7f;
    const int value = packed & 0x7f;
    if (midiLearnPluginID.isValid())
    {
        beginTransaction("Learn MIDI controller");
        midiLearnMappings[controller] = { midiLearnPluginID, midiLearnParameterID };
        persistMidiLearnMappings();
        cancelMidiLearn();
        notifyEditChanged();
        return;
    }
    const auto found = midiLearnMappings.find(controller);
    if (found == midiLearnMappings.end())
        return;
    auto plugin = te::findPluginForID(*edit, found->second.pluginID);
    if (plugin == nullptr)
        return;
    for (auto parameter : plugin->getAutomatableParameters())
        if (parameter->paramID == found->second.parameterID)
        {
            const float mapped = juce::jmap(static_cast<float>(value) / 127.0f,
                                             parameter->valueRange.start, parameter->valueRange.end);
            setPluginParameter(found->second.pluginID, found->second.parameterID, mapped);
            break;
        }
}

bool EditHolder::applyBuiltInPreset(te::EditItemID pluginID, const juce::String& presetID)
{
    if (edit == nullptr)
        return false;
    auto plugin = te::findPluginForID(*edit, pluginID);
    if (plugin == nullptr)
        return false;

    beginTransaction("Load preset " + presetID);
    auto set = [&plugin](const juce::String& id, float value)
    {
        for (auto parameter : plugin->getAutomatableParameters())
            if (parameter->paramID == id)
            {
                parameter->setParameter(parameter->valueRange.snapToLegalValue(value), juce::sendNotificationSync);
                break;
            }
    };

    if (dynamic_cast<te::FourOscPlugin*>(plugin.get()) != nullptr)
    {
        const int variant = juce::jmax(0, presetID.getTrailingIntValue());
        const bool keys = presetID.startsWith("keys");
        const bool lead = presetID.startsWith("lead");
        const bool texture = presetID.startsWith("texture");
        set("level1", -4.0f);
        set("level2", texture ? -12.0f : -18.0f);
        set("tune2", texture ? 12.0f : (keys ? 12.0f : 0.0f));
        set("fineTune2", static_cast<float>((variant % 5 - 2) * 4));
        set("detune1", lead ? 0.04f : 0.14f + 0.02f * static_cast<float>(variant % 3));
        set("spread1", lead ? 18.0f : 62.0f + 8.0f * static_cast<float>(variant % 4));
        set("ampAttack", keys ? 0.008f : (lead ? 0.03f : 0.7f + 0.35f * static_cast<float>(variant % 4)));
        set("ampDecay", keys ? 1.4f : 2.5f);
        set("ampSustain", keys ? 42.0f : 82.0f);
        set("ampRelease", keys ? 1.8f : (lead ? 0.45f : 3.5f + static_cast<float>(variant % 4)));
        set("filterFreq", keys ? 74.0f : (lead ? 88.0f : 55.0f + 4.0f * static_cast<float>(variant % 5)));
        set("filterResonance", 8.0f + 4.0f * static_cast<float>(variant % 4));
        set("chorusMix", keys ? 0.10f : 0.28f + 0.04f * static_cast<float>(variant % 3));
        set("chorusDepth", 3.5f + static_cast<float>(variant % 4));
        set("reverbMix", keys ? 0.12f : 0.22f + 0.03f * static_cast<float>(variant % 4));
        set("reverbSize", 0.55f + 0.08f * static_cast<float>(variant % 4));
        set("masterLevel", -7.0f);
        plugin->state.setProperty("chorusOn", true, &edit->getUndoManager());
        plugin->state.setProperty("reverbOn", true, &edit->getUndoManager());
    }
    else if (dynamic_cast<EmberSaturationPlugin*>(plugin.get()) != nullptr)
    {
        const bool warm = presetID == "warmTape";
        set("drive", warm ? 7.5f : 14.0f); set("tone", warm ? 0.42f : 0.68f);
        set("mix", warm ? 0.72f : 0.48f); set("output", warm ? -1.5f : -3.0f);
    }
    else if (dynamic_cast<EmberTapeDelayPlugin*>(plugin.get()) != nullptr)
    {
        const bool haze = presetID == "tapeHaze";
        set("timeMs", haze ? 620.0f : 375.0f); set("feedback", haze ? 0.58f : 0.36f);
        set("mix", haze ? 0.28f : 0.20f); set("tone", haze ? 0.30f : 0.52f); set("wow", haze ? 0.18f : 0.07f);
    }
    else
    {
        return false;
    }

    plugin->flushPluginStateToValueTree();
    notifyEditChanged();
    return true;
}

bool EditHolder::toggleSelectedTrackMute()
{
    auto* track = getSelectedTrack();
    if (track == nullptr) return false;
    beginTransaction("Toggle track mute");
    track->setMute(!track->isMuted(false));
    notifyEditChanged();
    return true;
}

bool EditHolder::toggleSelectedTrackSolo()
{
    auto* track = getSelectedTrack();
    if (track == nullptr) return false;
    beginTransaction("Toggle track solo");
    track->setSolo(!track->isSolo(false));
    notifyEditChanged();
    return true;
}

bool EditHolder::toggleSelectedTrackArm()
{
    if (edit == nullptr || getSelectedTrack() == nullptr) return false;
    auto tracks = getAudioTracks();
    const int index = tracks.indexOf(getSelectedTrack());
    if (index < 0) return false;
    armTrackForRecording(index, !isTrackArmed(index));
    return true;
}

bool EditHolder::quantiseSelectedMidi(double gridBeats, float strength, float swing)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr || gridBeats <= 0.0)
        return false;
    auto& sequence = clip->getSequence();
    auto* undo = edit != nullptr ? &edit->getUndoManager() : nullptr;
    beginTransaction("Quantise MIDI");
    for (auto* note : sequence.getNotes())
    {
        const double start = note->getStartBeat().inBeats();
        const double cell = std::floor(start / gridBeats);
        double target = std::round(start / gridBeats) * gridBeats;
        if (static_cast<int64_t>(std::llround(target / gridBeats)) % 2 != 0)
            target += gridBeats * juce::jlimit(0.0f, 0.5f, swing);
        const double moved = start + (target - start) * juce::jlimit(0.0f, 1.0f, strength);
        juce::ignoreUnused(cell);
        note->setStartAndLength(tracktion::BeatPosition::fromBeats(moved), note->getLengthBeats(), undo);
    }
    synchroniseSharedMidiPart(*clip);
    notifyEditChanged();
    return true;
}

bool EditHolder::humaniseSelectedMidi(float amount, uint32_t seed)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr)
        return false;
    auto* undo = edit != nullptr ? &edit->getUndoManager() : nullptr;
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> timing(-1.0, 1.0);
    std::uniform_int_distribution<int> velocity(-10, 10);
    const auto beatsPerSecond = edit->tempoSequence.getTempoAt(clip->getPosition().getStart()).getBpm() / 60.0;
    const double maxBeatOffset = 0.020 * beatsPerSecond * juce::jlimit(0.0f, 1.0f, amount);
    beginTransaction("Humanise MIDI");
    for (auto* note : clip->getSequence().getNotes())
    {
        const double start = juce::jmax(0.0, note->getStartBeat().inBeats() + timing(rng) * maxBeatOffset);
        note->setStartAndLength(tracktion::BeatPosition::fromBeats(start), note->getLengthBeats(), undo);
        note->setVelocity(juce::jlimit(1, 127, note->getVelocity() + static_cast<int>(velocity(rng) * amount)), undo);
    }
    synchroniseSharedMidiPart(*clip);
    notifyEditChanged();
    return true;
}

bool EditHolder::addMidiNote(int pitch, double startBeat, double lengthBeats, int velocity)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr || lengthBeats <= 0.0)
        return false;
    beginTransaction("Add MIDI note");
    clip->getSequence().addNote(juce::jlimit(0, 127, pitch),
                                tracktion::BeatPosition::fromBeats(juce::jmax(0.0, startBeat)),
                                tracktion::BeatDuration::fromBeats(lengthBeats),
                                juce::jlimit(1, 127, velocity), 0, &edit->getUndoManager());
    synchroniseSharedMidiPart(*clip);
    notifyEditChanged();
    return true;
}

bool EditHolder::removeMidiNoteAt(int pitch, double beat)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr)
        return false;
    for (auto* note : clip->getSequence().getNotes())
    {
        const auto range = juce::Range<double>(note->getStartBeat().inBeats(), note->getEndBeat().inBeats());
        if (note->getNoteNumber() == pitch && range.contains(beat))
        {
            beginTransaction("Delete MIDI note");
            clip->getSequence().removeNote(*note, &edit->getUndoManager());
            synchroniseSharedMidiPart(*clip);
            notifyEditChanged();
            return true;
        }
    }
    return false;
}

bool EditHolder::editMidiNote(int originalPitch, double originalStartBeat, int newPitch,
                              double newStartBeat, double newLengthBeats, int newVelocity)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr || newLengthBeats <= 0.0)
        return false;
    for (auto* note : clip->getSequence().getNotes())
    {
        if (note->getNoteNumber() == originalPitch
            && std::abs(note->getStartBeat().inBeats() - originalStartBeat) < 0.0001)
        {
            beginTransaction("Edit MIDI note");
            auto* undo = &edit->getUndoManager();
            note->setNoteNumber(juce::jlimit(0, 127, newPitch), undo);
            note->setStartAndLength(tracktion::BeatPosition::fromBeats(juce::jmax(0.0, newStartBeat)),
                                    tracktion::BeatDuration::fromBeats(newLengthBeats), undo);
            if (newVelocity >= 0)
                note->setVelocity(juce::jlimit(1, 127, newVelocity), undo);
            synchroniseSharedMidiPart(*clip);
            notifyEditChanged();
            return true;
        }
    }
    return false;
}

bool EditHolder::splitMidiNote(int pitch, double startBeat, double splitBeat)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr)
        return false;
    for (auto* note : clip->getSequence().getNotes())
        if (note->getNoteNumber() == pitch
            && std::abs(note->getStartBeat().inBeats() - startBeat) < 0.0001
            && splitBeat > startBeat && splitBeat < note->getEndBeat().inBeats())
        {
            beginTransaction("Split MIDI Note");
            auto* undo = &edit->getUndoManager();
            const auto end = note->getEndBeat().inBeats();
            const int velocity = note->getVelocity();
            const bool muted = note->isMute();
            note->setStartAndLength(tracktion::BeatPosition::fromBeats(startBeat),
                                    tracktion::BeatDuration::fromBeats(splitBeat - startBeat), undo);
            if (auto* right = clip->getSequence().addNote(pitch,
                    tracktion::BeatPosition::fromBeats(splitBeat),
                    tracktion::BeatDuration::fromBeats(end - splitBeat), velocity, 0, undo))
                right->setMute(muted, undo);
            synchroniseSharedMidiPart(*clip);
            notifyEditChanged();
            return true;
        }
    return false;
}

bool EditHolder::glueMidiNote(int pitch, double startBeat)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr)
        return false;
    te::MidiNote* selected = nullptr;
    te::MidiNote* next = nullptr;
    for (auto* note : clip->getSequence().getNotes())
    {
        if (note->getNoteNumber() != pitch)
            continue;
        if (std::abs(note->getStartBeat().inBeats() - startBeat) < 0.0001)
            selected = note;
        else if (note->getStartBeat().inBeats() > startBeat
                 && (next == nullptr || note->getStartBeat() < next->getStartBeat()))
            next = note;
    }
    if (selected == nullptr || next == nullptr)
        return false;
    beginTransaction("Glue MIDI Notes");
    auto* undo = &edit->getUndoManager();
    selected->setStartAndLength(selected->getStartBeat(),
        next->getEndBeat() - selected->getStartBeat(), undo);
    clip->getSequence().removeNote(*next, undo);
    synchroniseSharedMidiPart(*clip);
    notifyEditChanged();
    return true;
}

bool EditHolder::setMidiNoteMuted(int pitch, double startBeat, bool muted)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr)
        return false;
    for (auto* note : clip->getSequence().getNotes())
        if (note->getNoteNumber() == pitch
            && std::abs(note->getStartBeat().inBeats() - startBeat) < 0.0001)
        {
            beginTransaction(muted ? "Mute MIDI Note" : "Unmute MIDI Note");
            note->setMute(muted, &edit->getUndoManager());
            synchroniseSharedMidiPart(*clip);
            notifyEditChanged();
            return true;
        }
    return false;
}

bool EditHolder::setMidiControllerValue(int controller, double beat, int value)
{
    auto* clip = dynamic_cast<te::MidiClip*>(getSelectedClip());
    if (clip == nullptr)
        return false;
    beginTransaction("Edit MIDI controller");
    clip->getSequence().setControllerValueAt(juce::jlimit(0, 127, controller),
        tracktion::BeatPosition::fromBeats(juce::jmax(0.0, beat)),
        juce::jlimit(0, 127, value), &edit->getUndoManager());
    synchroniseSharedMidiPart(*clip);
    notifyEditChanged();
    return true;
}

bool EditHolder::cycleSelectedTake()
{
    auto* clip = dynamic_cast<te::WaveAudioClip*>(getSelectedClip());
    if (clip == nullptr || !clip->hasAnyTakes())
        return false;
    beginTransaction("Select take");
    const int count = clip->getNumTakes(true);
    clip->setCurrentTake((clip->getCurrentTake() + 1) % juce::jmax(1, count));
    notifyEditChanged();
    return true;
}

bool EditHolder::createCompForSelectedClip()
{
    auto* clip = dynamic_cast<te::WaveAudioClip*>(getSelectedClip());
    if (clip == nullptr || !clip->hasAnyTakes())
        return false;
    beginTransaction("Create comp");
    auto& manager = clip->getCompManager();
    manager.addNewComp();
    manager.setActiveTakeIndex(manager.getTotalNumTakes() - 1);
    compSourceIndex = -1;
    notifyEditChanged();
    return true;
}

bool EditHolder::splitCompAtPlayhead()
{
    auto* clip = dynamic_cast<te::WaveAudioClip*>(getSelectedClip());
    if (clip == nullptr || !clip->hasAnyTakes())
        return false;
    beginTransaction("Split comp section");
    auto& manager = clip->getCompManager();
    if (!manager.isCurrentTakeComp())
    {
        manager.addNewComp();
        manager.setActiveTakeIndex(manager.getTotalNumTakes() - 1);
    }
    const double localTime = manager.getCompRange().clipValue(
        (getPosition() - clip->getPosition().getStart()).inSeconds() + manager.getOffset());
    if (!manager.splitSectionAtTime(localTime).isValid())
        return false;
    manager.triggerCompRender();
    notifyEditChanged();
    return true;
}

bool EditHolder::useNextTakeForCompAtPlayhead()
{
    auto* clip = dynamic_cast<te::WaveAudioClip*>(getSelectedClip());
    if (clip == nullptr || !clip->hasAnyTakes())
        return false;
    beginTransaction("Choose comp take");
    auto& manager = clip->getCompManager();
    if (!manager.isCurrentTakeComp())
    {
        manager.addNewComp();
        manager.setActiveTakeIndex(manager.getTotalNumTakes() - 1);
    }
    compSourceIndex = (compSourceIndex + 1) % juce::jmax(1, manager.getNumTakes());
    const double localTime = manager.getCompRange().clipValue(
        (getPosition() - clip->getPosition().getStart()).inSeconds() + manager.getOffset());
    manager.changeSectionIndexAtTime(localTime, compSourceIndex);
    manager.triggerCompRender();
    notifyEditChanged();
    return true;
}

bool EditHolder::startRender(const RenderRequest& request)
{
    if (edit == nullptr || renderProgress.running || !request.destinationDirectory.isDirectory())
        return false;

    auto safeName = request.fileName.trim().replaceCharacters("\\/:*?\"<>|", "_________");
    if (safeName.isEmpty())
        safeName = "Ember Mix";

    activeRenderRequest = request;
    ++renderGeneration;
    renderResult = {};
    renderProgress = { 0.0f, "Preparing render…", true, true };
    pendingRenders.clear();
    completedRenderCount = 0;

    const auto allTracks = te::getAllTracks(*edit);
    auto addRender = [this, &request](juce::String name, juce::BigInteger tracks, bool masterEffects)
    {
        auto file = request.destinationDirectory.getChildFile(name).withFileExtension("wav");
        if (file.existsAsFile())
            file = file.getNonexistentSibling(false);
        pendingRenders.push_back({ file, std::move(tracks), masterEffects });
    };

    if (request.source == RenderSource::allTrackStems)
    {
        for (auto* track : getAudioTracks())
        {
            const int index = allTracks.indexOf(track);
            if (index < 0)
                continue;
            juce::BigInteger bits;
            bits.setBit(index);
            const auto trackName = track->getName().replaceCharacters("\\/:*?\"<>|", "_________");
            addRender(safeName + " — " + trackName, bits, false);
        }
    }
    else
    {
        juce::BigInteger bits;
        if (request.source == RenderSource::selectedTrack)
        {
            if (const auto* track = getSelectedTrack())
            {
                const int index = allTracks.indexOf(const_cast<te::AudioTrack*>(track));
                if (index >= 0)
                    bits.setBit(index);
            }
            if (bits.isZero())
            {
                renderProgress = {};
                return false;
            }
        }
        else
        {
            bits.setRange(0, allTracks.size(), true);
        }
        addRender(safeName, bits, request.includeMasterEffects);
    }

    totalRenderCount = pendingRenders.size();
    if (totalRenderCount == 0)
    {
        renderProgress = {};
        return false;
    }
    notifyRenderChanged();
    startNextRender();
    return true;
}

void EditHolder::startNextRender()
{
    if (edit == nullptr || pendingRenders.empty())
    {
        renderHandle.reset();
        renderProgress = { 1.0f, "Render complete", false, false };
        renderResult.success = true;
        notifyRenderChanged();
        return;
    }

    auto pending = pendingRenders.front();
    pendingRenders.erase(pendingRenders.begin());
    te::Renderer::Parameters parameters(*edit);
    parameters.destFile = pending.file;
    parameters.audioFormat = edit->engine.getAudioFileFormatManager().getWavFormat();
    parameters.bitDepth = activeRenderRequest.bitDepth;
    parameters.sampleRateForAudio = activeRenderRequest.sampleRate;
    parameters.blockSizeForAudio = edit->engine.getDeviceManager().getBlockSize();
    parameters.tracksToDo = pending.tracks;
    parameters.canRenderInMono = true;
    parameters.mustRenderInMono = !activeRenderRequest.stereo;
    parameters.usePlugins = true;
    parameters.useMasterPlugins = pending.masterEffects;
    parameters.ditheringEnabled = activeRenderRequest.dither;
    parameters.endAllowance = tracktion::TimeDuration::fromSeconds(activeRenderRequest.tailSeconds);
    if (activeRenderRequest.range == RenderRange::loop && !getLoopRange().isEmpty())
        parameters.time = getLoopRange();
    else if (activeRenderRequest.range == RenderRange::selection && getSelectedClip() != nullptr)
        parameters.time = getSelectedClip()->getPosition().time;
    else
        parameters.time = { tracktion::TimePosition(), edit->getLength() };

    renderProgress.status = "Rendering " + pending.file.getFileName();
    const auto alive = renderOwnerAlive;
    const auto generation = renderGeneration;
    renderHandle = te::EditRenderer::render(std::move(parameters),
        [this, alive, generation, file = pending.file](auto result)
        {
            juce::MessageManager::callAsync([this, alive, generation, file, completion = std::move(result)]() mutable
            {
                if (!*alive || generation != renderGeneration)
                    return;
                renderHandle.reset();
                if (!completion)
                {
                    renderProgress = { 0.0f, "Render failed", false, false };
                    renderResult.success = false;
                    renderResult.error = juce::String(completion.error());
                    file.deleteFile();
                    pendingRenders.clear();
                    notifyRenderChanged();
                    return;
                }
                renderResult.files.add(file);
                ++completedRenderCount;
                startNextRender();
            });
        });
}

void EditHolder::cancelRender()
{
    if (!renderProgress.running)
        return;
    ++renderGeneration;
    if (renderHandle != nullptr)
        renderHandle->cancel();
    renderHandle.reset();
    pendingRenders.clear();
    for (const auto& file : renderResult.files)
        file.deleteFile();
    renderResult.files.clear();
    renderResult.cancelled = true;
    renderProgress = { 0.0f, "Render cancelled", false, false };
    notifyRenderChanged();
}

RenderProgress EditHolder::getRenderProgress() const
{
    auto progress = renderProgress;
    if (progress.running && renderHandle != nullptr && totalRenderCount > 0)
        progress.proportion = static_cast<float>((static_cast<double>(completedRenderCount)
            + renderHandle->getProgress()) / static_cast<double>(totalRenderCount));
    return progress;
}

void EditHolder::timerCallback()
{
    pruneSelection();

    if (auditionActive && (edit == nullptr || !edit->getTransport().isPlaying()
                           || edit->getTransport().getPosition() >= auditionEnd))
        cancelAudition();

    if (edit != nullptr && edit->getTransport().isPlaying())
    {
        notifyTransportChanged();
    }

    if (renderProgress.running && renderHandle != nullptr)
        notifyRenderChanged();

    if (edit != nullptr && ++autosaveTicks >= 30 * 60)
    {
        autosaveTicks = 0;
        if (edit->hasChangedSinceSaved())
        {
            const auto autosave = currentFile != juce::File{}
                ? currentFile.getSiblingFile("." + currentFile.getFileNameWithoutExtension() + ".autosave.ember")
                : juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Ember_autosave.ember");
            emberEngine.saveEdit(*edit, autosave, projectViewState, false);
        }
    }
}

void EditHolder::restoreMidiLearnMappings()
{
    midiLearnMappings.clear();
    if (edit == nullptr)
        return;
    const auto parsed = juce::JSON::parse(edit->state.getProperty("emberMidiLearn").toString());
    if (const auto* mappings = parsed.getArray())
        for (const auto& entry : *mappings)
            if (const auto* object = entry.getDynamicObject())
            {
                const int controller = static_cast<int>(object->getProperty("cc"));
                const auto pluginID = te::EditItemID::fromString(object->getProperty("plugin").toString());
                const auto parameterID = object->getProperty("parameter").toString();
                if (juce::isPositiveAndBelow(controller, 128) && pluginID.isValid() && parameterID.isNotEmpty())
                    midiLearnMappings[controller] = { pluginID, parameterID };
            }
}

void EditHolder::persistMidiLearnMappings()
{
    if (edit == nullptr)
        return;
    juce::Array<juce::var> mappings;
    for (const auto& [controller, target] : midiLearnMappings)
    {
        auto object = std::make_unique<juce::DynamicObject>();
        object->setProperty("cc", controller);
        object->setProperty("plugin", target.pluginID.toString());
        object->setProperty("parameter", target.parameterID);
        mappings.add(juce::var(object.release()));
    }
    edit->state.setProperty("emberMidiLearn", juce::JSON::toString(juce::var(mappings), true),
                            &edit->getUndoManager());
}

void EditHolder::notifyEditChanged()
{
    rebuildMeterConnections();
    listeners.call([](Listener& listener) { listener.editChanged(); });
}

void EditHolder::notifyTransportChanged()
{
    listeners.call([](Listener& listener) { listener.transportChanged(); });
}

void EditHolder::notifySelectionChanged()
{
    listeners.call([](Listener& listener) { listener.selectionChanged(); });
}

void EditHolder::notifyTimelineSettingsChanged()
{
    listeners.call([](Listener& listener) { listener.timelineSettingsChanged(); });
}

void EditHolder::notifyRenderChanged()
{
    listeners.call([](Listener& listener) { listener.renderChanged(); });
}

void EditHolder::synchroniseVolumeParameters()
{
    if (edit == nullptr)
        return;
    for (auto* track : getAudioTracks())
        if (auto* volume = track->getVolumePlugin())
        {
            const auto value = volume->volume.get();
            volume->volParam->setParameter(value, juce::sendNotification);
            volume->panParam->setParameter(volume->pan.get(), juce::sendNotification);
        }
    if (auto master = edit->getMasterVolumePlugin())
        master->volParam->setParameter(master->volume.get(), juce::sendNotification);
}

void EditHolder::rebuildMeterConnections()
{
    if (edit == nullptr)
    {
        clearMeterConnections();
        return;
    }

    std::set<uint64_t> liveIDs;
    for (auto* track : getAudioTracks())
    {
        if (track == nullptr)
            continue;
        const auto id = track->itemID.getRawID();
        liveIDs.insert(id);
        if (meterConnections.find(id) == meterConnections.end())
            if (auto* meter = track->getLevelMeterPlugin())
                meterConnections[id] = std::make_unique<MeterConnection>(track->itemID, meter);
    }

    for (auto it = meterConnections.begin(); it != meterConnections.end();)
        if (liveIDs.find(it->first) == liveIDs.end())
            it = meterConnections.erase(it);
        else
            ++it;
}

void EditHolder::clearMeterConnections()
{
    meterConnections.clear();
}
