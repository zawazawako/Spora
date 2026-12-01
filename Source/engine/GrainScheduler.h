#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace spora
{

// Clock-driven emission control (PLAN §3.2 / §3.3, direction 0709_3 §1).
// Grain length is clock-relative so that sustain density never collapses.
//
// Emission is distributed in time: instead of firing E(blur) grains at once every
// period T, one grain fires every T/E, jittered. At blur = 0, E = 1 so the fire
// interval degenerates back to T (the original rhythmic behaviour is preserved
// exactly). Coverage/density D = E*k is unchanged in value, only in how it is spread
// across time.
class GrainScheduler
{
public:
    void prepare (double sampleRate);
    void reset();

    void setClock (float clock01);   // T = 2000ms * (62.5/2000)^clock
    void setBlur (float blur01);

    // External period override for BPM sync (PLAN §3.2, direction 0710_3 §2).
    // periodMsOrZero > 0 replaces the clock knob's log-mapped T; 0 = Free (revert to
    // the clock01 mapping). blur's k/E/spray/jitter continue to act on this T exactly
    // as in Free mode.
    void setSyncPeriodMs (double periodMsOrZero) noexcept;

    // Bipolar clock randomizer (PLAN §3.2, direction 0710_3 §3), applied once per
    // fire inside tick(), after the existing jitter. v = 0 leaves tick() unchanged.
    void setClockRand (float v) noexcept { clockRand = v; }

    // Advance one sample. Returns 1 when a grain should be launched now, 0 otherwise
    // (direction 0709_3 §1: always exactly one grain per launch; E's fractional part
    // is absorbed into the T/E interval, not into a probabilistic extra grain).
    int tick (juce::Random& rng) noexcept;

    double periodSamples() const noexcept        { return period; }
    double grainLengthSamples() const noexcept   { return grainLen; }
    double spraySamples() const noexcept         { return spray; }
    float  expectedPerFire() const noexcept      { return expected; }   // E: grains launched per period T

    // sustained overlap density (grains audible at once) used for level compensation.
    // D = E * k, where k = grainLen/period (direction 0709_3 §1).
    float sustainedDensity() const noexcept
    {
        return juce::jmax (1.0f, expected * (float) (grainLen / period));
    }

    juce::int64 fireEventCount() const noexcept  { return fireEvents; }   // now counts individual grain launches

    // observation hook: coefficient of variation of the realised fire intervals
    double fireIntervalCV() const noexcept
    {
        if (intervalCount < 2)
            return 0.0;
        const double n = (double) intervalCount;
        const double mean = intervalSum / n;
        const double var = juce::jmax (0.0, intervalSumSq / n - mean * mean);
        return mean > 0.0 ? std::sqrt (var) / mean : 0.0;
    }

private:
    void recompute() noexcept;

    // piecewise-linear through anchors at blur = 0 / 0.5 / 1 (PLAN §3.3)
    static float map3 (float t, float a, float b, float c) noexcept
    {
        return t <= 0.5f ? a + (b - a) * (t * 2.0f)
                         : b + (c - b) * ((t - 0.5f) * 2.0f);
    }

    double sr = 48000.0;
    float clock = 0.5f, blur = 0.4f;

    double syncPeriodMs = 0.0;   // >0 = Sync mode override (direction 0710_3 §2); 0 = Free
    float  clockRand = 0.0f;     // bipolar clock randomizer (direction 0710_3 §3)

    double period = 1.0;      // samples; T, the density clock period (drives grainLen/spray)
    double grainLen = 1.0;    // samples; k(blur) * period, clamped to 30..800 ms
    double spray = 0.0;       // samples of start-position randomization depth
    float expected = 1.0f;    // E: grains launched per period T
    float jitter = 0.05f;     // fire-interval jitter depth (PLAN §3.2)
    double fireInterval = 1.0; // samples between individual grain launches = T/E

    double countdown = 0.0;
    juce::int64 fireEvents = 0;

    double intervalSum = 0.0, intervalSumSq = 0.0;
    juce::int64 intervalCount = 0;
};

} // namespace spora
