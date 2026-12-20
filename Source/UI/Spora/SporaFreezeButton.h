#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora::ui
{
// A Freeze toggle with a small accent dot while it is holding, so an active
// layer is identifiable across a stage rather than only by the soft fill
// (design spec sections 15 and 23). The dot is product state feedback, so it
// lives here instead of in the shared LookAndFeel, and it never animates.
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
