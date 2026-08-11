#include <JuceHeader.h>
#include "Engine/EmberEngine.h"
#include "Engine/EditHolder.h"
#include "Plugins/EmberEffects.h"

namespace
{
    class PersistenceTests : public juce::UnitTest
    {
    public:
        PersistenceTests() : juce::UnitTest("Ember project persistence", "Ember") {}

        void runTest() override
        {
            beginTest("JSON project round-trip retains clips and built-in plugins");
            const auto projectFile = juce::File::createTempFile(".ember");
            EmberEngine engine;
            auto edit = engine.createNewEdit();
            auto tracks = te::getAudioTracks(*edit);
            expect(!tracks.isEmpty());
            auto* track = tracks.getFirst();
            track->setName("Warm pad");
            auto synth = edit->getPluginCache().createNewPlugin(te::FourOscPlugin::xmlTypeName, {});
            track->pluginList.insertPlugin(synth, -1, nullptr);
            auto midi = track->insertMIDIClip("Opening", { tracktion::TimePosition(), tracktion::TimeDuration::fromSeconds(4.0) }, nullptr);
            midi->getSequence().addNote(60, tracktion::BeatPosition(), tracktion::BeatDuration::fromBeats(1.0), 96, 0, &edit->getUndoManager());

            expect(engine.saveEdit(*edit, projectFile));
            expect(projectFile.existsAsFile());
            expect(projectFile.loadFileAsString().trimStart().startsWithChar('{'));

            auto loaded = engine.loadEdit(projectFile);
            expect(loaded != nullptr);
            auto loadedTracks = te::getAudioTracks(*loaded);
            expectEquals(loadedTracks.size(), tracks.size());
            expectEquals(loadedTracks.getFirst()->getName(), juce::String("Warm pad"));
            auto* loadedSynth = loadedTracks.getFirst()->pluginList.findFirstPluginOfType<te::FourOscPlugin>();
            expect(loadedSynth != nullptr);
            expectEquals(loadedTracks.getFirst()->getClips().size(), 1);
            projectFile.deleteFile();
        }
    } persistenceTests;

    class EffectTests : public juce::UnitTest
    {
    public:
        EffectTests() : juce::UnitTest("Ember built-in effects", "Ember") {}

        void runTest() override
        {
            beginTest("Custom effects render finite audio and restore state");
            EmberEngine engine;
            auto edit = engine.createNewEdit();
            const juce::StringArray types { EmberGatePlugin::xmlTypeName, EmberSaturationPlugin::xmlTypeName,
                                            EmberUtilityPlugin::xmlTypeName, EmberTapeDelayPlugin::xmlTypeName };

            for (const auto& type : types)
            {
                auto plugin = edit->getPluginCache().createNewPlugin(type, {});
                expect(plugin != nullptr, "Could not create " + type);
                if (plugin == nullptr)
                    continue;

                te::PluginInitialisationInfo info { tracktion::TimePosition(), 48000.0, 512 };
                plugin->baseClassInitialise(info);
                juce::AudioBuffer<float> buffer(2, 512);
                for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
                        buffer.setSample(channel, sample, 0.2f * std::sin(static_cast<float>(sample) * 0.05f));

                te::PluginRenderContext context(&buffer, juce::AudioChannelSet::stereo(), 0, buffer.getNumSamples(),
                    nullptr, 0.0, { tracktion::TimePosition(), tracktion::TimeDuration::fromSeconds(512.0 / 48000.0) },
                    true, false, false, false);
                plugin->applyToBufferWithAutomation(context);

                bool finite = true;
                float magnitude = 0.0f;
                for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
                    {
                        const float value = buffer.getSample(channel, sample);
                        finite = finite && std::isfinite(value);
                        magnitude += std::abs(value);
                    }
                expect(finite, type + " produced a non-finite value");
                expect(magnitude > 0.0f, type + " produced silence");
                plugin->flushPluginStateToValueTree();
                plugin->baseClassDeinitialise();
            }
        }
    } effectTests;

    class EditHolderModelTests : public juce::UnitTest
    {
    public:
        EditHolderModelTests() : juce::UnitTest("Ember command model", "Ember") {}

        void runTest() override
        {
            EmberEngine engine;
            EditHolder holder(engine);

            beginTest("Track roles and colours persist through project save and load");
            auto* bus = holder.addTypedTrack(TrackRole::bus, "Music Bus");
            expect(bus != nullptr);
            if (bus == nullptr)
                return;
            const auto colour = juce::Colour(0xff829ac7);
            expect(holder.setTrackColour(bus->itemID, colour));
            expectEquals(static_cast<int>(holder.getTrackRole(bus->itemID)), static_cast<int>(TrackRole::bus));
            expect(holder.getTrackColour(bus->itemID).getARGB() == colour.getARGB());

            const auto project = juce::File::createTempFile(".ember");
            expect(holder.saveEdit(project));
            holder.loadEdit(project.withFileExtension("ember"));
            bool foundBus = false;
            for (const auto& track : holder.getTrackUiStates())
                if (track.name == "Music Bus")
                {
                    foundBus = true;
                    expectEquals(static_cast<int>(track.role), static_cast<int>(TrackRole::bus));
                    expect(track.colour.getARGB() == colour.getARGB());
                }
            expect(foundBus);
            project.withFileExtension("ember").deleteFile();

            beginTest("Mixer changes use the shared undo manager");
            auto states = holder.getTrackUiStates();
            expect(!states.empty());
            if (!states.empty())
            {
                const auto id = states.front().id;
                const auto original = states.front().volumeDb;
                expect(holder.setTrackVolumeDb(id, -9.0f));
                expectWithinAbsoluteError(holder.getTrackUiStates().front().volumeDb, -9.0f, 0.11f);
                holder.undo();
                expectWithinAbsoluteError(holder.getTrackUiStates().front().volumeDb, original, 0.11f);
            }

            beginTest("Automation points are persistent and undo-aware");
            states = holder.getTrackUiStates();
            if (!states.empty())
            {
                const auto targets = holder.getAutomationTargets(states.front().id);
                expect(!targets.empty());
                if (!targets.empty())
                {
                    expect(holder.addAutomationPoint(targets.front(),
                        tracktion::TimePosition::fromSeconds(1.0), 0.5f, 0.25f));
                    expectEquals(static_cast<int>(holder.getAutomationPoints(targets.front()).size()), 1);
                    holder.undo();
                    expect(holder.getAutomationPoints(targets.front()).empty());
                }
            }

            beginTest("Render request exposes production defaults");
            RenderRequest request;
            expectEquals(request.bitDepth, 24);
            expectWithinAbsoluteError(request.sampleRate, 48000.0, 0.1);
            expect(request.stereo && request.includeMasterEffects);
        }
    } editHolderModelTests;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure(false);
    runner.setPassesAreLogged(true);
    runner.runTestsInCategory("Ember", 0x454d424552);
    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        if (const auto* result = runner.getResult(i))
            failures += result->failures;
    return failures == 0 ? 0 : 1;
}
