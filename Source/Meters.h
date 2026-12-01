#pragma once

#include <atomic>

namespace spora
{

// audio -> GUI snapshot, atomics only (PLAN §0 rule 5 / §4).
struct Meters
{
    std::atomic<float> inPeak   { 0.0f };
    std::atomic<float> outPeakL { 0.0f };
    std::atomic<float> outPeakR { 0.0f };
    std::atomic<bool>  clip     { false };

    void updatePeak (std::atomic<float>& slot, float blockPeak) noexcept
    {
        float current = slot.load (std::memory_order_relaxed);
        // decay handled GUI-side; audio side only raises then lets GUI consume
        if (blockPeak > current)
            slot.store (blockPeak, std::memory_order_relaxed);
    }
};

} // namespace spora
