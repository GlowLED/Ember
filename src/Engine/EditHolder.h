#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "EmberEngine.h"

namespace te = tracktion::engine;

enum class TrackRole
{
    audio,
    instrument,
    bus,
    returnTrack
};

struct MeterSnapshot
{
    float leftDb = -100.0f;
    float rightDb = -100.0f;
    float averageDb = -100.0f;
    bool clipped = false;
};

enum class RenderRange { entireProject, loop, selection };
enum class RenderSource { master, selectedTrack, allTrackStems };

struct RenderRequest
{
    RenderRange range = RenderRange::entireProject;
    RenderSource source = RenderSource::master;
    juce::File destinationDirectory;
    juce::String fileName { "Ember Mix" };
    double sampleRate = 48000.0;
    int bitDepth = 24;
    bool stereo = true;
    bool dither = false;
    bool includeMasterEffects = true;
    double tailSeconds = 2.0;
};

struct RenderProgress
{
    float proportion = 0.0f;
    juce::String status { "Idle" };
    bool running = false;
    bool canCancel = false;
};

struct RenderResult
{
    bool success = false;
    bool cancelled = false;
    juce::String error;
    juce::Array<juce::File> files;
};

struct TrackUiState
{
    te::EditItemID id;
    juce::String name;
    TrackRole role = TrackRole::audio;
    juce::Colour colour;
    bool muted = false;
    bool solo = false;
    bool armed = false;
    float volumeDb = 0.0f;
    float pan = 0.0f;
    juce::String outputName;
};

struct PluginUiState
{
    te::EditItemID id;
    te::EditItemID trackID;
    juce::String name;
    juce::String type;
    bool enabled = true;
    bool external = false;
};

struct AutomationTarget
{
    te::EditItemID trackID;
    te::EditItemID pluginID;
    juce::String parameterID;
    juce::String displayName;

    bool operator== (const AutomationTarget& other) const
    {
        return trackID == other.trackID && pluginID == other.pluginID
            && parameterID == other.parameterID;
    }
};

struct AutomationPointState
{
    tracktion::TimePosition time;
    float value = 0.0f;
    float tension = 0.0f;
};

class EditHolder : public juce::Timer,
                   private juce::MidiInputCallback,
                   private juce::AsyncUpdater
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void editChanged() {}
        virtual void transportChanged() {}
        virtual void selectionChanged() {}
        virtual void renderChanged() {}
        virtual void timelineSettingsChanged() {}
    };

    EditHolder(EmberEngine& engine);
    ~EditHolder() override;

    void createNewEdit();
    void loadEdit(const juce::File& file);
    bool saveEdit(const juce::File& file);
    bool saveCurrentEdit();
    bool saveEditAs();
    juce::File getCurrentFile() const { return currentFile; }

    te::Edit* getEdit() const { return edit.get(); }
    juce::Array<te::AudioTrack*> getAudioTracks() const;
    EmberEngine& getEngine() { return emberEngine; }

    void play();
    void stop();
    void record();
    void toggleLoop();

    void undo();
    void redo();

    bool isPlaying() const;
    bool isRecording() const;
    bool isLooping() const;
    double getTempo() const;
    void setTempo(double bpm);
    bool isMetronomeEnabled() const;
    void setMetronomeEnabled(bool enabled);

    tracktion::TimePosition getPosition() const;
    void setPosition(tracktion::TimePosition pos);

    tracktion::TimeRange getLoopRange() const;
    void setLoopRange(tracktion::TimeRange range);

    void armTrackForRecording(int trackIndex, bool arm);
    bool isTrackArmed(int trackIndex) const;

    void addListener(Listener* listener);
    void removeListener(Listener* listener);

    const TimelineSettings& getTimelineSettings() const { return projectViewState.timeline; }
    void setTimelineSettings(const TimelineSettings&);
    void setTimelineSnapEnabled(bool);
    void toggleTimelineSnap();

    te::EditItemID getSelectedTrackID() const { return selectedTrackID; }
    te::EditItemID getSelectedClipID() const { return selectedClipID; }
    te::AudioTrack* getSelectedTrack() const;
    te::Clip* getSelectedClip() const;
    void selectTrack(te::EditItemID trackID);
    void selectClip(te::EditItemID clipID);
    void clearSelection();

    te::AudioTrack* addTrack(const juce::String& name = {});
    te::AudioTrack* addTypedTrack(TrackRole role, const juce::String& name = {});
    bool deleteSelectedTrack();
    bool renameTrack(te::EditItemID trackID, const juce::String& name);
    bool reorderTrack(te::EditItemID trackID, int targetIndex);
    std::vector<TrackUiState> getTrackUiStates() const;
    TrackRole getTrackRole(te::EditItemID trackID) const;
    bool setTrackRole(te::EditItemID trackID, TrackRole role);
    juce::Colour getTrackColour(te::EditItemID trackID) const;
    bool setTrackColour(te::EditItemID trackID, juce::Colour colour);
    bool setTrackVolumeDb(te::EditItemID trackID, float volumeDb);
    bool setTrackPan(te::EditItemID trackID, float pan);
    bool routeTrackTo(te::EditItemID sourceTrackID, te::EditItemID destinationTrackID);
    MeterSnapshot getMeterSnapshot(te::EditItemID trackID);
    void clearMeterClip(te::EditItemID trackID);
    float getMasterVolumeDb() const;
    bool setMasterVolumeDb(float volumeDb);

    std::vector<PluginUiState> getPluginUiStates(te::EditItemID trackID) const;
    std::vector<AutomationTarget> getAutomationTargets(te::EditItemID trackID) const;
    std::vector<AutomationPointState> getAutomationPoints(const AutomationTarget&) const;
    bool addAutomationPoint(const AutomationTarget&, tracktion::TimePosition, float value,
                            float tension = 0.0f);
    bool moveAutomationPoint(const AutomationTarget&, int index, tracktion::TimePosition,
                             float value);
    bool removeAutomationPoint(const AutomationTarget&, int index);
    bool setAutomationPointTension(const AutomationTarget&, int index, float tension);
    bool isReadingAutomation() const;
    bool isWritingAutomation() const;
    void setReadingAutomation(bool);
    void setWritingAutomation(bool);

    te::WaveAudioClip* importAudioFile(const juce::File& file, int trackIndex,
                                       tracktion::TimePosition position);
    te::MidiClip* importMidiFile(const juce::File& file, tracktion::TimePosition position);
    bool exportSelectedMidiFile(const juce::File& file);
    te::MidiClip* createMidiClip(int trackIndex, tracktion::TimeRange range,
                                 const juce::String& name = "MIDI clip");
    void beginClipEditGesture(const juce::String& name);
    bool moveSelectedClip(tracktion::TimePosition newStart, bool startNewTransaction = true);
    bool trimSelectedClip(tracktion::TimePosition newStart, tracktion::TimePosition newEnd,
                          bool startNewTransaction = true);
    bool shuffleSelectedClip(tracktion::TimePosition desiredStart, bool startNewTransaction = true);
    bool splitSelectedClip(tracktion::TimePosition at);
    bool duplicateSelectedClip();
    bool deleteSelectedClip();
    bool setSelectedClipFades(tracktion::TimeDuration fadeIn, tracktion::TimeDuration fadeOut,
                              bool startNewTransaction = true);
    bool crossfadeSelectedClip();
    bool setSelectedClipGain(float gainDb);
    bool setSelectedClipMuted(bool muted);

    bool startRender(const RenderRequest&);
    void cancelRender();
    RenderProgress getRenderProgress() const;
    RenderResult getRenderResult() const { return renderResult; }

    te::Plugin::Ptr addPluginToTrack(te::EditItemID trackID, const juce::String& pluginType);
    te::Plugin::Ptr addExternalPluginToTrack(te::EditItemID trackID, const juce::PluginDescription& description);
    bool removePlugin(te::EditItemID pluginID);
    bool addWarmSynthToSelectedTrack();
    bool addSamplerToSelectedTrack();
    bool loadStarterSamplerPreset(const juce::String& presetID);
    bool addEffectToSelectedTrack(const juce::String& pluginType);
    bool createReverbSendForSelectedTrack();
    bool setPluginParameter(te::EditItemID pluginID, const juce::String& parameterID, float value);
    bool beginMidiLearn(te::EditItemID pluginID, const juce::String& parameterID);
    void cancelMidiLearn();
    bool isMidiLearning() const { return midiLearnPluginID.isValid(); }
    bool applyBuiltInPreset(te::EditItemID pluginID, const juce::String& presetID);
    bool toggleSelectedTrackMute();
    bool toggleSelectedTrackSolo();
    bool toggleSelectedTrackArm();

    bool quantiseSelectedMidi(double gridBeats, float strength, float swing);
    bool humaniseSelectedMidi(float amount, uint32_t seed);
    bool addMidiNote(int pitch, double startBeat, double lengthBeats, int velocity = 96);
    bool removeMidiNoteAt(int pitch, double beat);
    bool editMidiNote(int originalPitch, double originalStartBeat, int newPitch,
                      double newStartBeat, double newLengthBeats, int newVelocity = -1);
    bool setMidiControllerValue(int controller, double beat, int value);
    bool cycleSelectedTake();
    bool createCompForSelectedClip();
    bool splitCompAtPlayhead();
    bool useNextTakeForCompAtPlayhead();

    void timerCallback() override;

private:
    EmberEngine& emberEngine;
    std::unique_ptr<te::Edit> edit;
    juce::ListenerList<Listener> listeners;
    te::EditItemID selectedTrackID;
    te::EditItemID selectedClipID;
    juce::File currentFile;
    EmberProjectViewState projectViewState;
    int autosaveTicks = 0;
    struct MidiLearnTarget { te::EditItemID pluginID; juce::String parameterID; };
    std::map<int, MidiLearnTarget> midiLearnMappings;
    te::EditItemID midiLearnPluginID;
    juce::String midiLearnParameterID;
    std::atomic<int> pendingControllerMessage { -1 };
    int compSourceIndex = -1;

    struct MeterConnection;
    std::map<uint64_t, std::unique_ptr<MeterConnection>> meterConnections;
    struct PendingRender { juce::File file; juce::BigInteger tracks; bool masterEffects = false; };
    std::vector<PendingRender> pendingRenders;
    std::shared_ptr<te::EditRenderer::Handle> renderHandle;
    RenderRequest activeRenderRequest;
    RenderProgress renderProgress;
    RenderResult renderResult;
    size_t completedRenderCount = 0;
    size_t totalRenderCount = 0;
    uint64_t renderGeneration = 0;
    std::shared_ptr<std::atomic<bool>> renderOwnerAlive { std::make_shared<std::atomic<bool>>(true) };

    void setupEdit();
    void notifyEditChanged();
    void notifyTransportChanged();
    void notifySelectionChanged();
    void notifyTimelineSettingsChanged();
    te::AudioTrack* getTrackAt(int trackIndex) const;
    int getNextTrackOrder() const;
    void beginTransaction(const juce::String& name);
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage&) override;
    void handleAsyncUpdate() override;
    void restoreMidiLearnMappings();
    void persistMidiLearnMappings();
    void rebuildMeterConnections();
    void clearMeterConnections();
    void startNextRender();
    void notifyRenderChanged();
    void synchroniseVolumeParameters();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EditHolder)
};
