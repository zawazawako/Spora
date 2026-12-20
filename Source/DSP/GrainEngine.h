#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include "RingBuffer.h"
#include "FreezeSlots.h"

namespace spora
{

// グレイン 1 つ。プールは 32 個で、空きがないときは出さない
struct Grain
{
    bool   active = false;
    double readPos = 0.0;     // 読み出す範囲の中の位置。小数
    double increment = 1.0;   // ピッチの比。逆再生なら負
    int    remaining = 0;     // 残りのサンプル数
    float  ampL = 0.0f, ampR = 0.0f;
    float  winPhase = 0.0f;   // 窓の位置。0〜1
    float  winInc = 0.0f;
    bool   fastAttackWindow = false; // 5 % で立ち上がり、95 % で減衰する窓を使う
    int    maintenanceSlot = -1; // Freeze の維持用のグレインならスロット番号。それ以外は -1
    int    sourceSlot = -1;     // Freeze Level を掛けるスロット。ライブの音なら -1
    float  decayGain = 1.0f;  // Decay のエンベロープ
    float  decayMul = 1.0f;   // Decay の 1 サンプルごとの係数

    // 読み先。ライブのリングか、Freeze のスロットのバッファ。
    // どちらも prepare() で確保したあとは動かないので、生のポインタを持ち続けてよい
    const RingBuffer* source = nullptr;
    int sourceStart = 0;      // 位置 0 に当たるバッファの位置
    int sourceLength = 0;     // ループする範囲の長さ。ライブのグレインはバッファ全体
};

class GrainEngine
{
public:
    static constexpr int poolSize = 32;
    static constexpr int windowSize = 4096;

    void prepare();            // ハン窓の表を作る。確保はここだけで行う
    void killAll() noexcept;
    // source のバッファ全体を読むグレインを止める。
    // 同じリングの一部を読む、コピー中の Freeze のグレインは止めない
    void killSource (const RingBuffer* source) noexcept;
    // 指定したスロットのグレインを、維持用も含めてすべて止める
    void killSlot (int slot) noexcept;
    // 指定したスロットのグレインのうち、from を読んでいるものの読み先を to に替える
    void retargetSlot (int slot, const RingBuffer* from, const RingBuffer* to) noexcept;

    // プールに空きがなければ false を返す。エラーではない
    bool spawn (const Grain& g) noexcept;

    void renderAdd (float wowOffsetSamples, const float* freezeLevelGains,
                    float& outL, float& outR) noexcept;

    int activeCount() const noexcept          { return numActive; }
    int activeMaintenanceCount (int slot) const noexcept
    {
        return slot >= 0 && slot < static_cast<int> (maintenanceCounts.size())
            ? maintenanceCounts[static_cast<size_t> (slot)] : 0;
    }
    juce::int64 totalSpawned() const noexcept { return spawned; }
    juce::int64 totalRejected() const noexcept{ return rejected; }
    juce::int64 totalReversed() const noexcept{ return reversed; }

private:
    float window (float phase01) const noexcept
    {
        const float x = phase01 * static_cast<float> (windowSize);
        const int i = static_cast<int> (x);
        const float frac = x - static_cast<float> (i);
        return winTable[static_cast<size_t> (i)]
             + frac * (winTable[static_cast<size_t> (i + 1)] - winTable[static_cast<size_t> (i)]);
    }

    void deactivate (Grain& g) noexcept;

    std::array<Grain, poolSize> pool;
    std::vector<float> winTable;   // windowSize + 1 点。最後の 1 点は補間用
    int numActive = 0;
    std::array<int, FreezeSlots::numSlots> maintenanceCounts {};   // スロットごとの、維持用のグレインの数
    juce::int64 spawned = 0, rejected = 0, reversed = 0;
};

} // namespace spora
