#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <charconv>
#include <cmath>

namespace spora
{
// Host persistence only: not called from processBlock or MIDI callbacks.
// Optional bool metadata supplements the unchanged APVTS schema.
inline juce::ValueTree copyHostParameterState (juce::AudioProcessorValueTreeState& apvts)
{
    auto state = apvts.copyState();
    // JUCE AudioParameterBool retains a host's fractional normalised value,
    // whereas APVTS serialises only the snapped boolean. Preserve both so host
    // state round-trips do not depend on the last automated value before restore.
    for (auto child : state)
        if (auto* p = dynamic_cast<juce::AudioParameterBool*> (
                apvts.getParameter (child.getProperty ("id").toString())))
        {
            const auto normalized = static_cast<juce::RangedAudioParameter*> (p)->getValue();
            child.setProperty ("hostNormalizedValue", normalized, nullptr);
            child.setProperty ("value", p->convertFrom0to1 (normalized), nullptr);
        }
    return state;
}

inline void restoreHostParameterState (juce::AudioProcessorValueTreeState& apvts,
                                       const juce::ValueTree& state)
{
    apvts.replaceState (state);
    for (auto child : state)
        if (auto* p = dynamic_cast<juce::AudioParameterBool*> (
                apvts.getParameter (child.getProperty ("id").toString())))
        {
            if (! child.hasProperty ("value")) continue;
            const auto canonical = p->convertTo0to1 ((float) child.getProperty ("value"));
            const auto stored = child.getProperty ("hostNormalizedValue", canonical).toString();
            const auto* first = stored.toRawUTF8();
            const auto* last = first + stored.getNumBytesAsUTF8();
            float raw = canonical;
            const auto parsed = std::from_chars (first, last, raw);
            const bool valid = parsed.ec == std::errc {} && parsed.ptr == last
                && std::isfinite (raw) && raw >= 0.0f && raw <= 1.0f
                && p->convertFrom0to1 (raw) == p->convertFrom0to1 (canonical);
            // Also explicitly restore old states: APVTS can skip setting
            // a bool when its snapped value has not changed.
            p->setValueNotifyingHost (valid ? raw : canonical);
        }
}
}
