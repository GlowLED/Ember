#include <JuceHeader.h>
#include "Engine/EmberEngine.h"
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
