#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace spora
{

struct PresetEntry
{
    juce::String name;
    bool factory = false;
    int factoryIndex = -1;
    juce::File file;
};

class PresetManager final
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& stateToUse);

    std::vector<PresetEntry> getPresets() const;
    juce::Result loadPreset (const PresetEntry&);
    juce::Result saveUserPreset (const juce::String& name);
    juce::Result deleteUserPreset (const PresetEntry&);

    static juce::File getUserPresetDirectory();
    uint64_t getRevision() const noexcept { return revision.load(); }

private:
    struct Value
    {
        juce::String id;
        float plain = 0.0f;
    };

    juce::Result applyValues (const std::vector<Value>&, bool fillMissingWithDefaults);
    std::vector<Value> readUserPreset (const juce::File&, juce::Result&) const;
    bool isFactoryName (const juce::String&) const;

    juce::AudioProcessorValueTreeState& state;
    std::atomic<uint64_t> revision { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetManager)
};

} // namespace spora
