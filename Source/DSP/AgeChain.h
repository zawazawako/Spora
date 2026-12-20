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
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;

        // Ducking envelope attack/release coefficients depend only on sample rate
        // (not on age), so they are computed once here rather than every block in
        // setAge() (direction 0710_1 §1: no extra exp()/pow() in the per-block path).
        attackCoeff  = 1.0f - std::exp (-1.0f / (0.010f * (float) sr));   // 10 ms attack
        releaseCoeff = 1.0f - std::exp (-1.0f / (0.300f * (float) sr));  // 300 ms release

        lpfCoeffSm.reset (sr, 0.020);
        driveGainSm.reset (sr, 0.020);
        hissAmpSm.reset (sr, 0.020);
        srrHoldFactorSm.reset (sr, 0.020);
        wetMixSm.reset (sr, 0.020);

        reset();
    }

    // Clears the LPF memory, the ducking envelope, and the SRR hold state (no DC
    // state lives in this class; the feed-path DC blocker is owned by SporaEngine).
    // Called from SporaEngine::reset() and once the panic fade completes
    // (direction 0709_3 §2; SRR hold state added by direction 0710_2 §3.3).
    void reset() noexcept
    {
        lpfStateL = lpfStateR = 0.0f;
        env = 0.0f;
        srrPhase = 0.0f;
        srrHoldL = srrHoldR = 0.0f;
        bypass = wetMixSm.getTargetValue() <= 0.0f;
    }

    // Initializes all coefficients without a load-time ramp.
    void primeAge (float age01) noexcept
    {
        float lpf = 0.0f, drive = 1.0f, hiss = 0.0f, hold = 1.0f, mix = 0.0f;
        computeTargets (age01, lpf, drive, hiss, hold, mix);
        lpfCoeffSm.setCurrentAndTargetValue (lpf);
        driveGainSm.setCurrentAndTargetValue (drive);
        hissAmpSm.setCurrentAndTargetValue (hiss);
        srrHoldFactorSm.setCurrentAndTargetValue (hold);
        wetMixSm.setCurrentAndTargetValue (mix);
        bypass = mix <= 0.0f;
    }

    // Recomputes block-rate targets from the age parameter (0..1). pow/exp remain
    // outside the audio inner loop; the resulting coefficients ramp over 20 ms.
    void setAge (float age01) noexcept
    {
        float lpf = 0.0f, drive = 1.0f, hiss = 0.0f, hold = 1.0f, mix = 0.0f;
        computeTargets (age01, lpf, drive, hiss, hold, mix);
        lpfCoeffSm.setTargetValue (lpf);
        driveGainSm.setTargetValue (drive);
        hissAmpSm.setTargetValue (hiss);
        srrHoldFactorSm.setTargetValue (hold);
        wetMixSm.setTargetValue (mix);
        if (mix > 0.0f)
            bypass = false;
    }

    // Processes one L/R sample pair in place. rng must be the engine-owned,
    // audio-thread-only generator (PLAN §3.2).
    void processSample (float& l, float& r, juce::Random& rng) noexcept
    {
        if (bypass)
            return;

        const float dryL = l, dryR = r;
        const float lpfCoeff = lpfCoeffSm.getNextValue();
        const float driveGain = driveGainSm.getNextValue();
        const float invDriveGain = 1.0f / juce::jmax (driveGain, 1.0e-6f);
        const float hissAmp = hissAmpSm.getNextValue();
        const float srrHoldFactor = srrHoldFactorSm.getNextValue();
        const float wetMix = wetMixSm.getNextValue();

        // (1) 1-pole LPF, cutoff swept 20 kHz -> 2.8 kHz (log) with age (PLAN §3.5.1;
        // floor raised from 1.2 kHz by direction 0710_2 §3.1 so the macro reads less
        // like "just a lowpass" and leaves room for the saturation/flutter/SRR layers
        // to carry more of Age's character).
        // Ducking envelope, tracked from the pre-hiss wet input (direction 0710_1 §1):
        // asymmetric one-pole, fast attack / slow release, so hiss appears with the
        // material and lingers slightly rather than chattering.
        const float inAbs = std::abs (0.5f * (l + r));
        const float coeff = inAbs > env ? attackCoeff : releaseCoeff;
        env += coeff * (inAbs - env);
        const float hissScale = juce::jlimit (0.0f, 1.0f, env * 8.0f);

        // (1) hiss, independent L/R, injected before the LPF so it darkens with age
        // instead of sitting above it (direction 0710_1 §1)
        float wl = l + hissAmp * hissScale * (rng.nextFloat() * 2.0f - 1.0f);
        float wr = r + hissAmp * hissScale * (rng.nextFloat() * 2.0f - 1.0f);

        // (2) 1-pole LPF: y = x_in + coeff * (y_prev - x_in)
        lpfStateL = wl + lpfCoeff * (lpfStateL - wl);
        lpfStateR = wr + lpfCoeff * (lpfStateR - wr);

        // (3) SRR: fractional-hold sample-rate reduction, after the LPF and before
        // saturation (PLAN §3.5.3, direction 0710_2 §3.3). L/R share one phase
        // accumulator so both channels latch on the same sample (no L/R decorrelation).
        srrPhase += 1.0f;
        if (srrPhase >= srrHoldFactor)
        {
            srrPhase -= srrHoldFactor;
            srrHoldL = lpfStateL;
            srrHoldR = lpfStateR;
        }

        // (4) tanh saturation with small-signal unity compensation
        const float processedL = std::tanh (srrHoldL * driveGain) * invDriveGain;
        const float processedR = std::tanh (srrHoldR * driveGain) * invDriveGain;
        l = dryL + (processedL - dryL) * wetMix;
        r = dryR + (processedR - dryR) * wetMix;

        if (wetMixSm.getTargetValue() <= 0.0f && ! wetMixSm.isSmoothing())
        {
            lpfStateL = lpfStateR = 0.0f;
            env = 0.0f;
            srrPhase = 0.0f;
            srrHoldL = srrHoldR = 0.0f;
            bypass = true;
        }
    }

private:
    void computeTargets (float age01, float& lpf, float& drive, float& hiss,
                         float& hold, float& mix) const noexcept
    {
        const float age = juce::jlimit (0.0f, 1.0f, age01);
        const float cutoffHz = 20000.0f
            * std::pow (2800.0f / 20000.0f, age);
        lpf = std::exp (-2.0f * juce::MathConstants<float>::pi
                        * cutoffHz / (float) sr);
        const float driveDb = 18.0f * std::pow (age, 0.8f);
        drive = juce::Decibels::decibelsToGain (driveDb);
        hiss = juce::Decibels::decibelsToGain (-54.0f)
            * std::pow (age, 1.5f);
        hold = 1.0f + age * age * 3.0f;
        mix = age < 0.01f ? 0.0f : 1.0f;
    }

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
