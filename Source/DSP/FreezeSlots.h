#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include "RingBuffer.h"

namespace spora
{

// Freeze snapshot slots (PLAN §3.7, direction 0711_3; fade-out added direction
// 0712_1 §2). Each of the 3 slots is a fixed-length buffer (same length as the live
// ring, allocated in prepare()) plus a moving playback "head" position and a small state
// machine (inactive / copying / active / fading).
//
// ON edge: state -> copying, copyCursor = 0. tickCopy() then advances the copy by up
// to copyChunkSamples (8192, PLAN §3.7's "32 KB/block") per call, split across
// blocks so a single block never pays for the whole ~768 KB (4 s * 48 kHz * 4 B)
// memcpy. While copying, the slot is NOT offered as a grain source (PLAN §3.7: "コピ
// ー完了までは live から読む") - fireGrains() only considers slots for which
// isSelectable() is true (active or fading). On completion, `head` snapshots the
// live ring's current write index, and state -> active. While active/fading the head
// advances at 1 sample/sample, turning the snapshot into a chronological tape loop
// instead of repeatedly re-triggering one static neighbourhood (direction 0730_1).
//
// OFF edge (direction 0712_1 §2): an active slot goes to `fading` instead of
// vanishing immediately - it keeps being offered as a grain source for
// fadeLengthSamples (~1.0 s, computed in prepare() from the sample rate), so
// SporaEngine::fireGrains() can ramp new grains sourced from it down to -60 dB by
// the fade deadline (exp() evaluated once at fire time, matching the pattern
// already used for Release's Held decay) instead of the readout cutting off
// mid-note. tickFade() advances fadeElapsed at block rate; a slot still mid-copy
// when OFF arrives has no complete material worth fading and goes straight to
// inactive, same as before 0712_1.
//
// Re-ON (OFF then ON again, including mid-fade): restarts the copy from scratch,
// overwriting whatever was there (PLAN §3.7: "再 ON: 再コピー(上書き)"; direction
// 0712_1 §2: "fading 中に再 ON されたら即 copying へ"). Grains still reading the old
// content mid-recopy will see a "seam" of old/new material - accepted for S4a,
// improved by the S5 crossfade.
//
// juce_audio_processors-free (PLAN §2.0). All allocation happens in prepare().
class FreezeSlots
{
public:
    static constexpr int numSlots = 3;
    static constexpr int copyChunkSamples = 8192;   // PLAN §3.7: ~32 KB/block/slot

    enum class State { inactive, copying, active, fading };

    void prepare (int lengthSamples, double sampleRate);

    void reset() noexcept;

    bool setSlotOn (int slotIdx, bool on, const RingBuffer& liveRing) noexcept;

    void tickFade (int slotIdx, int numSamples) noexcept;

    void tickCopy (int slotIdx, const RingBuffer& liveRing) noexcept;

    void advancePlaybackHeads() noexcept;


    // Copying is selectable too (direction 0730_2): until its destination buffer is
    // complete, SporaEngine reads the ON-edge-fixed loop directly from the live ring.
    bool isSelectable (int slotIdx) const noexcept
    {
        const auto st = slots[static_cast<size_t> (slotIdx)].state;
        return st == State::copying || st == State::active || st == State::fading;
    }

    // コピー中か再生中。フェード中は含まない
    bool isHolding (int slotIdx) const noexcept
    {
        const auto st = slots[static_cast<size_t> (slotIdx)].state;
        return st == State::copying || st == State::active;
    }

    bool isCopying (int slotIdx) const noexcept            { return slots[static_cast<size_t> (slotIdx)].state == State::copying; }
    bool isFading (int slotIdx) const noexcept             { return slots[static_cast<size_t> (slotIdx)].state == State::fading; }
    int  fadeElapsedSamples (int slotIdx) const noexcept   { return slots[static_cast<size_t> (slotIdx)].fadeElapsed; }
    int  fadeLengthSamplesTotal() const noexcept           { return fadeLengthSamples; }

    const RingBuffer& buffer (int slotIdx) const noexcept  { return slots[static_cast<size_t> (slotIdx)].buffer; }
    int headIndex (int slotIdx) const noexcept             { return slots[static_cast<size_t> (slotIdx)].head; }
    int loopStartIndex (int slotIdx) const noexcept        { return slots[static_cast<size_t> (slotIdx)].loopStart; }
    int playbackOffsetSamples (int slotIdx) const noexcept { return slots[static_cast<size_t> (slotIdx)].playbackOffset; }
    int loopLengthSamplesTotal() const noexcept             { return loopLengthSamples; }

    bool wasOn (int slotIdx) const noexcept { return slots[static_cast<size_t> (slotIdx)].lastOn; }
    void stopNow (int slotIdx) noexcept;

    void finishCopyNow (int slotIdx, const RingBuffer& liveRing) noexcept;

    void deactivateAll() noexcept;

    // Clears up to n samples starting at 'start' in one slot's buffer (used by
    // SporaEngine's panic split-clear cascade, which shares one 16384-sample/block
    // budget across ring -> slot1 -> slot2 -> slot3, PLAN §3.8 amendment).
    void clearRange (int slotIdx, int start, int n) noexcept
    {
        slots[static_cast<size_t> (slotIdx)].buffer.clearRange (start, n);
    }

private:
    struct Slot
    {
        RingBuffer buffer;
        State state = State::inactive;
        int copyCursor = 0;
        int head = 0;
        int loopStart = 0;
        int playbackOffset = 0;
        bool lastOn = false;
        int fadeElapsed = 0;   // samples since the active->fading edge (direction 0712_1 §2)
    };

    // Shared across all slots (not per-slot): the fade-out duration in samples,
    // computed once in prepare() from the sample rate (PLAN §3.7, direction 0712_1
    // §2: raised from 0.7 s to 1.0 s after measurement).
    int fadeLengthSamples = 1;
    int loopLengthSamples = 1;

    std::array<Slot, numSlots> slots;
};

} // namespace spora
