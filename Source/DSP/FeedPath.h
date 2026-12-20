#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace spora
{

// Feed の帰還の経路。軽い Age、DC ブロッカー、帰還が強すぎるときに絞るウォッチドッグを持つ。
// 帰還させる値を計算するだけで、その値をリングに足すのは SporaEngine が行う
class FeedPath
{
public:
    void prepare (double sampleRate, float initialAge) noexcept;
    void reset() noexcept;
    void clearDcBlocker() noexcept;
    void resetWatchdog() noexcept;

    void setAge (float age01) noexcept;
    void updateWatchdog (float writeVal) noexcept;
    float process (float wetMono, float smoothedFeedGain) noexcept;
    float processInsert (float x) noexcept;

    float watchdogGainMin() const noexcept      { return watchdogMin; }
    void  resetWatchdogMin() noexcept           { watchdogMin = 1.0f; }

private:
    void primeAge (float age01) noexcept;
    void computeTargets (float age01, float& coeff, float& loss,
                         float& mix) const noexcept;

    double sr = 48000.0;
    bool bypassed = true;
    float lpfState = 0.0f;
    juce::SmoothedValue<float> cutoffCoeffSm, lossSm, mixSm;

    // DC ブロッカー: 20 Hz の 1 次ハイパス
    float dcPrevIn = 0.0f, dcPrevOut = 0.0f;
    float dcR = 0.0f;

    // ウォッチドッグ: リングに書く値のエネルギーを見て、帰還のゲインを下げる
    float watchdogGain = 1.0f;
    float watchdogMin = 1.0f;        // 最後に戻してからの最小値。テストで使う
    float watchdogRmsSq = 0.0f;      // 書き込む値の 2 乗の 1 次平均
    float watchdogRmsCoeff = 0.0f;   // 50 ms
    float watchdogDownCoeff = 0.0f;  // 10 ms。ゲインを下げるとき
    float watchdogUpCoeff = 0.0f;    // 500 ms。ゲインを戻すとき
};

} // namespace spora
