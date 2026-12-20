#include "FreezeSlots.h"

namespace spora
{

void FreezeSlots::prepare (int lengthSamples, double sampleRate)
{
    fadeLengthSamples = juce::jmax (1, static_cast<int> (1.0 * sampleRate));   // PLAN §3.7,
                                                                     // direction 0712_1 §2
                                                                     // (0.7 s -> 1.0 s after the first
                                                                     // measurement: -60 dB over 0.7 s is
                                                                     // ~17 dB per 0.2 s window, right at
                                                                     // the smoothness gate and audibly
                                                                     // still too abrupt for the user's
                                                                      // "fade out" request)
    loopLengthSamples = juce::jlimit (1, lengthSamples,
                                      static_cast<int> (sampleRate));   // direction 0730_1: latest 1 s
    for (auto& s : slots)
    {
        s.buffer.prepare (lengthSamples);
        s.state = State::inactive;
        s.copyCursor = 0;
        s.head = 0;
        s.loopStart = 0;
        s.playbackOffset = 0;
        s.lastOn = false;
        s.fadeElapsed = 0;
    }
}

// Full, immediate reset (PLAN §3.7: "reset: 全スロット inactive+クリア(即時で
// 可)"). Not used by panic, which instead cascades the buffer clear across blocks
// via clearRange() below to stay within the RT clear budget - see
// SporaEngine::panic()'s handling in process().
void FreezeSlots::reset() noexcept
{
    for (auto& s : slots)
    {
        s.buffer.clear();
        s.state = State::inactive;
        s.copyCursor = 0;
        s.head = 0;
        s.loopStart = 0;
        s.playbackOffset = 0;
        s.lastOn = false;
        s.fadeElapsed = 0;
    }
}

// Block-rate ON/OFF edge detection (PLAN §3.7: "freeze1–3 の ON/OFF は
// plainValue のブロックレートなエッジ検出"). Safe/cheap to call unconditionally
// once per block per slot even when the value has not changed.
bool FreezeSlots::setSlotOn (int slotIdx, bool on, const RingBuffer& liveRing) noexcept
{
    auto& s = slots[static_cast<size_t> (slotIdx)];
    const bool wasOn = s.lastOn;
    s.lastOn = on;

    if (on && ! wasOn)
    {
        // Fresh ON edge: (re)start the copy from scratch. This also covers the
        // direction 0712_1 §2 "fading 中に再 ON されたら即 copying へ" case, since
        // a fading slot's lastOn was false and this branch fires unconditionally
        // on the false->true edge regardless of the state it interrupts.
        s.state = State::copying;
        s.copyCursor = 0;
        s.fadeElapsed = 0;
        s.loopStart = liveRing.wrap (liveRing.writeIndex() - loopLengthSamples);
        s.playbackOffset = 0;
        s.head = s.loopStart;
        return true;
    }
    else if (! on && wasOn)
    {
        // OFF edge (direction 0712_1 §2): a fully active slot fades out over
        // fadeLengthSamples rather than cutting off immediately. A slot still
        // mid-copy has no complete material worth fading - straight to inactive,
        // matching the pre-0712_1 behaviour for that case.
        if (s.state == State::active)
        {
            s.state = State::fading;
            s.fadeElapsed = 0;
        }
        else
        {
            s.state = State::inactive;
        }
    }

    return false;
}

// Advances the fade-out timer for one slot by 'numSamples' (PLAN §3.7, direction
// 0712_1 §2). No-op unless the slot is currently fading. Call once per block from
// SporaEngine::process(), alongside tickCopy(). Sample precision is not required
// (direction 0712_1: "fadeElapsed はブロックレートで加算") - the goal is a smooth
// ~1.0 s tail, not a sample-accurate deadline.
void FreezeSlots::tickFade (int slotIdx, int numSamples) noexcept
{
    auto& s = slots[static_cast<size_t> (slotIdx)];
    if (s.state != State::fading)
        return;

    s.fadeElapsed += numSamples;
    if (s.fadeElapsed >= fadeLengthSamples)
    {
        s.state = State::inactive;
        s.fadeElapsed = 0;
    }
}

// Advances the in-progress copy for one slot by up to copyChunkSamples samples,
// from the live ring at the same index range. No-op unless the slot is currently
// copying. Call once per block from SporaEngine::process().
void FreezeSlots::tickCopy (int slotIdx, const RingBuffer& liveRing) noexcept
{
    auto& s = slots[static_cast<size_t> (slotIdx)];
    if (s.state != State::copying)
        return;

    const int total = liveRing.length();
    const int remaining = total - s.copyCursor;
    const int n = remaining < copyChunkSamples ? remaining : copyChunkSamples;
    s.buffer.copyRangeFrom (liveRing, s.copyCursor, n);
    s.copyCursor += n;

    if (s.copyCursor >= total)
    {
        // The one-second loop and playback phase were fixed at the ON edge.
        // Keeping them unchanged makes the live-ring provisional read and the
        // completed slot-buffer read describe the same chronological loop.
        s.state = State::active;
        s.copyCursor = 0;
    }
}

// Audio-rate playback-head advance (direction 0730_1). Fixed three-slot loop,
// allocation-free and branch-only; call once per rendered sample.
void FreezeSlots::advancePlaybackHeads() noexcept
{
    for (auto& s : slots)
    {
        if (s.state == State::copying || s.state == State::active || s.state == State::fading)
        {
            if (++s.playbackOffset >= loopLengthSamples)
                s.playbackOffset = 0;
            s.head = s.buffer.wrap (s.loopStart + s.playbackOffset);
        }
    }
}

void FreezeSlots::stopNow (int slotIdx) noexcept
{
    auto& slot = slots[static_cast<size_t> (slotIdx)];
    slot.state = State::inactive;
    slot.copyCursor = 0;
    slot.fadeElapsed = 0;
    slot.lastOn = false;
}

void FreezeSlots::finishCopyNow (int slotIdx, const RingBuffer& liveRing) noexcept
{
    while (isCopying (slotIdx))
        tickCopy (slotIdx, liveRing);
}

// Panic (PLAN §3.8 amendment): all slots go inactive immediately (they stop being
// offered as grain sources right away, and any in-progress copy or fade-out is
// abandoned), but `lastOn` is deliberately left untouched. If it were cleared
// here, an engine-only caller retaining an "on" parameter could cause the
// next block-rate setSlotOn() to see a fresh OFF->ON edge and restart copying
// from the still-live ring. The plugin control wrapper resets its host-visible
// Freeze parameters before requesting Panic; Engine also stays safe on its own.
// Leaving `lastOn` as-is means no edge is seen until the user genuinely toggles
// the knob off and on again.
void FreezeSlots::deactivateAll() noexcept
{
    for (auto& s : slots)
    {
        s.state = State::inactive;
        s.copyCursor = 0;
        s.fadeElapsed = 0;
    }
}

} // namespace spora
