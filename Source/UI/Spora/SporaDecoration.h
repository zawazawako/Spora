#pragma once

#include <array>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora::ui
{
// Spora の背景装飾。パネル背後に淡い点群と柔らかな円を描く。
// リサイズ時に固定シードで座標を確定し、paint() では描画だけを行う
class SporaDecoration
{
public:
    SporaDecoration() = default;

    void rebuild (juce::Rectangle<float> bounds);
    void paint (juce::Graphics&) const;

private:
    struct Dot
    {
        juce::Rectangle<float> bounds;
        float alpha;
    };

    static constexpr int dotCount = 46;
    static constexpr int discCount = 6;

    std::array<Dot, dotCount> dots {};
    std::array<Dot, discCount> discs {};
    bool built = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SporaDecoration)
};
} // namespace spora::ui
