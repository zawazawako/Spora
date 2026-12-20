#include "HazeDiffuser.h"

#include <cmath>

namespace spora
{

// 遅延のバッファを確保し、係数を求めて、ネットワークを消す
void HazeDiffuser::prepare (double sampleRate)
{
    sr = sampleRate;

    // 変調した遅延でも、補間の読み出しが書き込み位置に届かないよう、遅延に余裕を足す。
    // バッファは 96 kHz でも数十 KB なので、多めに取る
    constexpr double marginMs = 2.0;

    for (int stage = 0; stage < 4; ++stage)
    {
        const bool modulated = (stage == 1 || stage == 3);
        const double modMarginMs = modulated ? kLfoDepthMs : 0.0;

        const double msL = kBaseDelayMs[static_cast<size_t> (stage)];
        const double msR = kBaseDelayMs[static_cast<size_t> (stage)] * kRightScale;

        baseDelaySamplesL[stage] = static_cast<int> (std::lround (msL / 1000.0 * sr));
        baseDelaySamplesR[stage] = static_cast<int> (std::lround (msR / 1000.0 * sr));

        const int lenL = static_cast<int> (std::lround ((msL + modMarginMs + marginMs) / 1000.0 * sr)) + 4;
        const int lenR = static_cast<int> (std::lround ((msR + modMarginMs + marginMs) / 1000.0 * sr)) + 4;

        stageL[static_cast<size_t> (stage)].prepare (juce::jmax (8, lenL));
        stageR[static_cast<size_t> (stage)].prepare (juce::jmax (8, lenR));
    }

    lfoPhaseInc = juce::MathConstants<double>::twoPi * kLfoHz / sr;
    lfoDepthSamples = static_cast<float> (kLfoDepthMs / 1000.0 * sr);

    lpfCoeff = std::exp (-2.0f * juce::MathConstants<float>::pi * kLpfCutoffHz / static_cast<float> (sr));

    mSmoothed.reset (sr, 0.020);
    fbGainSmoothed.reset (sr, 0.020);

    reset();
}

// ネットワークを消して、バイパスするかを Haze の目標から決め直す。Haze の値は残す
void HazeDiffuser::reset() noexcept
{
    clearNetwork();
    needsClear = false;
    bypass = mSmoothed.getTargetValue() <= 0.0f;
}

// 遅延線、帰還、ローパス、LFO の位相を消す
void HazeDiffuser::clearNetwork() noexcept
{
    for (auto& s : stageL) s.reset();
    for (auto& s : stageR) s.reset();

    lfoPhase = 0.0;
    lpfStateFromL = lpfStateFromR = 0.0f;
    fbToL = fbToR = 0.0f;
}

// 読み込みやサンプルレートの変更でフェードインしないよう、平滑化せずに Haze の値に合わせる
void HazeDiffuser::primeHaze (float haze01) noexcept
{
    computeCoeffs (haze01);
    mSmoothed.setCurrentAndTargetValue (mTarget);
    fbGainSmoothed.setCurrentAndTargetValue (fbTarget);
    needsClear = false;
    bypass = mTarget <= 0.0f;
}

// ブロックごとに Haze から帰還とミックスの目標を求める。どちらも 20 ms かけて移る
void HazeDiffuser::setHaze (float haze01) noexcept
{
    // フェードはどのサンプルでも終わりうる。複数のバッファを消すのはサンプルのループではなく、
    // ブロックごとのここで行う。Haze が再び有効になる前に消える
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

// L/R の 1 サンプルをその場で処理する。Haze が 0 のときは、フェードが終わるまで処理してからバイパスする
void HazeDiffuser::processSample (float& wetL, float& wetR) noexcept
{
    if (bypass)
        return;

    const float m = mSmoothed.getNextValue();
    const float fbGain = fbGainSmoothed.getNextValue();

    const float lfoL = lfoDepthSamples * static_cast<float> (std::sin (lfoPhase));
    const float lfoR = lfoDepthSamples * static_cast<float> (std::sin (lfoPhase + juce::MathConstants<double>::halfPi));
    lfoPhase += lfoPhaseInc;
    if (lfoPhase >= juce::MathConstants<double>::twoPi)
        lfoPhase -= juce::MathConstants<double>::twoPi;

    // ネットワークの入力は、ウェットと 1 サンプル前の帰還の和
    const float inL = wetL + fbToL;
    const float inR = wetR + fbToR;

    float xL = stageL[0].processFixed (inL, baseDelaySamplesL[0], kAllpassG);
    xL = stageL[1].processModulated (xL, static_cast<float> (baseDelaySamplesL[1]) + lfoL, kAllpassG);
    xL = stageL[2].processFixed (xL, baseDelaySamplesL[2], kAllpassG);
    xL = stageL[3].processModulated (xL, static_cast<float> (baseDelaySamplesL[3]) + lfoL, kAllpassG);

    float xR = stageR[0].processFixed (inR, baseDelaySamplesR[0], kAllpassG);
    xR = stageR[1].processModulated (xR, static_cast<float> (baseDelaySamplesR[1]) + lfoR, kAllpassG);
    xR = stageR[2].processFixed (xR, baseDelaySamplesR[2], kAllpassG);
    xR = stageR[3].processModulated (xR, static_cast<float> (baseDelaySamplesR[3]) + lfoR, kAllpassG);

    // 帰還: L の出力をローパスと tanh に通してゲインを掛け、次のサンプルで R に入れる。R から L も同じ
    lpfStateFromL = xL + lpfCoeff * (lpfStateFromL - xL);
    lpfStateFromR = xR + lpfCoeff * (lpfStateFromR - xR);
    fbToR = std::tanh (lpfStateFromL) * fbGain;
    fbToL = std::tanh (lpfStateFromR) * fbGain;

    wetL = wetL * (1.0f - m) + xL * m;
    wetR = wetR * (1.0f - m) + xR * m;

    // フェードが終わったらバイパスする。ネットワークを消すのは次の setHaze()
    if (mSmoothed.getTargetValue() <= 0.0f && ! mSmoothed.isSmoothing())
    {
        needsClear = true;
        bypass = true;
    }
}

// Haze から帰還のゲインとミックスの目標を求める
void HazeDiffuser::computeCoeffs (float haze01) noexcept
{
    const float haze = juce::jlimit (0.0f, 1.0f, haze01);
    fbTarget = haze > 0.0f
        ? juce::jmin (0.88f, 0.55f + 0.33f * haze)
        : 0.0f;
    mTarget = juce::jmin (1.0f, 1.4f * haze);
}

} // namespace spora
