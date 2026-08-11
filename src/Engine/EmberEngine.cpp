#include "EmberEngine.h"
#include "../Plugins/EmberEffects.h"

namespace
{
    template<typename Enum>
    Enum enumFromInt(const juce::var& value, Enum fallback, int maximum)
    {
        if (value.isVoid())
            return fallback;
        const auto integer = static_cast<int>(value);
        return juce::isPositiveAndBelow(integer, maximum) ? static_cast<Enum>(integer) : fallback;
    }

    juce::var encodeViewState(const EmberProjectViewState& state)
    {
        auto timeline = std::make_unique<juce::DynamicObject>();
        timeline->setProperty("snapEnabled", state.timeline.snapEnabled);
        timeline->setProperty("snapType", static_cast<int>(state.timeline.snapType));
        timeline->setProperty("timeFormat", static_cast<int>(state.timeline.timeFormat));
        timeline->setProperty("musicalGrid", static_cast<int>(state.timeline.musicalGrid));
        timeline->setProperty("timeGrid", static_cast<int>(state.timeline.timeGrid));

        auto view = std::make_unique<juce::DynamicObject>();
        view->setProperty("timeline", juce::var(timeline.release()));
        return juce::var(view.release());
    }

    EmberProjectViewState decodeViewState(const juce::var& value)
    {
        EmberProjectViewState state;
        auto* view = value.getDynamicObject();
        auto* timeline = view != nullptr ? view->getProperty("timeline").getDynamicObject() : nullptr;
        if (timeline == nullptr)
            return state;

        const auto get = [timeline](const char* name) { return timeline->getProperty(name); };
        if (!get("snapEnabled").isVoid())
            state.timeline.snapEnabled = static_cast<bool>(get("snapEnabled"));
        state.timeline.snapType = enumFromInt(get("snapType"), TimelineSnapType::grid, 8);
        state.timeline.timeFormat = enumFromInt(get("timeFormat"), TimelineTimeFormat::barsBeats, 2);
        state.timeline.musicalGrid = enumFromInt(get("musicalGrid"), MusicalGrid::adaptToZoom, 7);
        state.timeline.timeGrid = enumFromInt(get("timeGrid"), TimeGrid::adaptToZoom, 7);
        return state;
    }

    juce::var encodeValue(const juce::var& value)
    {
        if (!value.isBinaryData())
            return value;
        auto object = std::make_unique<juce::DynamicObject>();
        object->setProperty("kind", "binary");
        if (const auto* data = value.getBinaryData())
            object->setProperty("value", juce::Base64::toBase64(data->getData(), data->getSize()));
        return juce::var(object.release());
    }

    juce::var encodeTree(const juce::ValueTree& tree)
    {
        auto object = std::make_unique<juce::DynamicObject>();
        object->setProperty("type", tree.getType().toString());

        auto properties = std::make_unique<juce::DynamicObject>();
        for (int i = 0; i < tree.getNumProperties(); ++i)
        {
            const auto name = tree.getPropertyName(i);
            properties->setProperty(name, encodeValue(tree.getProperty(name)));
        }
        object->setProperty("properties", juce::var(properties.release()));

        juce::Array<juce::var> children;
        for (int i = 0; i < tree.getNumChildren(); ++i)
            children.add(encodeTree(tree.getChild(i)));
        object->setProperty("children", juce::var(children));
        return juce::var(object.release());
    }

    juce::var decodeValue(const juce::var& value)
    {
        if (auto* object = value.getDynamicObject())
        {
            if (object->getProperty("kind").toString() == "binary")
            {
                juce::MemoryBlock data;
                juce::MemoryOutputStream output(data, false);
                if (juce::Base64::convertFromBase64(output, object->getProperty("value").toString()))
                    return juce::var(data);
            }
        }
        return value;
    }

    juce::ValueTree decodeTree(const juce::var& value)
    {
        auto* object = value.getDynamicObject();
        if (object == nullptr)
            return {};
        const auto type = object->getProperty("type").toString();
        if (type.isEmpty())
            return {};
        juce::ValueTree tree { juce::Identifier(type) };
        if (auto* properties = object->getProperty("properties").getDynamicObject())
        {
            const auto& values = properties->getProperties();
            for (int i = 0; i < values.size(); ++i)
                tree.setProperty(values.getName(i), decodeValue(values.getValueAt(i)), nullptr);
        }
        if (auto* children = object->getProperty("children").getArray())
            for (const auto& child : *children)
                if (auto decoded = decodeTree(child); decoded.isValid())
                    tree.addChild(decoded, -1, nullptr);
        return tree;
    }

    bool isEmberJson(const juce::File& file)
    {
        auto stream = file.createInputStream();
        if (stream == nullptr)
            return false;
        while (!stream->isExhausted())
        {
            const auto character = static_cast<juce::juce_wchar>(stream->readByte());
            if (!juce::CharacterFunctions::isWhitespace(character))
                return character == '{';
        }
        return false;
    }
}

EmberEngine::EmberEngine()
{
    auto& plugins = engine.getPluginManager();
    plugins.createBuiltInType<EmberGatePlugin>();
    plugins.createBuiltInType<EmberSaturationPlugin>();
    plugins.createBuiltInType<EmberUtilityPlugin>();
    plugins.createBuiltInType<EmberTapeDelayPlugin>();
}

EmberEngine::~EmberEngine()
{
    shutdownAudioDevices();
}

std::unique_ptr<te::Edit> EmberEngine::createNewEdit()
{
    auto editFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("Ember_temp.ember");
    auto edit = te::createEmptyEdit(engine, editFile);
    edit->playInStopEnabled = true;
    edit->ensureNumberOfAudioTracks(4);
    return edit;
}

std::unique_ptr<te::Edit> EmberEngine::loadEdit(const juce::File& file, EmberProjectViewState* viewState)
{
    if (viewState != nullptr)
        *viewState = {};
    if (file.existsAsFile())
    {
        std::unique_ptr<te::Edit> edit;
        if (isEmberJson(file))
        {
            const auto parsed = juce::JSON::parse(file.loadFileAsString());
            if (auto* root = parsed.getDynamicObject())
            {
                const int version = static_cast<int>(root->getProperty("formatVersion"));
                if (version > 0 && version <= 3)
                {
                    auto state = decodeTree(root->getProperty("edit"));
                    if (state.isValid())
                        edit = te::loadEditFromState(engine, state, te::Edit::forEditing);
                    if (version >= 3 && viewState != nullptr)
                        *viewState = decodeViewState(root->getProperty("viewState"));
                }
            }
        }
        else
        {
            edit = te::loadEditFromFile(engine, file, te::Edit::forEditing);
        }
        if (edit != nullptr)
        {
            edit->playInStopEnabled = true;
            return edit;
        }
    }
    return createNewEdit();
}

bool EmberEngine::saveEdit(te::Edit& edit, const juce::File& file,
                           const EmberProjectViewState& viewState, bool markSaved)
{
    const auto target = file.withFileExtension("ember");
    edit.flushState();

    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("formatVersion", 3);
    root->setProperty("application", "Ember");
    root->setProperty("applicationVersion", "0.2.0");
    root->setProperty("savedAt", juce::Time::getCurrentTime().toISO8601(true));
    root->setProperty("edit", encodeTree(edit.state));
    root->setProperty("viewState", encodeViewState(viewState));
    const auto json = juce::JSON::toString(juce::var(root.release()), true);

    if (!target.getParentDirectory().createDirectory())
        return false;
    juce::TemporaryFile temporary(target);
    {
        auto output = temporary.getFile().createOutputStream();
        if (output == nullptr || !output->writeText(json, false, false, "\n"))
            return false;
        output->flush();
    }
    const bool saved = temporary.overwriteTargetFileWithTemporary();
    if (saved && markSaved)
        edit.resetChangedStatus();
    return saved;
}

void EmberEngine::initialiseAudioDevices()
{
    auto& dm = engine.getDeviceManager();
    if (!audioDevicesInitialised)
    {
        dm.initialise(2, 2);
        audioDevicesInitialised = true;
    }

    for (int i = 0; i < dm.getNumWaveInDevices(); i++)
    {
        if (auto* wip = dm.getWaveInDevice(i))
        {
            wip->setStereoPair(false);
            wip->setMonitorMode(te::InputDevice::MonitorMode::automatic);
            wip->setEnabled(true);
        }
    }

    for (int i = 0; i < dm.getNumWaveOutDevices(); i++)
    {
        if (auto* wop = dm.getWaveOutDevice(i))
        {
            wop->setEnabled(true);
        }
    }
}

void EmberEngine::shutdownAudioDevices()
{
    if (audioDevicesInitialised)
    {
        engine.getDeviceManager().saveSettings();
        engine.getDeviceManager().closeDevices();
        audioDevicesInitialised = false;
    }
}
