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

    juce::String roleToString(TrackRole role)
    {
        switch (role)
        {
            case TrackRole::audio:       return "audio";
            case TrackRole::instrument:  return "instrument";
            case TrackRole::bus:         return "bus";
            case TrackRole::returnTrack: return "return";
        }
        return "audio";
    }

    TrackRole roleFromString(const juce::String& value)
    {
        if (value == "instrument") return TrackRole::instrument;
        if (value == "bus") return TrackRole::bus;
        if (value == "return") return TrackRole::returnTrack;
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

void EditHolder::selectTrack(te::EditItemID trackID)
{
    if (selectedTrackID == trackID && selectedClipID.isInvalid())
        return;
    selectedTrackID = trackID;
    selectedClipID = {};
    notifySelectionChanged();
}

void EditHolder::selectClip(te::EditItemID clipID)
{
    if (edit == nullptr)
        return;
    if (auto* clip = te::findClipForID(*edit, clipID))
    {
        selectedClipID = clipID;
        if (auto* track = clip->getTrack())
            selectedTrackID = track->itemID;
        notifySelectionChanged();
    }
}

void EditHolder::clearSelection()
{
    selectedTrackID = {};
    selectedClipID = {};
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

te::AudioTrack* EditHolder::addTrack(const juce::String& name)
{
    return addTypedTrack(TrackRole::audio, name);
}

te::AudioTrack* EditHolder::addTypedTrack(TrackRole role, const juce::String& name)
{
    if (edit == nullptr)
        return nullptr;

    const int trackOrder = getNextTrackOrder();
    beginTransaction("Add " + roleToString(role) + " track");
    auto track = edit->insertNewAudioTrack(te::TrackInsertPoint::getEndOfTracks(*edit), nullptr);
    if (track != nullptr)
    {
        const auto defaultName = role == TrackRole::instrument ? "Instrument"
                               : role == TrackRole::bus ? "Bus"
                               : role == TrackRole::returnTrack ? "Return"
                               : "Audio";
        track->setName(name.isNotEmpty() ? name : defaultName);
        track->state.setProperty(emberRoleProperty, roleToString(role), &edit->getUndoManager());
        track->state.setProperty(emberColourProperty,
                                 static_cast<juce::int64>(fallbackTrackColour(track->getName()).getARGB()),
                                 &edit->getUndoManager());
        track->state.setProperty(emberTrackOrderProperty, trackOrder, &edit->getUndoManager());

        if (role == TrackRole::returnTrack)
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
        selectedTrackID = track->itemID;
        selectedClipID = {};
        notifyEditChanged();
        notifySelectionChanged();
    }
    return track.get();
}

bool EditHolder::deleteSelectedTrack()
{
    auto* track = getSelectedTrack();
    if (edit == nullptr || track == nullptr)
        return false;

    beginTransaction("Delete track");
    edit->deleteTrack(track);
    selectedTrackID = {};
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
    if (edit == nullptr || trackID.isInvalid())
        return false;

    auto tracks = getAudioTracks();
    int sourceIndex = -1;
    for (int index = 0; index < tracks.size(); ++index)
        if (tracks[index]->itemID == trackID)
            sourceIndex = index;

    if (!juce::isPositiveAndBelow(sourceIndex, tracks.size())
        || !juce::isPositiveAndBelow(targetIndex, tracks.size())
        || sourceIndex == targetIndex)
        return false;

    tracks.move(sourceIndex, targetIndex);
    beginTransaction("Reorder track");
    for (int index = 0; index < tracks.size(); ++index)
        tracks[index]->state.setProperty(emberTrackOrderProperty, index, &edit->getUndoManager());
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
            return TrackRole::returnTrack;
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

te::WaveAudioClip* EditHolder::importAudioFile(const juce::File& file, int trackIndex,
                                               tracktion::TimePosition position)
{
    auto* track = getTrackAt(trackIndex);
    if (track == nullptr || !file.existsAsFile())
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
    if (track == nullptr)
        track = getTrackAt(0);
    if (track == nullptr)
        track = addTrack("MIDI");
    if (track == nullptr)
        return nullptr;

    const auto duration = tracktion::TimeDuration::fromSeconds(juce::jmax(1.0, merged.getEndTime() + 0.25));
    beginTransaction("Import MIDI");
    auto clip = track->insertMIDIClip(file.getFileNameWithoutExtension(), { position, duration }, nullptr);
    if (clip == nullptr)
        return nullptr;
    clip->getSequence().importMidiSequence(merged, edit.get(), position, &edit->getUndoManager());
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
    if (track == nullptr || range.isEmpty())
        return nullptr;
    beginTransaction("Create MIDI clip");
    auto clip = track->insertMIDIClip(name, range, nullptr);
    if (clip != nullptr)
    {
        selectedTrackID = track->itemID;
        selectedClipID = clip->itemID;
        notifyEditChanged();
        notifySelectionChanged();
    }
    return clip.get();
}

void EditHolder::beginClipEditGesture(const juce::String& name)
{
    beginTransaction(name);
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
    if (clip == nullptr || newEnd <= newStart)
        return false;
    if (startNewTransaction)
        beginTransaction("Trim clip");
    clip->setStart(newStart, true, false);
    clip->setEnd(newEnd, true);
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
        selectedClipID = right->itemID;
        notifyEditChanged();
        notifySelectionChanged();
        return true;
    }
    return false;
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
        selectedClipID = duplicate->itemID;
        notifyEditChanged();
        notifySelectionChanged();
        return true;
    }
    return false;
}

bool EditHolder::deleteSelectedClip()
{
    auto* clip = getSelectedClip();
    if (clip == nullptr)
        return false;
    beginTransaction("Delete clip");
    clip->removeFromParent();
    selectedClipID = {};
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
    notifyEditChanged();
    return true;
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
            notifyEditChanged();
            return true;
        }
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
