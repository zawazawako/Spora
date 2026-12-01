#pragma once

#include <array>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora::ui
{
// Faint product decoration for Spora: scattered points and a few very soft
// discs, drawn behind the panels. Stolon uses continuous curves for the same
// job; Spora's motif is discrete, so the two products stay apart even in
// grayscale (design spec sections 9 and 20).
//
// Not a Component and not interactive. Positions are resolved from a fixed seed
// when the window size changes, never in paint(), and nothing here animates.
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

    // Three scatters of small points plus a handful of large soft discs that
    // run off the edges of the window.
    static constexpr int dotCount = 46;
    static constexpr int discCount = 6;

    std::array<Dot, dotCount> dots {};
    std::array<Dot, discCount> discs {};
    bool built = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SporaDecoration)
};
} // namespace spora::ui
