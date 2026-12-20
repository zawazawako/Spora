#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace spora
{

// Age。ウェットの L/R に、ヒス、1 次のローパス、サンプルレートの低減、tanh の飽和を順にかける。
// ヒスをローパスの前に足すので、Age を上げるとヒスも一緒に暗くなる。
// ワウとフラッターはここにはない。すべてのグレインが同じように揺れるよう、SporaEngine が読み出し位置に足す
class AgeChain
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void primeAge (float age01) noexcept;
    void setAge (float age01) noexcept;
    void processSample (float& l, float& r, juce::Random& rng) noexcept;

private:
    void computeTargets (float age01, float& lpf, float& drive, float& hiss,
                         float& hold, float& mix) const noexcept;

    double sr = 48000.0;
    bool   bypass = true;

    juce::SmoothedValue<float> lpfCoeffSm, driveGainSm, hissAmpSm;
    juce::SmoothedValue<float> srrHoldFactorSm, wetMixSm;

    float lpfStateL = 0.0f, lpfStateR = 0.0f;

    // ヒスの量を決めるエンベロープ。ウェットに音がないときはヒスを消す
    float attackCoeff = 0.0f, releaseCoeff = 0.0f;
    float env = 0.0f;

    // サンプルレートの低減。位相が保持の長さを超えるたびに、新しい値を取り込む
    float srrPhase = 0.0f;
    float srrHoldL = 0.0f, srrHoldR = 0.0f;
};

} // namespace spora
