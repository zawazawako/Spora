#include "GrainEngine.h"
#include <cmath>

namespace spora
{

// ハン窓の表を作る。確保はここだけで行う
void GrainEngine::prepare()
{
    winTable.resize (static_cast<size_t> (windowSize) + 1);
    for (int i = 0; i <= windowSize; ++i)
        winTable[static_cast<size_t> (i)] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                                    * static_cast<float> (i) / static_cast<float> (windowSize));
    killAll();
}

void GrainEngine::killAll() noexcept
{
    for (auto& g : pool)
        g.active = false;
    numActive = 0;
    maintenanceCounts.fill (0);
}

// source のバッファ全体を読むグレインを止める。
// 同じリングの一部を読む、コピー中の Freeze のグレインは止めない
void GrainEngine::killSource (const RingBuffer* source) noexcept
{
    for (auto& g : pool)
    {
        // コピー中の Freeze のグレインもリングを読むので、リング全体を読むものだけ止める
        if (g.active && g.source == source
            && g.sourceStart == 0 && g.sourceLength == source->length())
        {
            deactivate (g);
        }
    }
}

// 指定したスロットのグレインを、維持用も含めてすべて止める
void GrainEngine::killSlot (int slot) noexcept
{
    for (auto& g : pool)
    {
        if (g.active && g.sourceSlot == slot)
            deactivate (g);
    }
}

// 指定したスロットのグレインのうち、from を読んでいるものの読み先を to に替える
void GrainEngine::retargetSlot (int slot, const RingBuffer* from, const RingBuffer* to) noexcept
{
    for (auto& g : pool)
    {
        if (g.active && g.sourceSlot == slot && g.source == from)
            g.source = to;
    }
}

// 空いている枠にグレインを入れる。空きがなければ false を返す。エラーではない
bool GrainEngine::spawn (const Grain& g) noexcept
{
    for (auto& slot : pool)
    {
        if (! slot.active)
        {
            slot = g;
            slot.active = true;
            ++numActive;
            if (g.maintenanceSlot >= 0 && g.maintenanceSlot < static_cast<int> (maintenanceCounts.size()))
                ++maintenanceCounts[static_cast<size_t> (g.maintenanceSlot)];
            ++spawned;
            if (g.increment < 0.0)
                ++reversed;
            return true;
        }
    }
    ++rejected;
    return false;
}

// 鳴っているグレインを 1 サンプル分 outL、outR に足し、状態を進める。
// 各グレインは、出したときに決めた自分の読み先から読む。
// wowOffsetSamples は SporaEngine が持つワウとフラッターの揺れ。読み出す位置にだけ足し、
// グレイン自身の位置には足さない。すべてのグレインが同じ値を使う。
// freezeLevelGains はスロットごとの Freeze Level のゲイン
void GrainEngine::renderAdd (float wowOffsetSamples, const float* freezeLevelGains,
                             float& outL, float& outR) noexcept
{
    if (numActive == 0)
        return;

    for (auto& g : pool)
    {
        if (! g.active)
            continue;

        const RingBuffer& src = *g.source;
        const double bufferLen = static_cast<double> (src.length());
        const double len = static_cast<double> (g.sourceLength);

        // Decay で減衰するライブのグレインと、Freeze の維持用のグレインは、
        // 寿命の半分をかけて立ち上がると遅すぎる。同じ表を、5 % で立ち上がり 95 % で減衰する形で読む。
        // それ以外のグレインは、左右対称のハン窓のまま
        float windowPhase = g.winPhase;
        if (g.fastAttackWindow)
        {
            constexpr float attackPart = 0.05f;
            windowPhase = windowPhase < attackPart
                ? 0.5f * windowPhase / attackPart
                : 0.5f + 0.5f * (windowPhase - attackPart) / (1.0f - attackPart);
        }
        const float w = window (windowPhase);

        // ワウの揺れは数 ms 以下で、範囲の長さより十分小さいので、折り返しは 1 回でよい
        double readAtLocal = g.readPos + static_cast<double> (wowOffsetSamples);
        if (readAtLocal < 0.0)
            readAtLocal += len;
        else if (readAtLocal >= len)
            readAtLocal -= len;

        const float sourceSample = (g.sourceStart == 0 && len == bufferLen)
            ? src.readCatmullRom (readAtLocal)
            : src.readCatmullRomRegion (g.sourceStart, g.sourceLength, readAtLocal);
        const float sourceLevel = g.sourceSlot >= 0
            ? freezeLevelGains[g.sourceSlot] : 1.0f;
        const float s = sourceSample * w * g.decayGain * sourceLevel;
        outL += s * g.ampL;
        outR += s * g.ampR;

        g.readPos += g.increment;
        if (g.readPos >= len)
            g.readPos -= len;
        else if (g.readPos < 0.0)
            g.readPos += len;
        g.winPhase += g.winInc;
        g.decayGain *= g.decayMul;

        if (--g.remaining <= 0 || g.winPhase >= 1.0f)
        {
            deactivate (g);
        }
    }
}

// グレインを一つ止める
void GrainEngine::deactivate (Grain& g) noexcept
{
    if (g.maintenanceSlot >= 0 && g.maintenanceSlot < static_cast<int> (maintenanceCounts.size()))
        --maintenanceCounts[static_cast<size_t> (g.maintenanceSlot)];
    g.active = false;
    --numActive;
}

} // namespace spora
