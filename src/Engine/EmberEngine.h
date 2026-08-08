#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion::engine;

class EmberEngineBehaviour : public te::EngineBehaviour
{
public:
    bool autoInitialiseDeviceManager() override { return false; }
};

class EmberEngine
{
public:
    EmberEngine();
    ~EmberEngine();

    te::Engine& getEngine() { return engine; }

    std::unique_ptr<te::Edit> createNewEdit();
    std::unique_ptr<te::Edit> loadEdit(const juce::File& file);
    bool saveEdit(te::Edit& edit, const juce::File& file, bool markSaved = true);

    void initialiseAudioDevices();
    void shutdownAudioDevices();

    te::DeviceManager& getDeviceManager() { return engine.getDeviceManager(); }

private:
    te::Engine engine { "Ember", nullptr, std::make_unique<EmberEngineBehaviour>() };
    bool audioDevicesInitialised = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EmberEngine)
};
