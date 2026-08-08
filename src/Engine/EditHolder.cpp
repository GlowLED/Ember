#include "EditHolder.h"
#include "../Plugins/EmberEffects.h"
#include "../Content/StarterContent.h"
#include <random>

EditHolder::EditHolder(EmberEngine& engine)
    : emberEngine(engine)
{
    createNewEdit();
    emberEngine.getDeviceManager().deviceManager.addMidiInputDeviceCallback({}, this);
    startTimerHz(30);
}

EditHolder::~EditHolder()
{
    stopTimer();
    cancelPendingUpdate();
    emberEngine.getDeviceManager().deviceManager.removeMidiInputDeviceCallback({}, this);
    if (edit != nullptr)
    {
        edit->getTransport().stop(true, true);
    }
}

void EditHolder::createNewEdit()
{
    edit = emberEngine.createNewEdit();
    currentFile = juce::File{};
    selectedTrackID = {};
    selectedClipID = {};
    setupEdit();

    notifyEditChanged();
    notifySelectionChanged();
}

void EditHolder::loadEdit(const juce::File& file)
{
    edit = emberEngine.loadEdit(file);
    currentFile = file;
    selectedTrackID = {};
    selectedClipID = {};
    setupEdit();
    notifyEditChanged();
    notifySelectionChanged();
}

bool EditHolder::saveEdit(const juce::File& file)
{
    if (edit != nullptr)
    {
        const bool saved = emberEngine.saveEdit(*edit, file);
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

    emberEngine.initialiseAudioDevices();

    edit->getTransport().ensureContextAllocated();
    restoreMidiLearnMappings();

    int trackNum = 0;
    for (auto instance : edit->getAllInputDevices())
    {
        if (instance->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
        {
            auto audioTracks = te::getAudioTracks(*edit);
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
        notifyEditChanged();
    }
}

void EditHolder::redo()
{
    if (edit != nullptr)
    {
        edit->redo();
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

    auto audioTracks = te::getAudioTracks(*edit);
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

    auto audioTracks = te::getAudioTracks(*edit);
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
    if (edit == nullptr)
        return nullptr;

    auto tracks = te::getAudioTracks(*edit);
    return juce::isPositiveAndBelow(trackIndex, tracks.size()) ? tracks[trackIndex] : nullptr;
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

void EditHolder::beginTransaction(const juce::String& name)
{
    if (edit != nullptr)
        edit->getUndoManager().beginNewTransaction(name);
}

te::AudioTrack* EditHolder::addTrack(const juce::String& name)
{
    if (edit == nullptr)
        return nullptr;

    beginTransaction("Add track");
    auto track = edit->insertNewAudioTrack(te::TrackInsertPoint::getEndOfTracks(*edit), nullptr);
    if (track != nullptr)
    {
        if (name.isNotEmpty())
            track->setName(name);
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

bool EditHolder::moveSelectedClip(tracktion::TimePosition newStart)
{
    auto* clip = getSelectedClip();
    if (clip == nullptr)
        return false;
    beginTransaction("Move clip");
    auto position = clip->getPosition();
    position.time = position.time.movedToStartAt(newStart);
    clip->setPosition(position);
    notifyEditChanged();
    return true;
}

bool EditHolder::trimSelectedClip(tracktion::TimePosition newStart, tracktion::TimePosition newEnd)
{
    auto* clip = getSelectedClip();
    if (clip == nullptr || newEnd <= newStart)
        return false;
    beginTransaction("Trim clip");
    clip->setStart(newStart, true, false);
    clip->setEnd(newEnd, true);
    notifyEditChanged();
    return true;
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

bool EditHolder::setSelectedClipFades(tracktion::TimeDuration fadeIn, tracktion::TimeDuration fadeOut)
{
    auto* clip = dynamic_cast<te::AudioClipBase*>(getSelectedClip());
    if (clip == nullptr)
        return false;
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
    auto tracks = te::getAudioTracks(*edit);
    te::AudioTrack* returnTrack = nullptr;
    for (auto* track : tracks)
        if (track->getName() == "Reverb return")
            returnTrack = track;

    if (returnTrack == nullptr)
    {
        auto newTrack = edit->insertNewAudioTrack(te::TrackInsertPoint::getEndOfTracks(*edit), nullptr);
        returnTrack = newTrack.get();
        returnTrack->setName("Reverb return");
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
    auto tracks = te::getAudioTracks(*edit);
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

void EditHolder::timerCallback()
{
    if (edit != nullptr && edit->getTransport().isPlaying())
    {
        notifyTransportChanged();
    }

    if (edit != nullptr && ++autosaveTicks >= 30 * 60)
    {
        autosaveTicks = 0;
        if (edit->hasChangedSinceSaved())
        {
            const auto autosave = currentFile != juce::File{}
                ? currentFile.getSiblingFile("." + currentFile.getFileNameWithoutExtension() + ".autosave.ember")
                : juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Ember_autosave.ember");
            emberEngine.saveEdit(*edit, autosave, false);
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
