#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora::ui
{
// ON 状態のときに左端へアクセントの丸印を描く Freeze 専用トグルボタン
class SporaFreezeButton final : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;

    void paint (juce::Graphics& g) override
    {
        juce::TextButton::paint (g);

        if (! getToggleState())
            return;

        constexpr float diameter = 7.0f;
        const auto dot = juce::Rectangle<float> { diameter, diameter }
                             .withCentre ({ static_cast<float> (getHeight()) * 0.5f,
                                            static_cast<float> (getHeight()) * 0.5f });

        g.setColour (electronica::palette().accentStrong);
        g.fillEllipse (dot);
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SporaFreezeButton)
};
} // namespace spora::ui
