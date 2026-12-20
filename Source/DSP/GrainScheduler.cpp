#include "GrainScheduler.h"
#include <cmath>

namespace spora
{

void GrainScheduler::prepare (double sampleRate)
{
    sr = sampleRate;
    recompute();
    reset();
}

void GrainScheduler::reset()
{
    countdown = 0.0;   // fire on the first tick so wet appears immediately
    fireEvents = 0;
    intervalSum = intervalSumSq = 0.0;
    intervalCount = 0;
}

void GrainScheduler::setClock (float clock01)
{
    if (clock == clock01)
        return;
    clock = clock01;
    recompute();
}

void GrainScheduler::setBlur (float blur01)
{
    if (blur == blur01)
        return;
    blur = blur01;
    recompute();
}

void GrainScheduler::setSyncPeriodMs (double periodMsOrZero) noexcept
{
    if (syncPeriodMs == periodMsOrZero)
        return;
    syncPeriodMs = periodMsOrZero;
    recompute();
}

void GrainScheduler::recompute() noexcept
{
    // Sync mode (direction 0710_3 §2) overrides the clock knob's log-mapped T with an
    // externally supplied period (SporaEngine::updateSyncPeriod(), derived from
    // syncDiv/bpm/host tempo); 0 = Free reverts to the T = 2000ms -> 62.5ms log sweep.
    const double periodMs = syncPeriodMs > 0.0
        ? syncPeriodMs
        : 2000.0 * std::pow (62.5 / 2000.0, (double) clock);
    period = periodMs * sr / 1000.0;

    // Blur macro anchors (direction 0709_3 §1): grain length is a multiple of the
    // clock period, so the sustained density E*k never drops below 1 above blur ~0.2.
    const double k = (double) map3 (blur, 0.4f, 0.7f, 1.2f);
    grainLen = juce::jlimit (0.030 * sr, 0.800 * sr, k * period);
    spray    = (double) map3 (blur, 0.0f, 1.0f, 4.0f) * period;
    expected = map3 (blur, 1.0f, 4.5f, 12.0f);   // E: grains launched per period T
    jitter   = 0.05f + 0.25f * blur;

    // T/E: time between individual grain launches (direction 0709_3 §1). At blur = 0,
    // E = 1 so this degenerates back to T exactly.
    fireInterval = period / juce::jmax (1.0e-6, (double) expected);
}

int GrainScheduler::tick (juce::Random& rng) noexcept
{
    countdown -= 1.0;
    if (countdown > 0.0)
        return 0;

    // jittered interval: (T/E) * (1 + j*u), u uniform in [-1, 1] (PLAN §3.2, direction 0709_3 §1)
    const double u = rng.nextDouble() * 2.0 - 1.0;
    double next = fireInterval * (1.0 + (double) jitter * u);
    if (next < 1.0)
        next = 1.0;

    // Clock randomize (PLAN §3.2, direction 0710_3 §3): bipolar, applied once here,
    // after the jitter above, to this fire's interval only (stateless - no effect on
    // future fires). v > 0 = value-snap zone (probability |v| of an equal-chance x2
    // or x0.5 grid step); v < 0 = continuous zone (log-uniform x 2^(u*|v|)). Clamped
    // to [1 sample, period*4] regardless of zone.
    if (clockRand != 0.0f)
    {
        const float a = std::abs (clockRand);
        if (clockRand > 0.0f)
        {
            if (rng.nextFloat() < a)
                next *= rng.nextBool() ? 2.0 : 0.5;
        }
        else
        {
            const double u2 = rng.nextDouble() * 2.0 - 1.0;
            next *= std::exp2 (u2 * (double) a);
        }
        next = juce::jlimit (1.0, period * 4.0, next);
    }

    countdown += next;
    if (countdown <= 0.0)      // guard against a shrunken interval leaving us behind
        countdown = next;

    intervalSum += next;
    intervalSumSq += next * next;
    ++intervalCount;
    ++fireEvents;

    return 1;   // exactly one grain per launch; E's fractional part lives in the interval
}

} // namespace spora
