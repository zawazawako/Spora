#include "HazeDiffuser.h"

namespace spora
{

void HazeDiffuser::prepare (double sampleRate)
{
    sr = sampleRate;

    // Headroom (ms) added on top of the (possibly modulated) delay so the
    // interpolated read never runs into the write pointer. Generous on purpose -
    // these buffers are small (tens of KB even at 96 kHz), so there is no reason to
    // size them tightly.
    constexpr double marginMs = 2.0;

    for (int stage = 0; stage < 4; ++stage)
    {
        const bool modulated = (stage == 1 || stage == 3);
        const double modMarginMs = modulated ? kLfoDepthMs : 0.0;

        const double msL = kBaseDelayMs[(size_t) stage];
        const double msR = kBaseDelayMs[(size_t) stage] * kRightScale;

        baseDelaySamplesL[stage] = (int) std::lround (msL / 1000.0 * sr);
        baseDelaySamplesR[stage] = (int) std::lround (msR / 1000.0 * sr);

        const int lenL = (int) std::lround ((msL + modMarginMs + marginMs) / 1000.0 * sr) + 4;
        const int lenR = (int) std::lround ((msR + modMarginMs + marginMs) / 1000.0 * sr) + 4;

        stageL[(size_t) stage].prepare (juce::jmax (8, lenL));
        stageR[(size_t) stage].prepare (juce::jmax (8, lenR));
    }

    lfoPhaseInc = juce::MathConstants<double>::twoPi * kLfoHz / sr;
    lfoDepthSamples = (float) (kLfoDepthMs / 1000.0 * sr);

    lpfCoeff = std::exp (-2.0f * juce::MathConstants<float>::pi * kLpfCutoffHz / (float) sr);

    mSmoothed.reset (sr, 0.020);
    fbGainSmoothed.reset (sr, 0.020);

    reset();
}

// Clears every delay line, the cross-feedback/LPF state, and the LFO phase. Called
// from SporaEngine::reset() and once the panic wet-fade completes, at the same
// point grains.killAll()/ageChain.reset() run (direction 0709_2's revision note).
// Parameter targets are preserved; only delayed audio state is cleared.
void HazeDiffuser::reset() noexcept
{
    clearNetwork();
    needsClear = false;
    bypass = mSmoothed.getTargetValue() <= 0.0f;
}

void HazeDiffuser::clearNetwork() noexcept
{
    for (auto& s : stageL) s.reset();
    for (auto& s : stageR) s.reset();

    lfoPhase = 0.0;
    lpfStateFromL = lpfStateFromR = 0.0f;
    fbToL = fbToR = 0.0f;
}

// Sets fb/m from the current haze value immediately, with no 20 ms ramp. Used once
// from SporaEngine::prepare() (mirrors inputGainSm/mixSm's setCurrentAndTargetValue
// there) so the diffuser does not fade itself in at plugin load / sample-rate change.
void HazeDiffuser::primeHaze (float haze01) noexcept
{
    computeCoeffs (haze01);
    mSmoothed.setCurrentAndTargetValue (mTarget);
    fbGainSmoothed.setCurrentAndTargetValue (fbTarget);
    needsClear = false;
    bypass = mTarget <= 0.0f;
}

// Recomputes fb and mix targets from haze. Both ramp over 20 ms. Must be called
// once per block - mirrors
// AgeChain::setAge()'s per-block-only coefficient recompute rule (PLAN §3.5: no
// extra pow()/exp() in the per-sample path).
void HazeDiffuser::setHaze (float haze01) noexcept
{
    // The fade can finish at any sample. Defer the small buffer clear to this
    // block-rate entry point rather than doing a multi-buffer fill in the sample
    // loop. It still happens before a possible re-enable.
    if (needsClear)
    {
        clearNetwork();
        needsClear = false;
    }
    computeCoeffs (haze01);
    mSmoothed.setTargetValue (mTarget);
    fbGainSmoothed.setTargetValue (fbTarget);
    if (mTarget > 0.0f)
        bypass = false;
}

// Processes one L/R sample pair in place. A zero target keeps processing only
// until the fade-out reaches zero, then clears and enters hard bypass.
void HazeDiffuser::processSample (float& wetL, float& wetR) noexcept
{
    if (bypass)
        return;

    const float m = mSmoothed.getNextValue();
    const float fbGain = fbGainSmoothed.getNextValue();

    const float lfoL = lfoDepthSamples * (float) std::sin (lfoPhase);
    const float lfoR = lfoDepthSamples * (float) std::sin (lfoPhase + juce::MathConstants<double>::halfPi);
    lfoPhase += lfoPhaseInc;
    if (lfoPhase >= juce::MathConstants<double>::twoPi)
        lfoPhase -= juce::MathConstants<double>::twoPi;

    // network input = incoming wet + one-sample-delayed cross feedback
    const float inL = wetL + fbToL;
    const float inR = wetR + fbToR;

    float xL = stageL[0].processFixed (inL, baseDelaySamplesL[0], kAllpassG);
    xL = stageL[1].processModulated (xL, (float) baseDelaySamplesL[1] + lfoL, kAllpassG);
    xL = stageL[2].processFixed (xL, baseDelaySamplesL[2], kAllpassG);
    xL = stageL[3].processModulated (xL, (float) baseDelaySamplesL[3] + lfoL, kAllpassG);

    float xR = stageR[0].processFixed (inR, baseDelaySamplesR[0], kAllpassG);
    xR = stageR[1].processModulated (xR, (float) baseDelaySamplesR[1] + lfoR, kAllpassG);
    xR = stageR[2].processFixed (xR, baseDelaySamplesR[2], kAllpassG);
    xR = stageR[3].processModulated (xR, (float) baseDelaySamplesR[3] + lfoR, kAllpassG);

    // cross feedback: Lout -> LPF -> tanh -> gain -> feeds R next sample, and
    // symmetrically Rout -> ... -> feeds L next sample (PLAN §3.10)
    lpfStateFromL = xL + lpfCoeff * (lpfStateFromL - xL);
    lpfStateFromR = xR + lpfCoeff * (lpfStateFromR - xR);
    fbToR = std::tanh (lpfStateFromL) * fbGain;
    fbToL = std::tanh (lpfStateFromR) * fbGain;

    wetL = wetL * (1.0f - m) + xL * m;
    wetR = wetR * (1.0f - m) + xR * m;

    if (mSmoothed.getTargetValue() <= 0.0f && ! mSmoothed.isSmoothing())
    {
        needsClear = true;
        bypass = true;
    }
}

void HazeDiffuser::computeCoeffs (float haze01) noexcept
{
    const float haze = juce::jlimit (0.0f, 1.0f, haze01);
    fbTarget = haze > 0.0f
        ? juce::jmin (0.88f, 0.55f + 0.33f * haze)
        : 0.0f;
    mTarget = juce::jmin (1.0f, 1.4f * haze);
}

} // namespace spora
