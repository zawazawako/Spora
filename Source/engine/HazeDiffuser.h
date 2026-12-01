#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <array>
#include <cmath>

namespace spora
{

// Wet-bus diffuser (PLAN §3.10; direction 0709_2 + its 2026-07-10 "改訂" note): a small
// modulated allpass network that smears the grain cloud's raw, grainy edges into a
// haze/ambience texture, without behaving like a full reverb. It sits right after
// GrainEngine::renderAdd (post wow/flutter) and before AgeChain in SporaEngine::process()
// - the revised signal order established once AgeChain already existed: grain synthesis
// -> HazeDiffuser -> AgeChain -> feed split -> panic fade -> mix.
//
// Topology (per channel): 4 Schroeder allpass stages in series (g = 0.6), delays
// 7.9 / 11.3 / 16.7 / 23.1 ms for L, each x1.07 for R (decorrelation). Stages 2 and 4
// (the 11.3 ms and 23.1 ms taps) are modulated +/-0.4 ms by a shared 0.13 Hz sine LFO;
// L and R sample that LFO 90 degrees apart for further decorrelation and to avoid
// metallic, static-sounding resonances. The two channels' outputs cross-feed into each
// other's input (Lout -> R, Rout -> L) through a 1-pole 3.5 kHz lowpass + tanh soft
// clip, gain fb = 0.55 + 0.33*haze (capped 0.88). The cross feedback is one sample
// delayed (built from the *previous* sample's stage outputs), so the network has no
// same-sample algebraic loop.
//
// A 20 ms lifecycle ramp makes automation clickless. Once a ramp to haze=0 completes,
// the network is cleared and fully bypassed (no buffer read/write); a later re-enable
// therefore cannot revive stale delayed material. All delay buffers are allocated in
// prepare(); this class is juce_audio_processors-free per PLAN §2.0.
class HazeDiffuser
{
public:
    void prepare (double sampleRate)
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
    void reset() noexcept
    {
        clearNetwork();
        needsClear = false;
        bypass = mSmoothed.getTargetValue() <= 0.0f;
    }

    void clearNetwork() noexcept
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
    void primeHaze (float haze01) noexcept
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
    void setHaze (float haze01) noexcept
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
    void processSample (float& wetL, float& wetR) noexcept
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

private:
    // Single Schroeder allpass delay line: y = -g*x + z^-D[x], buffer[w] = x + g*y.
    // Owns its own circular buffer (allocated in prepare()); no dynamic allocation
    // once prepared.
    struct AllpassStage
    {
        void prepare (int lengthSamples)
        {
            len = juce::jmax (1, lengthSamples);
            buffer.assign ((size_t) len, 0.0f);
            writeIdx = 0;
        }

        void reset() noexcept
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            writeIdx = 0;
        }

        // fixed integer-sample delay (unmodulated stages 1 and 3)
        float processFixed (float x, int delaySamples, float g) noexcept
        {
            int readIdx = writeIdx - delaySamples;
            while (readIdx < 0)    readIdx += len;
            while (readIdx >= len) readIdx -= len;

            const float delayed = buffer[(size_t) readIdx];
            const float y = -g * x + delayed;
            buffer[(size_t) writeIdx] = x + g * y;
            if (++writeIdx >= len) writeIdx = 0;
            return y;
        }

        // fractional, time-varying delay (modulated stages 2 and 4); linearly
        // interpolated read, per the direction ("変調遅延の読み出しは線形補間")
        float processModulated (float x, float delaySamplesFrac, float g) noexcept
        {
            double readPos = (double) writeIdx - (double) delaySamplesFrac;
            while (readPos < 0.0)           readPos += (double) len;
            while (readPos >= (double) len) readPos -= (double) len;

            const int i0 = (int) readPos;
            const float frac = (float) (readPos - (double) i0);
            const int i1 = i0 + 1 < len ? i0 + 1 : 0;
            const float a = buffer[(size_t) i0];
            const float delayed = a + frac * (buffer[(size_t) i1] - a);

            const float y = -g * x + delayed;
            buffer[(size_t) writeIdx] = x + g * y;
            if (++writeIdx >= len) writeIdx = 0;
            return y;
        }

        std::vector<float> buffer;
        int writeIdx = 0;
        int len = 1;
    };

    void computeCoeffs (float haze01) noexcept
    {
        const float haze = juce::jlimit (0.0f, 1.0f, haze01);
        fbTarget = haze > 0.0f
            ? juce::jmin (0.88f, 0.55f + 0.33f * haze)
            : 0.0f;
        mTarget = juce::jmin (1.0f, 1.4f * haze);
    }

    static constexpr float  kAllpassG      = 0.6f;
    static constexpr double kBaseDelayMs[4] = { 7.9, 11.3, 16.7, 23.1 };
    static constexpr double kRightScale    = 1.07;
    static constexpr double kLfoHz         = 0.13;
    static constexpr double kLfoDepthMs    = 0.4;
    static constexpr float  kLpfCutoffHz   = 3500.0f;

    double sr = 48000.0;
    bool   bypass = true;
    bool   needsClear = false;

    std::array<AllpassStage, 4> stageL, stageR;
    int baseDelaySamplesL[4] {};
    int baseDelaySamplesR[4] {};

    double lfoPhase = 0.0;
    double lfoPhaseInc = 0.0;
    float  lfoDepthSamples = 0.0f;

    float lpfCoeff = 0.0f;
    float lpfStateFromL = 0.0f, lpfStateFromR = 0.0f;   // cross-fb LPF, one state per direction
    float fbToL = 0.0f, fbToR = 0.0f;                   // one-sample-delayed cross feedback

    float fbTarget = 0.0f;
    float mTarget = 0.0f;
    juce::SmoothedValue<float> mSmoothed;   // output blend, 20 ms ramp
    juce::SmoothedValue<float> fbGainSmoothed;
};

} // namespace spora
