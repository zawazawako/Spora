#include "SporaDecoration.h"

namespace spora::ui
{
namespace
{
    struct Scatter
    {
        float centreX, centreY;   // ウィンドウ幅・高さに対する 0..1 の割合
        float spreadX, spreadY;
        float minRadius, maxRadius;
        int count;
    };

    // 数値やラベルの背後に重ならないよう、四隅と端だけに配置する
    constexpr Scatter scatters[] = {
        { 0.90f, 0.055f, 0.150f, 0.075f, 1.2f, 4.6f, 18 },  // ヘッダー右上
        { 0.055f, 0.905f, 0.130f, 0.100f, 1.2f, 5.2f, 14 }, // 左下隅
        { 0.985f, 0.660f, 0.070f, 0.180f, 1.0f, 3.4f, 14 }  // 右端
    };

    struct Disc
    {
        float x, y, radius, alpha;   // radius はウィンドウ幅に対する割合
    };

    constexpr Disc discPattern[] = {
        {  0.968f, 0.040f, 0.100f, 0.95f },
        {  0.930f, 0.170f, 0.042f, 0.72f },
        { -0.030f, 0.805f, 0.110f, 0.88f },
        {  0.095f, 0.960f, 0.048f, 0.62f },
        {  1.012f, 0.560f, 0.080f, 0.78f },
        {  0.792f, 0.015f, 0.028f, 0.58f }
    };
}

// 固定シードからウィンドウサイズに応じた点群と円の座標を計算する
void SporaDecoration::rebuild (juce::Rectangle<float> bounds)
{
    built = false;

    const auto w = bounds.getWidth();
    const auto h = bounds.getHeight();

    if (w < 10.0f || h < 10.0f)
        return;

    juce::Random random (0x59B0A5);
    size_t index = 0;

    for (const auto& scatter : scatters)
    {
        for (int i = 0; i < scatter.count && index < dots.size(); ++i, ++index)
        {
            const auto offsetX = (random.nextFloat() * 2.0f - 1.0f);
            const auto offsetY = (random.nextFloat() * 2.0f - 1.0f);
            const auto radius = juce::jmap (random.nextFloat(), scatter.minRadius, scatter.maxRadius);

            const juce::Point<float> centre {
                bounds.getX() + (scatter.centreX + offsetX * scatter.spreadX) * w,
                bounds.getY() + (scatter.centreY + offsetY * scatter.spreadY) * h
            };

            // 群れの中心から離れるほど薄くする
            const auto distance = juce::jmin (1.0f, std::sqrt (offsetX * offsetX + offsetY * offsetY));

            dots[index] = { juce::Rectangle<float> { radius * 2.0f, radius * 2.0f }.withCentre (centre),
                            juce::jmap (distance, 0.40f, 0.16f) };
        }
    }

    for (size_t i = 0; i < discs.size(); ++i)
    {
        const auto& disc = discPattern[i];
        const auto diameter = disc.radius * w * 2.0f;
        discs[i] = { juce::Rectangle<float> { diameter, diameter }
                         .withCentre ({ bounds.getX() + disc.x * w, bounds.getY() + disc.y * h }),
                     disc.alpha };
    }

    built = true;
}

// 計算済みの円と点群を背景へ描画する
void SporaDecoration::paint (juce::Graphics& g) const
{
    if (! built)
        return;

    const auto& c = electronica::palette();

    for (const auto& disc : discs)
    {
        g.setColour (c.accentSoft.withAlpha (disc.alpha));
        g.fillEllipse (disc.bounds);
    }

    for (const auto& dot : dots)
    {
        g.setColour (c.accent.withAlpha (dot.alpha));
        g.fillEllipse (dot.bounds);
    }
}

} // namespace spora::ui
