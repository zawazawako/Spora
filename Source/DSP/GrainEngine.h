#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include "RingBuffer.h"

namespace spora
{

// One grain voice (PLAN §3.4). Fixed pool of 32; overflow fires are rejected.
struct Grain
{
    bool   active = false;
    double readPos = 0.0;     // fractional index inside the selected source region
    double increment = 1.0;   // pitch ratio
    int    remaining = 0;     // samples left
    float  ampL = 0.0f, ampR = 0.0f;
    float  winPhase = 0.0f;   // 0..1 across the grain
    float  winInc = 0.0f;
    bool   fastAttackWindow = false; // 5% attack / 95% release (direction 0730_3)
    int    maintenanceSlot = -1; // bounded Freeze-maintenance ownership, -1 otherwise
    int    sourceSlot = -1; // Freeze Level slot, -1 for live material (direction 0730_4)
    float  decayGain = 1.0f;  // per-grain Decay envelope (direction 0730_1)
    float  decayMul = 1.0f;   // prepare/parameter-change-derived coefficient

    // Read source (PLAN §3.7, direction 0711_3): the live ring or an active Freeze
    // slot's buffer, chosen once at fire time (SporaEngine::fireGrains) and never
    // revisited. Both kinds of buffer are prepare()-time-fixed and never reallocated
    // or moved for the lifetime of the engine, so a grain holding this raw pointer
    // across its lifetime is RT-safe (PLAN §3.7 design note).
    const RingBuffer* source = nullptr;
    int sourceStart = 0;      // physical buffer index for local position 0
    int sourceLength = 0;     // loop region length; full buffer for live grains
};

class GrainEngine
{
public:
    static constexpr int poolSize = 32;
    static constexpr int windowSize = 4096;

    void prepare();            // builds the Hann table (allocation happens here only)
    void killAll() noexcept;
    // Stops full-buffer grains from `source`; region-scoped provisional Freeze
    // grains sharing the live RingBuffer are deliberately preserved.
    void killSource (const RingBuffer* source) noexcept;
    // 指定したスロットのグレインを、維持用も含めてすべて止める
    void killSlot (int slot) noexcept;
    // 指定したスロットのグレインのうち、from を読んでいるものの読み先を to に替える
    void retargetSlot (int slot, const RingBuffer* from, const RingBuffer* to) noexcept;

    // returns false when the pool is exhausted (PLAN §3.3: reject, not an error)
    bool spawn (const Grain& g) noexcept;

    // Accumulates one output sample from all active grains; advances their state.
    // Each grain reads from its own `source` (live ring or an active Freeze slot,
    // PLAN §3.7 / direction 0711_3), decided once at spawn time - renderAdd() no
    // longer takes a single shared ring reference. wowOffsetSamples is the shared
    // per-sample read-position offset owned by SporaEngine (PLAN §3.5 wow / direction
    // 0709_3 §2): it is added only to the read tap, never to the grain's own
    // advancing readPos, and every active grain shares the same value on a given
    // sample regardless of which buffer it reads from.
    // Template so S5 can swap the interpolator (PLAN §3.4).
    void renderAdd (float wowOffsetSamples, const float* freezeLevelGains,
                    float& outL, float& outR) noexcept;

    int activeCount() const noexcept          { return numActive; }
    int activeMaintenanceCount (int slot) const noexcept
    {
        return slot >= 0 && slot < (int) maintenanceCounts.size()
            ? maintenanceCounts[(size_t) slot] : 0;
    }
    juce::int64 totalSpawned() const noexcept { return spawned; }
    juce::int64 totalRejected() const noexcept{ return rejected; }
    juce::int64 totalReversed() const noexcept{ return reversed; }

private:
    float window (float phase01) const noexcept
    {
        const float x = phase01 * (float) windowSize;
        const int i = (int) x;
        const float frac = x - (float) i;
        return winTable[(size_t) i] + frac * (winTable[(size_t) (i + 1)] - winTable[(size_t) i]);
    }

    void deactivate (Grain& g) noexcept;

    std::array<Grain, poolSize> pool;
    std::vector<float> winTable;   // windowSize + 1 guard point
    int numActive = 0;
    std::array<int, 3> maintenanceCounts {};
    juce::int64 spawned = 0, rejected = 0, reversed = 0;
};

} // namespace spora
