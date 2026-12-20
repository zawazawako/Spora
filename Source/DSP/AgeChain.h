#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace spora
{

// Age chain (PLAN §3.5, direction 0710_1 §1 revision + direction 0710_2 §3): hiss
// noise injected first -> 1-pole LPF -> SRR (fractional-hold sample-rate reduction)
// -> tanh saturation, applied to the wet L/R signal. Injecting the hiss before the
// LPF means it darkens along with the rest of the signal as age rises (tape-like),
// instead of floating above the darkened material as bright white noise. A
// wet-signal envelope follower ducks the hiss to silence when there is no material
// to feed it. Wow and flutter are *not* implemented here: they are a shared
// read-position offset owned by SporaEngine and fed into GrainEngine::renderAdd
// directly (direction 0709_3 §2, direction 0710_2 §3.2), so every grain reads from
// the same wobbling/fluttering tap. The hiss's injection point, level, and ducking
// are unchanged by direction 0710_2.
//
// No dynamic allocation anywhere (only scalar state); safe to construct as a plain
// member of SporaEngine. juce_audio_processors-free per PLAN §2.0.
class AgeChain
{
public:
    void prepare (double sampleRate) noexcept;

    void reset() noexcept;

    void primeAge (float age01) noexcept;

    void setAge (float age01) noexcept;

    void processSample (float& l, float& r, juce::Random& rng) noexcept;

private:
    void computeTargets (float age01, float& lpf, float& drive, float& hiss,
                         float& hold, float& mix) const noexcept;

    double sr = 48000.0;
    bool   bypass = true;

    juce::SmoothedValue<float> lpfCoeffSm, driveGainSm, hissAmpSm;
    juce::SmoothedValue<float> srrHoldFactorSm, wetMixSm;

    float lpfStateL = 0.0f, lpfStateR = 0.0f;

    // ducking envelope (direction 0710_1 §1): coefficients are sample-rate-only,
    // computed once in prepare(); state and per-sample scale computed in processSample()
    float attackCoeff = 0.0f, releaseCoeff = 0.0f;
    float env = 0.0f;

    // SRR (fractional-hold sample-rate reduction, direction 0710_2 §3.3): recomputed
    // once per block from age in setAge(); phase/hold state advanced per sample.
    float srrPhase = 0.0f;
    float srrHoldL = 0.0f, srrHoldR = 0.0f;
};

} // namespace spora
