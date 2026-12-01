#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "engine/SporaEngine.h"

namespace spora
{

// Builds the APVTS layout from the engine's descriptors so the two can never drift.
inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    int count = 0;
    const ParamDesc* descs = SporaEngine::getParamDescs (count);

    for (int i = 0; i < count; ++i)
    {
        const auto& d = descs[i];
        const juce::ParameterID pid { d.id, 1 };

        switch (d.type)
        {
            case ParamDesc::Type::Float:
                layout.add (std::make_unique<juce::AudioParameterFloat> (
                    pid, d.name, juce::NormalisableRange<float> (d.min, d.max), d.def));
                break;

            case ParamDesc::Type::Choice:
            {
                juce::StringArray items;
                for (int c = 0; c < d.numChoices; ++c)
                    items.add (d.choices[c]);
                layout.add (std::make_unique<juce::AudioParameterChoice> (
                    pid, d.name, items, d.defaultIndex));
                break;
            }

            case ParamDesc::Type::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (pid, d.name, d.defaultOn));
                break;
        }
    }

    return layout;
}

// Plain APVTS value -> normalized 0..1 for SporaEngine::setParameter().
inline float normalizeForEngine (const ParamDesc& d, float plain)
{
    switch (d.type)
    {
        case ParamDesc::Type::Float:
            return (plain - d.min) / (d.max - d.min);
        case ParamDesc::Type::Choice:
            return d.numChoices > 1 ? plain / (float) (d.numChoices - 1) : 0.0f;
        case ParamDesc::Type::Bool:
            return plain;
    }
    return 0.0f;
}

} // namespace spora
