#pragma once

#include <array>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora::ui
{
// 製品ロゴ横のマーク。1 つの粒が右へ小さく拡散するグラニュラーのモチーフを描く
class SporaGlyph final : public juce::Component
{
public:
    SporaGlyph() { setInterceptsMouseClicks (false, false); }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Particle
    {
        float x;       // 横方向の 0..1 位置
        float y;       // 縦方向の 0..1 位置
        float radius;  // 高さに対する半径の割合
        float alpha;
    };

    static constexpr int particleCount = 9;

    // 左端の大きい粒から右へ行くほど小さく薄く配置する
    static const std::array<Particle, particleCount> pattern;

    std::array<juce::Rectangle<float>, particleCount> resolved;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SporaGlyph)
};
} // namespace spora::ui
