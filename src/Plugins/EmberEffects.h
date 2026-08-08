#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion::engine;

class EmberGatePlugin : public te::Plugin
{
public:
    explicit EmberGatePlugin(te::PluginCreationInfo);
    ~EmberGatePlugin() override;
    static const char* getPluginName() { return NEEDS_TRANS("Ember Gate"); }
    static const char* xmlTypeName;
    juce::String getName() const override { return "Ember Gate"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getSelectableDescription() override { return "Ember Gate"; }
    int getNumOutputChannelsGivenInputs(int inputs) override { return juce::jmin(inputs, 2); }
    void initialise(const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void applyToBuffer(const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree(const juce::ValueTree&) override;

private:
    juce::CachedValue<float> thresholdValue, attackValue, releaseValue, rangeValue;
    te::AutomatableParameter::Ptr threshold, attack, release, range;
    float envelope[2] { 0.0f, 0.0f };
};

class EmberSaturationPlugin : public te::Plugin
{
public:
    explicit EmberSaturationPlugin(te::PluginCreationInfo);
    ~EmberSaturationPlugin() override;
    static const char* getPluginName() { return NEEDS_TRANS("Ember Tone"); }
    static const char* xmlTypeName;
    juce::String getName() const override { return "Ember Tone"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getSelectableDescription() override { return "Ember saturation and tone"; }
    int getNumOutputChannelsGivenInputs(int inputs) override { return juce::jmin(inputs, 2); }
    void initialise(const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void applyToBuffer(const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree(const juce::ValueTree&) override;

private:
    juce::CachedValue<float> driveValue, toneValue, mixValue, outputValue;
    te::AutomatableParameter::Ptr drive, tone, mix, output;
    juce::IIRFilter filters[2];
    float lastTone = -1.0f;
    void updateFilters();
};

class EmberUtilityPlugin : public te::Plugin
{
public:
    explicit EmberUtilityPlugin(te::PluginCreationInfo);
    ~EmberUtilityPlugin() override;
    static const char* getPluginName() { return NEEDS_TRANS("Ember Utility"); }
    static const char* xmlTypeName;
    juce::String getName() const override { return "Ember Utility"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getSelectableDescription() override { return "Ember gain and stereo utility"; }
    int getNumOutputChannelsGivenInputs(int inputs) override { return juce::jmin(inputs, 2); }
    void initialise(const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    void applyToBuffer(const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree(const juce::ValueTree&) override;

private:
    juce::CachedValue<float> gainValue, widthValue, phaseLeftValue, phaseRightValue, monoValue;
    te::AutomatableParameter::Ptr gain, width, phaseLeft, phaseRight, mono;
};

class EmberTapeDelayPlugin : public te::Plugin
{
public:
    explicit EmberTapeDelayPlugin(te::PluginCreationInfo);
    ~EmberTapeDelayPlugin() override;
    static const char* getPluginName() { return NEEDS_TRANS("Ember Tape Delay"); }
    static const char* xmlTypeName;
    juce::String getName() const override { return "Ember Tape Delay"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getSelectableDescription() override { return "Ember tape-style delay"; }
    int getNumOutputChannelsGivenInputs(int inputs) override { return juce::jmin(inputs, 2); }
    bool noTail() override { return false; }
    double getTailLength() const override { return 4.0; }
    void initialise(const te::PluginInitialisationInfo&) override;
    void deinitialise() override;
    void reset() override;
    void applyToBuffer(const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree(const juce::ValueTree&) override;

private:
    juce::CachedValue<float> timeValue, feedbackValue, mixValue, toneValue, wowValue;
    te::AutomatableParameter::Ptr time, feedback, mix, tone, wow;
    juce::AudioBuffer<float> delayBuffer;
    int writePosition = 0;
    float wowPhase = 0.0f;
    float filterState[2] { 0.0f, 0.0f };
};
