#pragma once

#include <limits>

namespace spora
{

// Freeze and Release=1 can sustain without a finite upper bound. Report the
// maximum possible tail, not the tail implied by the current parameter state.
// JUCE's VST3 wrapper maps positive infinity to Vst::kInfiniteTail.
constexpr double reportedTailLengthSeconds() noexcept
{
    return std::numeric_limits<double>::infinity();
}

} // namespace spora
