#include "EmberEffects.h"

namespace
{
    const juce::Identifier thresholdID { "threshold" };
    const juce::Identifier attackID { "attack" };
    const juce::Identifier releaseID { "release" };
    const juce::Identifier rangeID { "range" };
    const juce::Identifier driveID { "drive" };
    const juce::Identifier toneID { "tone" };
    const juce::Identifier mixID { "mix" };
    const juce::Identifier outputID { "output" };
    const juce::Identifier gainID { "gain" };
    const juce::Identifier widthID { "width" };
    const juce::Identifier phaseLeftID { "phaseLeft" };
    const juce::Identifier phaseRightID { "phaseRight" };
    const juce::Identifier monoID { "mono" };
    const juce::Identifier timeID { "timeMs" };
    const juce::Identifier feedbackID { "feedback" };
    const juce::Identifier wowID { "wow" };

    juce::String dbText(float value) { return juce::String(value, 1) + " dB"; }
    float dbFromText(const juce::String& value) { return value.getFloatValue(); }
    juce::String percentText(float value) { return juce::String(juce::roundToInt(value * 100.0f)) + "%"; }
    float percentFromText(const juce::String& value) { return value.getFloatValue() / 100.0f; }
}

const char* EmberGatePlugin::xmlTypeName = "emberGate";

EmberGatePlugin::EmberGatePlugin(te::PluginCreationInfo info) : Plugin(info)
{
    auto* undo = getUndoManager();
    thresholdValue.referTo(state, thresholdID, undo, -36.0f);
    attackValue.referTo(state, attackID, undo, 8.0f);
    releaseValue.referTo(state, releaseID, undo, 160.0f);
    rangeValue.referTo(state, rangeID, undo, -48.0f);
    threshold = addParam("threshold", "Threshold", { -80.0f, 0.0f }, dbText, dbFromText);
    attack = addParam("attack", "Attack", { 0.1f, 200.0f });
    release = addParam("release", "Release", { 5.0f, 2000.0f });
    range = addParam("range", "Range", { -80.0f, 0.0f }, dbText, dbFromText);
    threshold->attachToCurrentValue(thresholdValue);
    attack->attachToCurrentValue(attackValue);
    release->attachToCurrentValue(releaseValue);
    range->attachToCurrentValue(rangeValue);
}

EmberGatePlugin::~EmberGatePlugin()
{
    notifyListenersOfDeletion();
    threshold->detachFromCurrentValue(); attack->detachFromCurrentValue();
    release->detachFromCurrentValue(); range->detachFromCurrentValue();
}

void EmberGatePlugin::initialise(const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    envelope[0] = envelope[1] = 0.0f;
}

void EmberGatePlugin::applyToBuffer(const te::PluginRenderContext& context)
{
    if (context.destBuffer == nullptr) return;
    const float thresholdGain = juce::Decibels::decibelsToGain(threshold->getCurrentValue());
    const float closedGain = juce::Decibels::decibelsToGain(range->getCurrentValue());
    const float attackCoeff = std::exp(-1.0f / static_cast<float>(sampleRate * attack->getCurrentValue() * 0.001));
    const float releaseCoeff = std::exp(-1.0f / static_cast<float>(sampleRate * release->getCurrentValue() * 0.001));
    for (int channel = 0; channel < juce::jmin(2, context.destBuffer->getNumChannels()); ++channel)
    {
        auto* samples = context.destBuffer->getWritePointer(channel, context.bufferStartSample);
        float env = envelope[channel];
        for (int i = 0; i < context.bufferNumSamples; ++i)
        {
            const float target = std::abs(samples[i]);
            const float coeff = target > env ? attackCoeff : releaseCoeff;
            env = coeff * env + (1.0f - coeff) * target;
            const float openness = juce::jlimit(0.0f, 1.0f, (env - thresholdGain * 0.5f) / juce::jmax(0.000001f, thresholdGain * 0.5f));
            samples[i] *= closedGain + openness * (1.0f - closedGain);
        }
        envelope[channel] = env;
    }
}

void EmberGatePlugin::restorePluginStateFromValueTree(const juce::ValueTree& value)
{
    te::copyPropertiesToCachedValues(value, thresholdValue, attackValue, releaseValue, rangeValue);
    for (auto parameter : getAutomatableParameters()) parameter->updateFromAttachedValue();
}

const char* EmberSaturationPlugin::xmlTypeName = "emberTone";

EmberSaturationPlugin::EmberSaturationPlugin(te::PluginCreationInfo info) : Plugin(info)
{
    auto* undo = getUndoManager();
    driveValue.referTo(state, driveID, undo, 6.0f);
    toneValue.referTo(state, toneID, undo, 0.55f);
    mixValue.referTo(state, mixID, undo, 1.0f);
    outputValue.referTo(state, outputID, undo, -1.0f);
    drive = addParam("drive", "Drive", { 0.0f, 24.0f }, dbText, dbFromText);
    tone = addParam("tone", "Tone", { 0.0f, 1.0f }, percentText, percentFromText);
    mix = addParam("mix", "Mix", { 0.0f, 1.0f }, percentText, percentFromText);
    output = addParam("output", "Output", { -24.0f, 12.0f }, dbText, dbFromText);
    drive->attachToCurrentValue(driveValue); tone->attachToCurrentValue(toneValue);
    mix->attachToCurrentValue(mixValue); output->attachToCurrentValue(outputValue);
}

EmberSaturationPlugin::~EmberSaturationPlugin()
{
    notifyListenersOfDeletion();
    drive->detachFromCurrentValue(); tone->detachFromCurrentValue();
    mix->detachFromCurrentValue(); output->detachFromCurrentValue();
}

void EmberSaturationPlugin::initialise(const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    filters[0].reset(); filters[1].reset(); lastTone = -1.0f; updateFilters();
}

void EmberSaturationPlugin::updateFilters()
{
    const float current = tone->getCurrentValue();
    if (std::abs(current - lastTone) < 0.0001f) return;
    lastTone = current;
    const double frequency = 1200.0 * std::pow(12.0, current);
    const auto coefficients = juce::IIRCoefficients::makeLowPass(sampleRate, juce::jmin(frequency, sampleRate * 0.45));
    filters[0].setCoefficients(coefficients); filters[1].setCoefficients(coefficients);
}

void EmberSaturationPlugin::applyToBuffer(const te::PluginRenderContext& context)
{
    if (context.destBuffer == nullptr) return;
    updateFilters();
    const float pre = juce::Decibels::decibelsToGain(drive->getCurrentValue());
    const float post = juce::Decibels::decibelsToGain(output->getCurrentValue());
    const float wet = mix->getCurrentValue();
    for (int channel = 0; channel < juce::jmin(2, context.destBuffer->getNumChannels()); ++channel)
    {
        auto* samples = context.destBuffer->getWritePointer(channel, context.bufferStartSample);
        for (int i = 0; i < context.bufferNumSamples; ++i)
        {
            const float dry = samples[i];
            const float saturated = std::tanh(dry * pre) / std::tanh(pre);
            samples[i] = (dry + (saturated - dry) * wet) * post;
        }
        filters[channel].processSamples(samples, context.bufferNumSamples);
    }
}

void EmberSaturationPlugin::restorePluginStateFromValueTree(const juce::ValueTree& value)
{
    te::copyPropertiesToCachedValues(value, driveValue, toneValue, mixValue, outputValue);
    for (auto parameter : getAutomatableParameters()) parameter->updateFromAttachedValue();
}

const char* EmberUtilityPlugin::xmlTypeName = "emberUtility";

EmberUtilityPlugin::EmberUtilityPlugin(te::PluginCreationInfo info) : Plugin(info)
{
    auto* undo = getUndoManager();
    gainValue.referTo(state, gainID, undo, 0.0f); widthValue.referTo(state, widthID, undo, 1.0f);
    phaseLeftValue.referTo(state, phaseLeftID, undo, 0.0f); phaseRightValue.referTo(state, phaseRightID, undo, 0.0f);
    monoValue.referTo(state, monoID, undo, 0.0f);
    gain = addParam("gain", "Gain", { -60.0f, 24.0f }, dbText, dbFromText);
    width = addParam("width", "Width", { 0.0f, 2.0f });
    phaseLeft = addParam("phaseLeft", "Invert left", { 0.0f, 1.0f });
    phaseRight = addParam("phaseRight", "Invert right", { 0.0f, 1.0f });
    mono = addParam("mono", "Mono", { 0.0f, 1.0f });
    gain->attachToCurrentValue(gainValue); width->attachToCurrentValue(widthValue);
    phaseLeft->attachToCurrentValue(phaseLeftValue); phaseRight->attachToCurrentValue(phaseRightValue);
    mono->attachToCurrentValue(monoValue);
}

EmberUtilityPlugin::~EmberUtilityPlugin()
{
    notifyListenersOfDeletion();
    gain->detachFromCurrentValue(); width->detachFromCurrentValue(); phaseLeft->detachFromCurrentValue();
    phaseRight->detachFromCurrentValue(); mono->detachFromCurrentValue();
}

void EmberUtilityPlugin::applyToBuffer(const te::PluginRenderContext& context)
{
    if (context.destBuffer == nullptr) return;
    const float outputGain = juce::Decibels::decibelsToGain(gain->getCurrentValue());
    const bool invertL = phaseLeft->getCurrentValue() >= 0.5f;
    const bool invertR = phaseRight->getCurrentValue() >= 0.5f;
    const bool makeMono = mono->getCurrentValue() >= 0.5f;
    const float stereoWidth = width->getCurrentValue();
    auto* left = context.destBuffer->getWritePointer(0, context.bufferStartSample);
    auto* right = context.destBuffer->getNumChannels() > 1 ? context.destBuffer->getWritePointer(1, context.bufferStartSample) : nullptr;
    for (int i = 0; i < context.bufferNumSamples; ++i)
    {
        float l = left[i] * (invertL ? -1.0f : 1.0f);
        float r = right != nullptr ? right[i] * (invertR ? -1.0f : 1.0f) : l;
        const float mid = (l + r) * 0.5f;
        const float side = makeMono ? 0.0f : (l - r) * 0.5f * stereoWidth;
        left[i] = (mid + side) * outputGain;
        if (right != nullptr) right[i] = (mid - side) * outputGain;
    }
}

void EmberUtilityPlugin::restorePluginStateFromValueTree(const juce::ValueTree& value)
{
    te::copyPropertiesToCachedValues(value, gainValue, widthValue, phaseLeftValue, phaseRightValue, monoValue);
    for (auto parameter : getAutomatableParameters()) parameter->updateFromAttachedValue();
}

const char* EmberTapeDelayPlugin::xmlTypeName = "emberTapeDelay";

EmberTapeDelayPlugin::EmberTapeDelayPlugin(te::PluginCreationInfo info) : Plugin(info)
{
    auto* undo = getUndoManager();
    timeValue.referTo(state, timeID, undo, 375.0f); feedbackValue.referTo(state, feedbackID, undo, 0.38f);
    mixValue.referTo(state, mixID, undo, 0.24f); toneValue.referTo(state, toneID, undo, 0.45f); wowValue.referTo(state, wowID, undo, 0.08f);
    time = addParam("timeMs", "Time", { 20.0f, 1800.0f });
    feedback = addParam("feedback", "Feedback", { 0.0f, 0.92f }, percentText, percentFromText);
    mix = addParam("mix", "Mix", { 0.0f, 1.0f }, percentText, percentFromText);
    tone = addParam("tone", "Tone", { 0.0f, 1.0f }, percentText, percentFromText);
    wow = addParam("wow", "Wow", { 0.0f, 1.0f }, percentText, percentFromText);
    time->attachToCurrentValue(timeValue); feedback->attachToCurrentValue(feedbackValue);
    mix->attachToCurrentValue(mixValue); tone->attachToCurrentValue(toneValue); wow->attachToCurrentValue(wowValue);
}

EmberTapeDelayPlugin::~EmberTapeDelayPlugin()
{
    notifyListenersOfDeletion();
    time->detachFromCurrentValue(); feedback->detachFromCurrentValue(); mix->detachFromCurrentValue();
    tone->detachFromCurrentValue(); wow->detachFromCurrentValue();
}

void EmberTapeDelayPlugin::initialise(const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    delayBuffer.setSize(2, static_cast<int>(sampleRate * 2.1), false, true, true);
    reset();
}

void EmberTapeDelayPlugin::deinitialise()
{
    delayBuffer.setSize(0, 0);
}

void EmberTapeDelayPlugin::reset()
{
    delayBuffer.clear(); writePosition = 0; wowPhase = 0.0f; filterState[0] = filterState[1] = 0.0f;
}

void EmberTapeDelayPlugin::applyToBuffer(const te::PluginRenderContext& context)
{
    if (context.destBuffer == nullptr || delayBuffer.getNumSamples() == 0) return;
    const float feedbackAmount = feedback->getCurrentValue();
    const float wet = mix->getCurrentValue();
    const float wowDepth = wow->getCurrentValue() * static_cast<float>(sampleRate * 0.003);
    const float lowPass = 0.02f + tone->getCurrentValue() * 0.35f;
    const int size = delayBuffer.getNumSamples();
    for (int i = 0; i < context.bufferNumSamples; ++i)
    {
        const float modulation = std::sin(wowPhase) * wowDepth;
        wowPhase += static_cast<float>(juce::MathConstants<double>::twoPi * 0.45 / sampleRate);
        if (wowPhase > juce::MathConstants<float>::twoPi) wowPhase -= juce::MathConstants<float>::twoPi;
        const int delaySamples = juce::jlimit(1, size - 2, static_cast<int>(time->getCurrentValue() * sampleRate * 0.001f + modulation));
        int readPosition = writePosition - delaySamples;
        if (readPosition < 0) readPosition += size;
        for (int channel = 0; channel < juce::jmin(2, context.destBuffer->getNumChannels()); ++channel)
        {
            auto* output = context.destBuffer->getWritePointer(channel, context.bufferStartSample);
            const float dry = output[i];
            float delayed = delayBuffer.getSample(channel, readPosition);
            filterState[channel] += lowPass * (delayed - filterState[channel]);
            delayed = std::tanh(filterState[channel] * 1.08f);
            delayBuffer.setSample(channel, writePosition, dry + delayed * feedbackAmount);
            output[i] = dry + (delayed - dry) * wet;
        }
        if (++writePosition >= size) writePosition = 0;
    }
}

void EmberTapeDelayPlugin::restorePluginStateFromValueTree(const juce::ValueTree& value)
{
    te::copyPropertiesToCachedValues(value, timeValue, feedbackValue, mixValue, toneValue, wowValue);
    for (auto parameter : getAutomatableParameters()) parameter->updateFromAttachedValue();
}
