#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <array>

namespace spora
{

// Haze。グレインの粒の輪郭をぼかす、変調つきのオールパスネットワーク。リバーブほどには広げない。
// SporaEngine では、グレインの合成のあと、AgeChain の前に置く。
//
// 各チャンネルに、g = 0.6 のオールパスを 4 段直列に置く。遅延は L が 7.9、11.3、16.7、23.1 ms で、R はその 1.07 倍。
// 2 段目と 4 段目の遅延を、0.13 Hz のサイン波で ±0.4 ms 揺らす。L と R で位相を 90 度ずらし、金属的な響きを避ける。
// 両チャンネルの出力は、3.5 kHz の 1 次ローパスと tanh を通して、相手の入力に戻す。
// 帰還のゲインは 0.55 + 0.33 × Haze で、上限は 0.88。帰還は 1 サンプル遅らせるので、同じサンプルの中でループにならない。
//
// Haze を 0 にしてフェードが終わったら、ネットワークを消してバイパスする。あとで Haze を上げても、古い音は出てこない。
// 遅延のバッファは prepare() だけで確保する
class HazeDiffuser
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void primeHaze (float haze01) noexcept;
    void setHaze (float haze01) noexcept;
    void processSample (float& wetL, float& wetR) noexcept;

private:
    // シュレーダーのオールパス 1 段: y = -g*x + z^-D[x]、buffer[w] = x + g*y
    struct AllpassStage
    {
        void prepare (int lengthSamples)
        {
            len = juce::jmax (1, lengthSamples);
            buffer.assign (static_cast<size_t> (len), 0.0f);
            writeIdx = 0;
        }

        void reset() noexcept
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            writeIdx = 0;
        }

        // 整数サンプルの固定の遅延。1 段目と 3 段目
        float processFixed (float x, int delaySamples, float g) noexcept
        {
            int readIdx = writeIdx - delaySamples;
            while (readIdx < 0)    readIdx += len;
            while (readIdx >= len) readIdx -= len;

            const float delayed = buffer[static_cast<size_t> (readIdx)];
            const float y = -g * x + delayed;
            buffer[static_cast<size_t> (writeIdx)] = x + g * y;
            if (++writeIdx >= len) writeIdx = 0;
            return y;
        }

        // 小数サンプルの、時間で変わる遅延。2 段目と 4 段目。読み出しは線形補間
        float processModulated (float x, float delaySamplesFrac, float g) noexcept
        {
            double readPos = static_cast<double> (writeIdx) - static_cast<double> (delaySamplesFrac);
            while (readPos < 0.0)                        readPos += static_cast<double> (len);
            while (readPos >= static_cast<double> (len)) readPos -= static_cast<double> (len);

            const int i0 = static_cast<int> (readPos);
            const float frac = static_cast<float> (readPos - static_cast<double> (i0));
            const int i1 = i0 + 1 < len ? i0 + 1 : 0;
            const float a = buffer[static_cast<size_t> (i0)];
            const float delayed = a + frac * (buffer[static_cast<size_t> (i1)] - a);

            const float y = -g * x + delayed;
            buffer[static_cast<size_t> (writeIdx)] = x + g * y;
            if (++writeIdx >= len) writeIdx = 0;
            return y;
        }

        std::vector<float> buffer;
        int writeIdx = 0;
        int len = 1;
    };

    void clearNetwork() noexcept;
    void computeCoeffs (float haze01) noexcept;

    static constexpr float  kAllpassG      = 0.6f;
    static constexpr double kBaseDelayMs[4] = { 7.9, 11.3, 16.7, 23.1 };
    static constexpr double kRightScale    = 1.07;
    static constexpr double kLfoHz         = 0.13;
    static constexpr double kLfoDepthMs    = 0.4;
    static constexpr float  kLpfCutoffHz   = 3500.0f;

    double sr = 48000.0;
    bool   bypass = true;
    bool   needsClear = false;   // フェードが終わった。次の setHaze() でネットワークを消す

    std::array<AllpassStage, 4> stageL, stageR;
    int baseDelaySamplesL[4] {};
    int baseDelaySamplesR[4] {};

    double lfoPhase = 0.0;
    double lfoPhaseInc = 0.0;
    float  lfoDepthSamples = 0.0f;

    float lpfCoeff = 0.0f;
    float lpfStateFromL = 0.0f, lpfStateFromR = 0.0f;   // 帰還のローパス。向きごとに 1 つ
    float fbToL = 0.0f, fbToR = 0.0f;                   // 1 サンプル遅れの帰還

    float fbTarget = 0.0f;
    float mTarget = 0.0f;
    juce::SmoothedValue<float> mSmoothed;   // 出力のミックス。20 ms で移る
    juce::SmoothedValue<float> fbGainSmoothed;
};

} // namespace spora
