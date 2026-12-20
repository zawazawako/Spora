#include "FeedPath.h"

namespace spora
{

void FeedPath::prepare (double sampleRate, float initialAge) noexcept
{
    sr = sampleRate;
    cutoffCoeffSm.reset (sr, 0.020);
    lossSm.reset (sr, 0.020);
    mixSm.reset (sr, 0.020);
    primeAge (initialAge);
    reset();

    dcR = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 20.0 / sr);   // 20 Hz HPF pole
    clearDcBlocker();

    watchdogRmsCoeff  = (float) (1.0 - std::exp (-1.0 / (0.050 * sr)));   // 50 ms RMS average
    watchdogDownCoeff = (float) std::exp (-1.0 / (0.010 * sr));           // 10 ms fall
    watchdogUpCoeff   = (float) std::exp (-1.0 / (0.500 * sr));          // 500 ms recovery
    resetWatchdog();
}

void FeedPath::reset() noexcept
{
    lpfState = 0.0f;
    bypassed = mixSm.getTargetValue() <= 0.0f;
}

void FeedPath::clearDcBlocker() noexcept
{
    dcPrevIn = dcPrevOut = 0.0f;
}

void FeedPath::resetWatchdog() noexcept
{
    watchdogGain = 1.0f;
    watchdogMin = 1.0f;
    watchdogRmsSq = 0.0f;
}

void FeedPath::setAge (float age01) noexcept
{
    float coeff = 0.0f, loss = 1.0f, mix = 0.0f;
    computeTargets (age01, coeff, loss, mix);
    cutoffCoeffSm.setTargetValue (coeff);
    lossSm.setTargetValue (loss);
    mixSm.setTargetValue (mix);
    if (mix > 0.0f)
        bypassed = false;
}

void FeedPath::updateWatchdog (float writeVal) noexcept
{
    // 50 ms one-pole average of the squared write value (PLAN §3.6). A true windowed
    // RMS is not required for a lightweight energy watchdog.
    const float x2 = writeVal * writeVal;
    watchdogRmsSq += watchdogRmsCoeff * (x2 - watchdogRmsSq);
    const float rms = std::sqrt (juce::jmax (0.0f, watchdogRmsSq));

    const bool  over   = rms > 0.501f;   // -6 dBFS (PLAN §3.6)
    const float target = over ? 0.0f : 1.0f;
    const float coeff  = over ? watchdogDownCoeff : watchdogUpCoeff;   // 10 ms down / 500 ms up
    watchdogGain = juce::jlimit (0.0f, 1.0f, target + (watchdogGain - target) * coeff);

    if (watchdogGain < watchdogMin)
        watchdogMin = watchdogGain;
}

float FeedPath::process (float wetMono, float smoothedFeedGain) noexcept
{
    // lightweight generational Age -> DC blocker -> perceptually curved Feed gain.
    const float inserted = processInsert (wetMono);
    const float dcOut = inserted - dcPrevIn + dcR * dcPrevOut;
    dcPrevIn = inserted;
    dcPrevOut = dcOut;
    return dcOut * smoothedFeedGain * watchdogGain;
}

// 帰還の中の軽い Age。ヒス、ワウ・フラッター、SRR、強い歪みは入れない。
// 回るたびに少し暗く小さくなるだけにして、AgeChain と同じ処理を重ねない
float FeedPath::processInsert (float x) noexcept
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

void FeedPath::primeAge (float age01) noexcept
{
    float coeff = 0.0f, loss = 1.0f, mix = 0.0f;
    computeTargets (age01, coeff, loss, mix);
    cutoffCoeffSm.setCurrentAndTargetValue (coeff);
    lossSm.setCurrentAndTargetValue (loss);
    mixSm.setCurrentAndTargetValue (mix);
    bypassed = mix <= 0.0f;
}

void FeedPath::computeTargets (float age01, float& coeff, float& loss,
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

} // namespace spora
