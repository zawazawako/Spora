#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <charconv>
#include <cmath>
#include "DSP/SporaEngine.h"

namespace spora
{

// エンジンのパラメータ定義から APVTS のレイアウトを作る。定義が 1 か所なので食い違わない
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

// APVTS の値を、SporaEngine::setParameter() に渡す 0..1 の値にする
inline float normalizeForEngine (const ParamDesc& d, float plain)
{
    switch (d.type)
    {
        case ParamDesc::Type::Float:
            return (plain - d.min) / (d.max - d.min);
        case ParamDesc::Type::Choice:
            return d.numChoices > 1 ? plain / static_cast<float> (d.numChoices - 1) : 0.0f;
        case ParamDesc::Type::Bool:
            return plain;
    }
    return 0.0f;
}

// ホストに保存する状態を作る。processBlock や MIDI のコールバックからは呼ばない。
// JUCE の AudioParameterBool はホストが書いた 0..1 の端数の値を持つが、APVTS は
// 丸めた true/false しか保存しない。復元の結果が直前のオートメーションの値に
// 左右されないよう、両方を保存する
inline juce::ValueTree copyHostParameterState (juce::AudioProcessorValueTreeState& apvts)
{
    auto state = apvts.copyState();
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

// ホストに保存した状態を戻す。端数の値が壊れていたら、丸めた値を使う
inline void restoreHostParameterState (juce::AudioProcessorValueTreeState& apvts,
                                       const juce::ValueTree& state)
{
    apvts.replaceState (state);
    for (auto child : state)
        if (auto* p = dynamic_cast<juce::AudioParameterBool*> (
                apvts.getParameter (child.getProperty ("id").toString())))
        {
            if (! child.hasProperty ("value")) continue;
            const auto canonical = p->convertTo0to1 (static_cast<float> (child.getProperty ("value")));
            const auto stored = child.getProperty ("hostNormalizedValue", canonical).toString();
            const auto* first = stored.toRawUTF8();
            const auto* last = first + stored.getNumBytesAsUTF8();
            float raw = canonical;
            const auto parsed = std::from_chars (first, last, raw);
            const bool valid = parsed.ec == std::errc {} && parsed.ptr == last
                && std::isfinite (raw) && raw >= 0.0f && raw <= 1.0f
                && p->convertFrom0to1 (raw) == p->convertFrom0to1 (canonical);
            // APVTS は丸めた値が変わらないと bool を書き戻さないことがあるので、
            // 古い状態でも明示的に戻す
            p->setValueNotifyingHost (valid ? raw : canonical);
        }
}

} // namespace spora
