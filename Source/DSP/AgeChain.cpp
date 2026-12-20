#include "AgeChain.h"

#include <cmath>

namespace spora
{

// サンプルレートで決まる係数を求めて、状態を消す
void AgeChain::prepare (double sampleRate) noexcept
{
    sr = sampleRate;

    // エンベロープの係数は Age によらないので、ここで 1 回だけ求める
    attackCoeff  = 1.0f - std::exp (-1.0f / (0.010f * static_cast<float> (sr)));   // 10 ms
    releaseCoeff = 1.0f - std::exp (-1.0f / (0.300f * static_cast<float> (sr)));  // 300 ms

    lpfCoeffSm.reset (sr, 0.020);
    driveGainSm.reset (sr, 0.020);
    hissAmpSm.reset (sr, 0.020);
    srrHoldFactorSm.reset (sr, 0.020);
    wetMixSm.reset (sr, 0.020);

    reset();
}

// ローパス、エンベロープ、サンプルレートの低減の状態を消す。Age の値は残す
void AgeChain::reset() noexcept
{
    lpfStateL = lpfStateR = 0.0f;
    env = 0.0f;
    srrPhase = 0.0f;
    srrHoldL = srrHoldR = 0.0f;
    bypass = wetMixSm.getTargetValue() <= 0.0f;
}

// 読み込みのときに、係数を平滑化せずに Age の値に合わせる
void AgeChain::primeAge (float age01) noexcept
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

// ブロックごとに Age から係数の目標を求める。係数は 20 ms かけて移る
void AgeChain::setAge (float age01) noexcept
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

// L/R の 1 サンプルをその場で処理する。rng はエンジンが持つ、オーディオスレッド専用の乱数
void AgeChain::processSample (float& l, float& r, juce::Random& rng) noexcept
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

    // ヒスの量を、ヒスを足す前のウェットのエンベロープで決める。
    // アタックを速く、リリースを遅くして、ヒスが音と一緒に出て少し残るようにする
    const float inAbs = std::abs (0.5f * (l + r));
    const float coeff = inAbs > env ? attackCoeff : releaseCoeff;
    env += coeff * (inAbs - env);
    const float hissScale = juce::jlimit (0.0f, 1.0f, env * 8.0f);

    // 1. ヒス。L と R で別の乱数を使う
    float wl = l + hissAmp * hissScale * (rng.nextFloat() * 2.0f - 1.0f);
    float wr = r + hissAmp * hissScale * (rng.nextFloat() * 2.0f - 1.0f);

    // 2. 1 次のローパス: y = x + coeff * (y_prev - x)
    lpfStateL = wl + lpfCoeff * (lpfStateL - wl);
    lpfStateR = wr + lpfCoeff * (lpfStateR - wr);

    // 3. サンプルレートの低減。L と R で位相を共有し、同じサンプルで値を取り込む
    srrPhase += 1.0f;
    if (srrPhase >= srrHoldFactor)
    {
        srrPhase -= srrHoldFactor;
        srrHoldL = lpfStateL;
        srrHoldR = lpfStateR;
    }

    // 4. tanh の飽和。小さい信号でゲインが 1 になるよう、ドライブの逆数を掛ける
    const float processedL = std::tanh (srrHoldL * driveGain) * invDriveGain;
    const float processedR = std::tanh (srrHoldR * driveGain) * invDriveGain;
    l = dryL + (processedL - dryL) * wetMix;
    r = dryR + (processedR - dryR) * wetMix;

    // Age が 0 になって平滑化も終わったら、状態を消して素通しにする
    if (wetMixSm.getTargetValue() <= 0.0f && ! wetMixSm.isSmoothing())
    {
        lpfStateL = lpfStateR = 0.0f;
        env = 0.0f;
        srrPhase = 0.0f;
        srrHoldL = srrHoldR = 0.0f;
        bypass = true;
    }
}

// Age から係数の目標を求める。カットオフは 20 kHz から 2.8 kHz まで対数で下げる
void AgeChain::computeTargets (float age01, float& lpf, float& drive, float& hiss,
                               float& hold, float& mix) const noexcept
{
    const float age = juce::jlimit (0.0f, 1.0f, age01);
    const float cutoffHz = 20000.0f
        * std::pow (2800.0f / 20000.0f, age);
    lpf = std::exp (-2.0f * juce::MathConstants<float>::pi
                    * cutoffHz / static_cast<float> (sr));
    const float driveDb = 18.0f * std::pow (age, 0.8f);
    drive = juce::Decibels::decibelsToGain (driveDb);
    hiss = juce::Decibels::decibelsToGain (-54.0f)
        * std::pow (age, 1.5f);
    hold = 1.0f + age * age * 3.0f;
    mix = age < 0.01f ? 0.0f : 1.0f;
}

} // namespace spora
