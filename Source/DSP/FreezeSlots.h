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

    void prepare (int lengthSamples, double sampleRate)
    {
        fadeLengthSamples = juce::jmax (1, (int) (1.0 * sampleRate));   // PLAN §3.7,
                                                                         // direction 0712_1 §2
                                                                         // (0.7 s -> 1.0 s after the first
                                                                         // measurement: -60 dB over 0.7 s is
                                                                         // ~17 dB per 0.2 s window, right at
                                                                         // the smoothness gate and audibly
                                                                         // still too abrupt for the user's
                                                                          // "fade out" request)
        loopLengthSamples = juce::jlimit (1, lengthSamples,
                                          (int) sampleRate);   // direction 0730_1: latest 1 s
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
    void reset() noexcept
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
    bool setSlotOn (int slotIdx, bool on, const RingBuffer& liveRing) noexcept
    {
        auto& s = slots[(size_t) slotIdx];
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
    void tickFade (int slotIdx, int numSamples) noexcept
    {
        auto& s = slots[(size_t) slotIdx];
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
    void tickCopy (int slotIdx, const RingBuffer& liveRing) noexcept
    {
        auto& s = slots[(size_t) slotIdx];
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
    void advancePlaybackHeads() noexcept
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

    bool isActive (int slotIdx) const noexcept             { return slots[(size_t) slotIdx].state == State::active; }

    // Copying is selectable too (direction 0730_2): until its destination buffer is
    // complete, SporaEngine reads the ON-edge-fixed loop directly from the live ring.
    bool isSelectable (int slotIdx) const noexcept
    {
        const auto st = slots[(size_t) slotIdx].state;
        return st == State::copying || st == State::active || st == State::fading;
    }

    bool isCopying (int slotIdx) const noexcept            { return slots[(size_t) slotIdx].state == State::copying; }
    bool isFading (int slotIdx) const noexcept             { return slots[(size_t) slotIdx].state == State::fading; }
    int  fadeElapsedSamples (int slotIdx) const noexcept   { return slots[(size_t) slotIdx].fadeElapsed; }
    int  fadeLengthSamplesTotal() const noexcept           { return fadeLengthSamples; }

    const RingBuffer& buffer (int slotIdx) const noexcept  { return slots[(size_t) slotIdx].buffer; }
    int headIndex (int slotIdx) const noexcept             { return slots[(size_t) slotIdx].head; }
    int loopStartIndex (int slotIdx) const noexcept        { return slots[(size_t) slotIdx].loopStart; }
    int playbackOffsetSamples (int slotIdx) const noexcept { return slots[(size_t) slotIdx].playbackOffset; }
    int loopLengthSamplesTotal() const noexcept             { return loopLengthSamples; }

    bool wasOn (int slotIdx) const noexcept { return slots[static_cast<size_t> (slotIdx)].lastOn; }
    void stopNow (int slotIdx) noexcept
    {
        auto& slot = slots[static_cast<size_t> (slotIdx)];
        slot.state = State::inactive;
        slot.copyCursor = 0;
        slot.fadeElapsed = 0;
        slot.lastOn = false;
    }

    void finishCopyNow (int slotIdx, const RingBuffer& liveRing) noexcept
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
    void deactivateAll() noexcept
    {
        for (auto& s : slots)
        {
            s.state = State::inactive;
            s.copyCursor = 0;
            s.fadeElapsed = 0;
        }
    }

    // Clears up to n samples starting at 'start' in one slot's buffer (used by
    // SporaEngine's panic split-clear cascade, which shares one 16384-sample/block
    // budget across ring -> slot1 -> slot2 -> slot3, PLAN §3.8 amendment).
    void clearRange (int slotIdx, int start, int n) noexcept
    {
        slots[(size_t) slotIdx].buffer.clearRange (start, n);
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
