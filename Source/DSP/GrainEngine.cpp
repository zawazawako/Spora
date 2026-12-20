#include "GrainEngine.h"
#include <cmath>

namespace spora
{

void GrainEngine::prepare()
{
    winTable.resize ((size_t) windowSize + 1);
    for (int i = 0; i <= windowSize; ++i)
        winTable[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                       * (float) i / (float) windowSize);
    killAll();
}

void GrainEngine::killAll() noexcept
{
    for (auto& g : pool)
        g.active = false;
    numActive = 0;
    maintenanceCounts.fill (0);
}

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

void GrainEngine::killSlot (int slot) noexcept
{
    for (auto& g : pool)
    {
        if (g.active && g.sourceSlot == slot)
            deactivate (g);
    }
}

void GrainEngine::retargetSlot (int slot, const RingBuffer* from, const RingBuffer* to) noexcept
{
    for (auto& g : pool)
    {
        if (g.active && g.sourceSlot == slot && g.source == from)
            g.source = to;
    }
}

bool GrainEngine::spawn (const Grain& g) noexcept
{
    for (auto& slot : pool)
    {
        if (! slot.active)
        {
            slot = g;
            slot.active = true;
            ++numActive;
            if (g.maintenanceSlot >= 0 && g.maintenanceSlot < (int) maintenanceCounts.size())
                ++maintenanceCounts[(size_t) g.maintenanceSlot];
            ++spawned;
            if (g.increment < 0.0)
                ++reversed;
            return true;
        }
    }
    ++rejected;
    return false;
}

void GrainEngine::renderAdd (float wowOffsetSamples, const float* freezeLevelGains,
                             float& outL, float& outR) noexcept
{
    if (numActive == 0)
        return;

    for (auto& g : pool)
    {
        if (! g.active)
            continue;

        // Per-grain source (PLAN §3.7, direction 0711_3): live ring or a frozen slot,
        // decided once at fire time. All sources share the same fixed length (they
        // are all prepared from the same sample-rate-derived buffer size), so `len`
        // is read from whichever buffer this grain happens to hold.
        const RingBuffer& src = *g.source;
        const double bufferLen = (double) src.length();
        const double len = (double) g.sourceLength;

        // Decaying live grains and the bounded Freeze maintenance layer must not
        // spend half their lifetime rising toward the peak. Remap the same lookup
        // table to a 5% attack / 95% release window; the ordinary symmetric Hann is
        // retained for every pre-existing path (direction 0730_3).
        float windowPhase = g.winPhase;
        if (g.fastAttackWindow)
        {
            constexpr float attackPart = 0.05f;
            windowPhase = windowPhase < attackPart
                ? 0.5f * windowPhase / attackPart
                : 0.5f + 0.5f * (windowPhase - attackPart) / (1.0f - attackPart);
        }
        const float w = window (windowPhase);

        // wow: shared LFO offset applied only to the read tap, not to the grain's own
        // advancing state (PLAN §3.5, direction 0709_3 §2). The offset magnitude is
        // small (<= a few ms) relative to the buffer length, so a single wrap suffices.
        double readAtLocal = g.readPos + (double) wowOffsetSamples;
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

        g.readPos += g.increment;               // increment < 0 for reverse grains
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
