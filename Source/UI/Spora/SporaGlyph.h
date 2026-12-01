#pragma once

#include <array>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora::ui
{
// Product mark for Spora: one grain breaking into smaller ones that scatter to
// the right - granular processing, not a waveform icon (design spec section 8).
// Where Stolon's mark is continuous lines, this one is discrete points, and the
// contrast survives in grayscale. Fixed geometry, resolved only on resize.
class SporaGlyph final : public juce::Component
{
public:
    SporaGlyph() { setInterceptsMouseClicks (false, false); }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Particle
    {
        float x;       // 0..1 across the glyph
        float y;       // 0..1 down the glyph
        float radius;  // fraction of the glyph height
        float alpha;
    };

    static constexpr int particleCount = 9;

    // The source grain sits left and opaque; every later particle is smaller and
    // fainter, so the eye reads a direction of travel rather than a pattern.
    static const std::array<Particle, particleCount> pattern;

    std::array<juce::Rectangle<float>, particleCount> resolved;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SporaGlyph)
};
} // namespace spora::ui
