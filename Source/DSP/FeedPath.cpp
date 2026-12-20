#include "FeedPath.h"

#include <cmath>

namespace spora
{

// サンプルレートで決まる係数を求めて、状態を消す
void FeedPath::prepare (double sampleRate, float initialAge) noexcept
{
    sr = sampleRate;
    cutoffCoeffSm.reset (sr, 0.020);
    lossSm.reset (sr, 0.020);
    mixSm.reset (sr, 0.020);
    primeAge (initialAge);
    reset();

    dcR = static_cast<float> (std::exp (-2.0 * juce::MathConstants<double>::pi * 20.0 / sr));   // 20 Hz
    clearDcBlocker();

    watchdogRmsCoeff  = static_cast<float> (1.0 - std::exp (-1.0 / (0.050 * sr)));   // 50 ms
    watchdogDownCoeff = static_cast<float> (std::exp (-1.0 / (0.010 * sr)));         // 10 ms
    watchdogUpCoeff   = static_cast<float> (std::exp (-1.0 / (0.500 * sr)));         // 500 ms
    resetWatchdog();
}

// 軽い Age のローパスの状態を消す。Age の値は残す
void FeedPath::reset() noexcept
{
    lpfState = 0.0f;
    bypassed = mixSm.getTargetValue() <= 0.0f;
}

// DC ブロッカーの状態を消す
void FeedPath::clearDcBlocker() noexcept
{
    dcPrevIn = dcPrevOut = 0.0f;
}

// ウォッチドッグのゲインを 1 に戻し、平均と最小値を消す
void FeedPath::resetWatchdog() noexcept
{
    watchdogGain = 1.0f;
    watchdogMin = 1.0f;
    watchdogRmsSq = 0.0f;
}

// ブロックごとに Age から係数の目標を求める。係数は 20 ms かけて移る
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

// リングに書く値から、帰還のゲインを決める。平均が -6 dBFS を超えたら 10 ms で 0 へ下げ、
// 下回ったら 500 ms で 1 へ戻す
void FeedPath::updateWatchdog (float writeVal) noexcept
{
    // 2 乗の 1 次平均を RMS の代わりに使う。簡易なレベルの監視なので、窓つきの RMS までは要らない
    const float x2 = writeVal * writeVal;
    watchdogRmsSq += watchdogRmsCoeff * (x2 - watchdogRmsSq);
    const float rms = std::sqrt (juce::jmax (0.0f, watchdogRmsSq));

    const bool  over   = rms > 0.501f;   // -6 dBFS
    const float target = over ? 0.0f : 1.0f;
    const float coeff  = over ? watchdogDownCoeff : watchdogUpCoeff;
    watchdogGain = juce::jlimit (0.0f, 1.0f, target + (watchdogGain - target) * coeff);

    if (watchdogGain < watchdogMin)
        watchdogMin = watchdogGain;
}

// 帰還させる値を求める。軽い Age、DC ブロッカー、Feed のゲイン、ウォッチドッグのゲインの順にかける。
// smoothedFeedGain は、SporaEngine が Feed の値を曲線で変換して平滑化したもの
float FeedPath::process (float wetMono, float smoothedFeedGain) noexcept
{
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

    // Age が 0 になって平滑化も終わったら、状態を消してバイパスする
    if (mixSm.getTargetValue() <= 0.0f && ! mixSm.isSmoothing())
        reset();
    return y;
}

// 平滑化せずに Age の値に合わせる
void FeedPath::primeAge (float age01) noexcept
{
    float coeff = 0.0f, loss = 1.0f, mix = 0.0f;
    computeTargets (age01, coeff, loss, mix);
    cutoffCoeffSm.setCurrentAndTargetValue (coeff);
    lossSm.setCurrentAndTargetValue (loss);
    mixSm.setCurrentAndTargetValue (mix);
    bypassed = mix <= 0.0f;
}

// Age から係数の目標を求める。カットオフは 18 kHz から 3.5 kHz まで対数で下げ、1 回りごとに最大 12 % 小さくする
void FeedPath::computeTargets (float age01, float& coeff, float& loss,
                               float& mix) const noexcept
{
    const float age = juce::jlimit (0.0f, 1.0f, age01);
    const float cutoff = 18000.0f
        * std::pow (3500.0f / 18000.0f, age);
    coeff = std::exp (-2.0f * juce::MathConstants<float>::pi
                      * cutoff / static_cast<float> (sr));
    loss = 1.0f - 0.12f * age;
    mix = age;
}

} // namespace spora
