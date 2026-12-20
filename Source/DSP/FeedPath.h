#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace spora
{

// Lightweight Age insert inside the feedback loop (PLAN §3.6, S5). It deliberately
// omits hiss, wow/flutter, SRR and heavy saturation: each recirculation only becomes
// a little darker and quieter, so generations decay without duplicating AgeChain.
class FeedPath
{
public:
    void prepare (double sampleRate, float initialAge) noexcept
    {
        sr = sampleRate;
        cutoffCoeffSm.reset (sr, 0.020);
        lossSm.reset (sr, 0.020);
        mixSm.reset (sr, 0.020);
        primeAge (initialAge);
        reset();
    }

    void reset() noexcept
    {
        lpfState = 0.0f;
        bypassed = mixSm.getTargetValue() <= 0.0f;
    }

    void setAge (float age01) noexcept
    {
        float coeff = 0.0f, loss = 1.0f, mix = 0.0f;
        computeTargets (age01, coeff, loss, mix);
        cutoffCoeffSm.setTargetValue (coeff);
        lossSm.setTargetValue (loss);
        mixSm.setTargetValue (mix);
        if (mix > 0.0f)
            bypassed = false;
    }

    float processInsert (float x) noexcept
    {
        if (bypassed)
            return x;

        const float coeff = cutoffCoeffSm.getNextValue();
        const float loss = lossSm.getNextValue();
        const float mix = mixSm.getNextValue();
        lpfState = x + coeff * (lpfState - x);
        const float y = x + (lpfState * loss - x) * mix;

        if (mixSm.getTargetValue() <= 0.0f && ! mixSm.isSmoothing())
        {
            lpfState = 0.0f;
            bypassed = true;
        }
        return y;
    }

private:
    void primeAge (float age01) noexcept
    {
        float coeff = 0.0f, loss = 1.0f, mix = 0.0f;
        computeTargets (age01, coeff, loss, mix);
        cutoffCoeffSm.setCurrentAndTargetValue (coeff);
        lossSm.setCurrentAndTargetValue (loss);
        mixSm.setCurrentAndTargetValue (mix);
        bypassed = mix <= 0.0f;
    }

    void computeTargets (float age01, float& coeff, float& loss,
                         float& mix) const noexcept
    {
        const float age = juce::jlimit (0.0f, 1.0f, age01);
        const float cutoff = 18000.0f
            * std::pow (3500.0f / 18000.0f, age);
        coeff = std::exp (-2.0f * juce::MathConstants<float>::pi
                          * cutoff / (float) sr);
        loss = 1.0f - 0.12f * age;
        mix = age;
    }

    double sr = 48000.0;
    bool bypassed = true;
    float lpfState = 0.0f;
    juce::SmoothedValue<float> cutoffCoeffSm, lossSm, mixSm;
};

} // namespace spora
