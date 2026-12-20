#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace spora
{

// グレインを出すタイミングを決める。グレインの長さは Clock の周期 T に比例させるので、
// Clock を速くしても音の重なりが途切れない。
// 周期 T ごとに E 個をまとめて出すのではなく、T/E ごとに 1 個ずつ、揺らぎを付けて出す。
// Blur が 0 のときは E = 1 なので、T ごとに 1 個になる
class GrainScheduler
{
public:
    void prepare (double sampleRate);
    void reset();

    void setClock (float clock01);   // T = 2000 ms × (62.5 / 2000)^clock
    void setBlur (float blur01);

    // BPM に同期するときの周期。0 より大きければ Clock のつまみの代わりに使い、0 なら Clock に戻す。
    // Blur による長さ、数、散らばり、揺らぎは、同期のときもこの T に対して同じようにかかる
    void setSyncPeriodMs (double periodMsOrZero) noexcept;

    // Clock のランダム化。tick() で、揺らぎのあとに 1 回だけかける。0 なら何もしない
    void setClockRand (float v) noexcept { clockRand = v; }

    // 1 サンプル進める。グレインを 1 個出すときは 1、出さないときは 0 を返す
    int tick (juce::Random& rng) noexcept;

    double grainLengthSamples() const noexcept   { return grainLen; }
    double spraySamples() const noexcept         { return spray; }

    // 同時に鳴っているグレインの数の目安。レベルの補正に使う。D = E × k、k = グレインの長さ / T
    float sustainedDensity() const noexcept
    {
        return juce::jmax (1.0f, expected * static_cast<float> (grainLen / period));
    }

    juce::int64 fireEventCount() const noexcept  { return fireEvents; }   // 出したグレインの数

    // テスト用: 実際に出した間隔の変動係数
    double fireIntervalCV() const noexcept
    {
        if (intervalCount < 2)
            return 0.0;
        const double n = static_cast<double> (intervalCount);
        const double mean = intervalSum / n;
        const double var = juce::jmax (0.0, intervalSumSq / n - mean * mean);
        return mean > 0.0 ? std::sqrt (var) / mean : 0.0;
    }

private:
    void recompute() noexcept;

    // Blur が 0、0.5、1 のときの値 a、b、c を結ぶ折れ線
    static float map3 (float t, float a, float b, float c) noexcept
    {
        return t <= 0.5f ? a + (b - a) * (t * 2.0f)
                         : b + (c - b) * ((t - 0.5f) * 2.0f);
    }

    double sr = 48000.0;
    float clock = 0.5f, blur = 0.4f;

    double syncPeriodMs = 0.0;   // 0 より大きければ同期。0 なら Clock のつまみ
    float  clockRand = 0.0f;

    double period = 1.0;       // T。サンプル数
    double grainLen = 1.0;     // k × T。30〜800 ms に収める
    double spray = 0.0;        // 読み出し位置を散らす幅。サンプル数
    float expected = 1.0f;     // E: T の間に出すグレインの数
    float jitter = 0.05f;      // 間隔の揺らぎの深さ
    double fireInterval = 1.0; // T/E。グレインを出す間隔

    double countdown = 0.0;
    juce::int64 fireEvents = 0;

    double intervalSum = 0.0, intervalSumSq = 0.0;
    juce::int64 intervalCount = 0;
};

} // namespace spora
