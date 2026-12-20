#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include "RingBuffer.h"

namespace spora
{

// Freeze のスナップショット用スロット。3 スロット分のバッファと状態機械を持つ。
// ON のエッジで直近 1 秒のループ範囲を決め、数ブロックに分けてライブのリングからコピーする。
// コピー中もライブのリングから同じ範囲を読み、OFF にすると約 1 秒かけてフェードアウトする。
// バッファの確保は prepare() だけで行う
class FreezeSlots
{
public:
    static constexpr int numSlots = 3;
    static constexpr int copyChunkSamples = 8192;   // 1 ブロックあたり約 32 KB ずつコピーする

    enum class State { inactive, copying, active, fading };

    void prepare (int lengthSamples, double sampleRate);
    void reset() noexcept;
    bool setSlotOn (int slotIdx, bool on, const RingBuffer& liveRing) noexcept;
    void tickFade (int slotIdx, int numSamples) noexcept;
    void tickCopy (int slotIdx, const RingBuffer& liveRing) noexcept;
    void advancePlaybackHeads() noexcept;

    // コピー中、再生中、フェード中のいずれもグレインの読み先候補になる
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
    int  headIndex (int slotIdx) const noexcept            { return slots[static_cast<size_t> (slotIdx)].head; }
    int  loopStartIndex (int slotIdx) const noexcept       { return slots[static_cast<size_t> (slotIdx)].loopStart; }
    int  playbackOffsetSamples (int slotIdx) const noexcept { return slots[static_cast<size_t> (slotIdx)].playbackOffset; }
    int  loopLengthSamplesTotal() const noexcept           { return loopLengthSamples; }

    bool wasOn (int slotIdx) const noexcept                { return slots[static_cast<size_t> (slotIdx)].lastOn; }
    void stopNow (int slotIdx) noexcept;
    void finishCopyNow (int slotIdx, const RingBuffer& liveRing) noexcept;
    void deactivateAll() noexcept;

    // 指定したスロットのバッファの一部を 0 にする。Panic 時の分割クリアで使う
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
        int fadeElapsed = 0;   // フェード開始からの経過サンプル数
    };

    int fadeLengthSamples = 1;   // フェードアウトの長さ。全スロット共通
    int loopLengthSamples = 1;   // ループ区間の長さ。直近 1 秒

    std::array<Slot, numSlots> slots;
};

} // namespace spora
