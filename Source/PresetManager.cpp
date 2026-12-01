#include "PresetManager.h"
#include "engine/SporaEngine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace spora
{
namespace
{
constexpr int schemaVersion = 1;
constexpr const char* presetExtension = ".sporaPreset";

constexpr std::array<const char*, 19> presetParameterIds
{
    "clock", "clockSync", "bpm", "syncDiv", "clockRand",
    "blur", "haze", "age", "feed", "decay", "release",
    "pitch", "chance", "spread", "mix",
    "freeze1Level", "freeze2Level", "freeze3Level",
    nullptr
};

struct FactoryValue { const char* id; float plain; };
struct FactoryPreset
{
    const char* name;
    std::vector<FactoryValue> overrides;
};

const std::vector<FactoryPreset>& factories()
{
    static const std::vector<FactoryPreset> values
    {
        { "Init", {} },
        { "Soft Cloud", {
            { "clock", 0.46f }, { "blur", 0.58f }, { "haze", 0.24f },
            { "age", 0.16f }, { "feed", 0.10f }, { "decay", 0.22f },
            { "release", 0.18f }, { "chance", 0.08f }, { "spread", 0.68f },
            { "mix", 0.36f }
        } },
        { "Hazy Bloom", {
            { "clock", 0.34f }, { "blur", 0.78f }, { "haze", 0.76f },
            { "age", 0.34f }, { "feed", 0.26f }, { "decay", 0.18f },
            { "release", 0.64f }, { "chance", 0.20f }, { "spread", 0.90f },
            { "mix", 0.44f }
        } },
        { "Aged Memory", {
            { "clock", 0.56f }, { "blur", 0.66f }, { "haze", 0.46f },
            { "age", 0.84f }, { "feed", 0.42f }, { "decay", 0.48f },
            { "release", 0.52f }, { "chance", -0.18f }, { "spread", 0.74f },
            { "mix", 0.40f }
        } },
        { "Fourth Garden", {
            { "clock", 0.68f }, { "blur", 0.54f }, { "haze", 0.38f },
            { "age", 0.24f }, { "feed", 0.18f }, { "decay", 0.34f },
            { "release", 0.40f }, { "pitch", 3.0f }, { "chance", 0.42f },
            { "spread", 0.86f }, { "mix", 0.42f }
        } }
    };
    return values;
}

const ParamDesc* findDescriptor (const juce::String& id)
{
    int count = 0;
    const auto* descs = SporaEngine::getParamDescs (count);
    for (int i = 0; i < count; ++i)
        if (id == descs[i].id)
            return descs + i;
    return nullptr;
}

float descriptorDefault (const ParamDesc& d)
{
    if (d.type == ParamDesc::Type::Choice)
        return (float) d.defaultIndex;
    if (d.type == ParamDesc::Type::Bool)
        return d.defaultOn ? 1.0f : 0.0f;
    return d.def;
}

float clampPlain (const ParamDesc& d, float plain)
{
    if (d.type == ParamDesc::Type::Choice)
        return (float) juce::jlimit (0, d.numChoices - 1, juce::roundToInt (plain));
    if (d.type == ParamDesc::Type::Bool)
        return plain >= 0.5f ? 1.0f : 0.0f;
    return juce::jlimit (d.min, d.max, plain);
}

bool isPresetParameter (const juce::String& id)
{
    return std::any_of (presetParameterIds.begin(), presetParameterIds.end() - 1,
                        [&] (const char* candidate) { return id == candidate; });
}
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& stateToUse)
    : state (stateToUse)
{
}

juce::File PresetManager::getUserPresetDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Spora").getChildFile ("Presets");
}

bool PresetManager::isFactoryName (const juce::String& name) const
{
    return std::any_of (factories().begin(), factories().end(), [&] (const auto& preset)
    {
        return name.equalsIgnoreCase (preset.name);
    });
}

std::vector<PresetEntry> PresetManager::getPresets() const
{
    jassert (juce::MessageManager::getInstance()->isThisTheMessageThread());
    std::vector<PresetEntry> result;
    result.reserve (factories().size() + 8);

    for (size_t i = 0; i < factories().size(); ++i)
        result.push_back ({ factories()[i].name, true, (int) i, {} });

    const auto directory = getUserPresetDirectory();
    if (! directory.isDirectory())
        return result;

    juce::Array<juce::File> files;
    directory.findChildFiles (files, juce::File::findFiles, false, "*" + juce::String (presetExtension));
    std::sort (files.begin(), files.end(), [] (const auto& a, const auto& b)
    {
        return a.getFileName().compareNatural (b.getFileName()) < 0;
    });

    for (const auto& file : files)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("SPORA_PRESET")
            || xml->getIntAttribute ("schemaVersion") != schemaVersion)
            continue;

        const auto name = xml->getStringAttribute ("name").trim();
        if (name.isNotEmpty() && ! isFactoryName (name))
            result.push_back ({ name, false, -1, file });
    }
    return result;
}

juce::Result PresetManager::applyValues (const std::vector<Value>& values,
                                         bool fillMissingWithDefaults)
{
    jassert (juce::MessageManager::getInstance()->isThisTheMessageThread());

    for (auto idPtr = presetParameterIds.begin(); idPtr != presetParameterIds.end() - 1; ++idPtr)
    {
        const juce::String id (*idPtr);
        const auto* desc = findDescriptor (id);
        auto* parameter = state.getParameter (id);
        if (desc == nullptr || parameter == nullptr)
            return juce::Result::fail ("Missing parameter: " + id);

        auto found = std::find_if (values.begin(), values.end(), [&] (const Value& value)
        {
            return value.id == id;
        });

        if (found == values.end() && ! fillMissingWithDefaults)
            continue;

        const float requested = found != values.end() ? found->plain : descriptorDefault (*desc);
        if (! std::isfinite (requested))
            continue;

        const float plain = clampPlain (*desc, requested);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (plain));
        parameter->endChangeGesture();
    }
    revision.fetch_add (1);
    return juce::Result::ok();
}

std::vector<PresetManager::Value> PresetManager::readUserPreset (const juce::File& file,
                                                                  juce::Result& status) const
{
    std::vector<Value> values;
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("SPORA_PRESET"))
    {
        status = juce::Result::fail ("Invalid preset file");
        return values;
    }
    if (xml->getIntAttribute ("schemaVersion") != schemaVersion)
    {
        status = juce::Result::fail ("Unsupported preset version");
        return values;
    }

    for (auto* child = xml->getFirstChildElement(); child != nullptr;
         child = child->getNextElement())
    {
        if (! child->hasTagName ("PARAM"))
            continue;
        const auto id = child->getStringAttribute ("id");
        const double parsed = child->getDoubleAttribute ("value", std::numeric_limits<double>::quiet_NaN());
        if (isPresetParameter (id) && std::isfinite (parsed))
            values.push_back ({ id, (float) parsed });
    }
    status = juce::Result::ok();
    return values;
}

juce::Result PresetManager::loadPreset (const PresetEntry& entry)
{
    if (entry.factory)
    {
        if (! juce::isPositiveAndBelow (entry.factoryIndex, (int) factories().size()))
            return juce::Result::fail ("Factory preset not found");

        std::vector<Value> overrides;
        for (const auto& value : factories()[(size_t) entry.factoryIndex].overrides)
            overrides.push_back ({ value.id, value.plain });
        return applyValues (overrides, true);
    }

    juce::Result status = juce::Result::ok();
    const auto values = readUserPreset (entry.file, status);
    return status.wasOk() ? applyValues (values, false) : status;
}

juce::Result PresetManager::saveUserPreset (const juce::String& requestedName)
{
    jassert (juce::MessageManager::getInstance()->isThisTheMessageThread());
    const auto name = requestedName.trim();
    if (name.isEmpty())
        return juce::Result::fail ("Enter a preset name");
    if (name.containsAnyOf ("/\\") || isFactoryName (name))
        return juce::Result::fail ("Choose a different preset name");

    const auto legalName = juce::File::createLegalFileName (name).trim();
    if (legalName.isEmpty())
        return juce::Result::fail ("Invalid preset name");

    const auto directory = getUserPresetDirectory();
    const auto createStatus = directory.createDirectory();
    if (createStatus.failed())
        return createStatus;

    juce::XmlElement xml ("SPORA_PRESET");
    xml.setAttribute ("schemaVersion", schemaVersion);
    xml.setAttribute ("name", name);
    xml.setAttribute ("pluginVersion", "0.1.0");

    for (auto idPtr = presetParameterIds.begin(); idPtr != presetParameterIds.end() - 1; ++idPtr)
    {
        const juce::String id (*idPtr);
        if (auto* raw = state.getRawParameterValue (id))
        {
            auto* child = xml.createNewChildElement ("PARAM");
            child->setAttribute ("id", id);
            child->setAttribute ("value", (double) raw->load (std::memory_order_relaxed));
        }
    }

    const auto target = directory.getChildFile (legalName + presetExtension);
    juce::TemporaryFile temporary (target);
    if (! xml.writeTo (temporary.getFile()))
        return juce::Result::fail ("Could not write preset");
    if (! temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("Could not replace preset");
    return juce::Result::ok();
}

juce::Result PresetManager::deleteUserPreset (const PresetEntry& entry)
{
    jassert (juce::MessageManager::getInstance()->isThisTheMessageThread());
    if (entry.factory || entry.file == juce::File()
        || ! entry.file.isAChildOf (getUserPresetDirectory()))
        return juce::Result::fail ("Factory presets cannot be deleted");
    return entry.file.deleteFile() ? juce::Result::ok()
                                   : juce::Result::fail ("Could not delete preset");
}

} // namespace spora
