#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "EmberEngine.h"

namespace te = tracktion::engine;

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

    te::EditItemID getSelectedTrackID() const { return selectedTrackID; }
    te::EditItemID getSelectedClipID() const { return selectedClipID; }
    te::AudioTrack* getSelectedTrack() const;
    te::Clip* getSelectedClip() const;
    void selectTrack(te::EditItemID trackID);
    void selectClip(te::EditItemID clipID);
    void clearSelection();

    te::AudioTrack* addTrack(const juce::String& name = {});
    bool deleteSelectedTrack();
    bool renameTrack(te::EditItemID trackID, const juce::String& name);

    te::WaveAudioClip* importAudioFile(const juce::File& file, int trackIndex,
                                       tracktion::TimePosition position);
    te::MidiClip* importMidiFile(const juce::File& file, tracktion::TimePosition position);
    bool exportSelectedMidiFile(const juce::File& file);
    te::MidiClip* createMidiClip(int trackIndex, tracktion::TimeRange range,
                                 const juce::String& name = "MIDI clip");
    bool moveSelectedClip(tracktion::TimePosition newStart);
    bool trimSelectedClip(tracktion::TimePosition newStart, tracktion::TimePosition newEnd);
    bool splitSelectedClip(tracktion::TimePosition at);
    bool duplicateSelectedClip();
    bool deleteSelectedClip();
    bool setSelectedClipFades(tracktion::TimeDuration fadeIn, tracktion::TimeDuration fadeOut);
    bool crossfadeSelectedClip();
    bool setSelectedClipGain(float gainDb);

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
    int autosaveTicks = 0;
    struct MidiLearnTarget { te::EditItemID pluginID; juce::String parameterID; };
    std::map<int, MidiLearnTarget> midiLearnMappings;
    te::EditItemID midiLearnPluginID;
    juce::String midiLearnParameterID;
    std::atomic<int> pendingControllerMessage { -1 };
    int compSourceIndex = -1;

    void setupEdit();
    void notifyEditChanged();
    void notifyTransportChanged();
    void notifySelectionChanged();
    te::AudioTrack* getTrackAt(int trackIndex) const;
    void beginTransaction(const juce::String& name);
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage&) override;
    void handleAsyncUpdate() override;
    void restoreMidiLearnMappings();
    void persistMidiLearnMappings();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EditHolder)
};
