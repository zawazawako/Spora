#include "FreezeSlots.h"

namespace spora
{

// 各スロットのバッファを確保し、フェード長とループ長をサンプルレートから求める
void FreezeSlots::prepare (int lengthSamples, double sampleRate)
{
    fadeLengthSamples = juce::jmax (1, static_cast<int> (1.0 * sampleRate));   // 約 1 秒で -60 dB までフェードアウト
    loopLengthSamples = juce::jlimit (1, lengthSamples,
                                      static_cast<int> (sampleRate));          // 直近 1 秒をループ範囲にする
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

// 全スロットを即座に初期化してバッファを消す。Panic では使わず、分割クリアを使う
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

// ブロック単位で ON/OFF の立ち上がりと立ち下がりを検出し、新規 ON なら true を返す
bool FreezeSlots::setSlotOn (int slotIdx, bool on, const RingBuffer& liveRing) noexcept
{
    auto& s = slots[static_cast<size_t> (slotIdx)];
    const bool wasOn = s.lastOn;
    s.lastOn = on;

    if (on && ! wasOn)
    {
        // ON エッジ。フェード中の再 ON でも即座に新規コピーへ切り替える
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
        // 再生中のスロットはフェードアウトへ移し、コピー途中だったスロットはすぐ止める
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

// フェード中のスロットの経過時間をブロック長ぶん進める。サンプル精度までは不要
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

// コピー中のスロットを最大 copyChunkSamples 分だけライブのリングからコピーする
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
        // ループ開始位置と再生位相は ON エッジで固定済みなので変えない。
        // コピー中の暫定読み出しと完了後のスロット読み出しが同じループにつながる
        s.state = State::active;
        s.copyCursor = 0;
    }
}

// 有効なスロットの再生位置を 1 サンプル進める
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

// 指定したスロットを即座に止め、ON の記録も消す。処理再開時の整理で使う
void FreezeSlots::stopNow (int slotIdx) noexcept
{
    auto& slot = slots[static_cast<size_t> (slotIdx)];
    slot.state = State::inactive;
    slot.copyCursor = 0;
    slot.fadeElapsed = 0;
    slot.lastOn = false;
}

// コピー途中のスロットをその場で最後までコピーし切る
void FreezeSlots::finishCopyNow (int slotIdx, const RingBuffer& liveRing) noexcept
{
    while (isCopying (slotIdx))
        tickCopy (slotIdx, liveRing);
}

// Panic で全スロットを止める。lastOn はあえて残す。
// パラメータが ON のままエンジンだけ呼ばれたとき、次のブロックで再コピーが始まるのを防ぐため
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
