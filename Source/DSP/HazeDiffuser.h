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
    void prepare (double sampleRate);

    void reset() noexcept;

    void clearNetwork() noexcept;

    void primeHaze (float haze01) noexcept;

    void setHaze (float haze01) noexcept;

    void processSample (float& wetL, float& wetR) noexcept;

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

    void computeCoeffs (float haze01) noexcept;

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
