#include "SporaGlyph.h"

namespace spora::ui
{
const std::array<SporaGlyph::Particle, SporaGlyph::particleCount> SporaGlyph::pattern { {
    { 0.175f, 0.50f, 0.290f, 0.95f },  // 起点となる粒
    { 0.400f, 0.25f, 0.130f, 0.72f },
    { 0.455f, 0.72f, 0.100f, 0.62f },
    { 0.585f, 0.44f, 0.105f, 0.52f },
    { 0.63f, 0.81f, 0.070f, 0.40f },
    { 0.73f, 0.19f, 0.075f, 0.38f },
    { 0.83f, 0.57f, 0.060f, 0.30f },
    { 0.91f, 0.31f, 0.045f, 0.24f },
    { 0.97f, 0.73f, 0.035f, 0.18f }
} };

// 現在の領域に合わせて各粒の描画矩形を計算する
void SporaGlyph::resized()
{
    const auto bounds = getLocalBounds().toFloat();
    const auto w = bounds.getWidth();
    const auto h = bounds.getHeight();

    for (size_t i = 0; i < pattern.size(); ++i)
    {
        const auto& p = pattern[i];
        const auto diameter = p.radius * h * 2.0f;
        resolved[i] = juce::Rectangle<float> { diameter, diameter }
                          .withCentre ({ bounds.getX() + p.x * w, bounds.getY() + p.y * h });
    }
}

// 計算済みの粒群をアクセントカラーで描画する
void SporaGlyph::paint (juce::Graphics& g)
{
    const auto accent = electronica::palette().accent;

    for (size_t i = 0; i < resolved.size(); ++i)
    {
        g.setColour (accent.withAlpha (pattern[i].alpha));
        g.fillEllipse (resolved[i]);
    }
}

} // namespace spora::ui
