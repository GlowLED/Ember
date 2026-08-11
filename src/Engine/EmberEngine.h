#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion::engine;

enum class TimelineTimeFormat { barsBeats, minutesSeconds };
enum class TimelineSnapType
{
    grid,
    gridRelative,
    events,
    shuffle,
    cursor,
    gridCursor,
    eventsCursor,
    eventsGridCursor
};
enum class MusicalGrid
{
    adaptToZoom,
    bar,
    beat,
    halfNote,
    quarterNote,
    eighthNote,
    sixteenthNote
};
enum class TimeGrid
{
    adaptToZoom,
    oneSecond,
    fiveHundredMs,
    twoHundredFiftyMs,
    oneHundredMs,
    fiftyMs,
    tenMs
};

struct TimelineSettings
{
    bool snapEnabled = true;
    TimelineSnapType snapType = TimelineSnapType::grid;
    TimelineTimeFormat timeFormat = TimelineTimeFormat::barsBeats;
    MusicalGrid musicalGrid = MusicalGrid::adaptToZoom;
    TimeGrid timeGrid = TimeGrid::adaptToZoom;

    bool operator== (const TimelineSettings&) const = default;
};

struct EmberProjectViewState
{
    TimelineSettings timeline;
};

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
    std::unique_ptr<te::Edit> loadEdit(const juce::File& file, EmberProjectViewState* viewState = nullptr);
    bool saveEdit(te::Edit& edit, const juce::File& file,
                  const EmberProjectViewState& viewState = {}, bool markSaved = true);

    void initialiseAudioDevices();
    void shutdownAudioDevices();

    te::DeviceManager& getDeviceManager() { return engine.getDeviceManager(); }

private:
    te::Engine engine { "Ember", nullptr, std::make_unique<EmberEngineBehaviour>() };
    bool audioDevicesInitialised = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EmberEngine)
};
