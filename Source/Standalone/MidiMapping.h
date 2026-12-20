#pragma once
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "DSP/SporaParams.h"

// Standalone の MIDI Mapping: コントローラーの CC とノートでパラメータを動かす
namespace spora
{
namespace mapping
{
// 割り当てられる対象。パラメータ 25 個のあとに、2 つの Macro と Panic が続く。
// deviceCount は割り当てを持てるデバイスの数
inline constexpr int parameterCount = numParams, cloud = parameterCount, character = parameterCount + 1,
                     panic = parameterCount + 2, targetCount = parameterCount + 3, deviceCount = 16;
// ids はパラメータ ID で、設定ファイルにもこの名前で保存する。names は画面の表示名。
// 並びは ParamIndex と同じにする
inline constexpr const char* ids[] = {
    "clock", "blur", "age", "feed", "spread", "mix", "pitch",
    "freeze1", "freeze2", "freeze3", "monoOut", "inputGain", "outputGain", "haze",
    "chance", "clockSync", "syncDiv", "bpm", "clockRand", "decay", "release",
    "freeze1Level", "freeze2Level", "freeze3Level", "inputSource",
    "macro.cloud", "macro.character", "command.panic"
};
inline constexpr const char* names[] = {
    "Clock", "Blur", "Age", "Feed", "Spread", "Mix", "Pitch",
    "Freeze 1", "Freeze 2", "Freeze 3", "Mono Out", "Input", "Output", "Haze",
    "Chance", "Sync", "Div", "BPM", "Rand", "Decay", "Release",
    "Freeze 1 Level", "Freeze 2 Level", "Freeze 3 Level", "Input Source",
    "Cloud (macro)", "Character (macro)", "Panic"
};
static_assert (std::size (ids) == targetCount && std::size (names) == targetCount);

// Freeze 1〜3 と Mono Out は On/Off のスイッチ
inline bool isSwitch (int i) noexcept
{
    return i >= pFreeze1 && i <= pMonoOut;
}

// pickup は画面の Absolute。ノブが今の値に追いつくまで反映しない。relative はエンコーダーの増減。
// hold は押している間だけ On、toggle は押すたびに切り替える。press は Panic 用で、押したときに 1 回動く
enum class Mode { pickup, relative, hold, toggle, press };

// 1 つの対象への割り当て。channel が 0 なら割り当てなし。note が true なら cc はノート番号
struct Binding
{
    int channel = 0, cc = 0;
    Mode mode = Mode::pickup;
    bool note = false;
};

inline Mode defaultMode (int i)
{
    return isSwitch (i) ? Mode::toggle : i == panic ? Mode::press : Mode::pickup;
}

inline std::array<Binding, targetCount> emptyBindings()
{
    std::array<Binding, targetCount> result {};
    for (int i = 0; i < targetCount; ++i)
        result[i].mode = defaultMode (i);
    return result;
}

// チャンネル 1〜16。CC は 0〜119 で、120 以上はチャンネルモードのメッセージなので使わない。ノートは 0〜127
inline bool valid (Binding b) noexcept
{
    return b.channel >= 1 && b.channel <= 16 && b.cc >= 0 && b.cc < (b.note ? 128 : 120);
}

// 対象とモードの組み合わせが使えるか。ノートはスイッチと Panic にだけ割り当てられる
inline bool validMode (int i, Mode mode, bool note = false) noexcept
{
    if (i == panic)
        return mode == Mode::press;
    if (isSwitch (i))
        return mode == Mode::hold || mode == Mode::toggle;
    return ! note && (mode == Mode::pickup || mode == Mode::relative);
}

// Learn の候補を 1 つの int に詰める。0 は候補なしの意味なので、番号に 1 を足す
inline int packCandidate (int channel, int number, bool note, bool down = false) noexcept
{
    return (down ? 1 << 17 : 0) | (note ? 1 << 16 : 0) | (channel << 8) | (number + 1);
}

// packCandidate() で詰めた値から割り当てを取り出す
inline Binding candidateBinding (int value) noexcept
{
    return { (value >> 8) & 255, (value & 255) - 1, Mode::pickup, (value & (1 << 16)) != 0 };
}

// 受け取った CC とノートを、パラメータの値に変える。Stolon の MIDI Mapping をもとにしている。
// MIDI Mapping 以外でパラメータが変わるたびに世代 (epoch) を進め、それより前の値は反映しない。
// AudioDeviceManager はすべての入力のコールバックを直列に呼ぶ。atomic でない状態は、そのコールバックのもの。
// receive 以外から割り当てや受信側の状態を変えるときは、先に受信をすべて止める。
// APVTS のリスナーは、世代つきの atomic に書くだけ
class Core
{
public:
    // デバイスの割り当てを設定し、そのデバイスの pickup と押下の状態を消す
    void configure (const std::array<Binding, targetCount>& bindings, int device = 0)
    {
        auto& d = devices[device];
        d.bindings = bindings;
        for (auto& s : d.states)
        {
            s.previous = -1;
            s.caught = false;
            s.down = false;
            s.activeEpoch.store (0);
        }
        cancelLearn();
    }

    // このデバイスが動かしてまだ反映されていない値を捨て、その対象は今の値から pickup し直す。
    // ほかのデバイスが動かしている対象には触れない。受信をすべて止めてから呼ぶ
    void discardPending (int device, const std::array<float, targetCount>& actual)
    {
        for (int i = 0; i < targetCount; ++i)
            if (targets[i].owner == device && targets[i].pending.exchange (0) != 0)
            {
                targets[i].current = actual[i];
                resetOthers (i, -1);
            }
    }

    // 反映待ちの値、全デバイスの pickup の状態、Macro の基準を消す
    void clear()
    {
        cancelLearn();
        for (auto& t : targets)
        {
            t.pending.store (0);
            t.seen = 0;
        }
        for (auto& d : devices)
            for (auto& s : d.states)
            {
                s.previous = -1;
                s.caught = false;
                s.activeEpoch.store (0);
            }
        anchors = {};
    }

    // MIDI Mapping 以外でパラメータが変わったときに呼ぶ。世代を 1 つ進め、新しい値を記録する。
    // 別々のスレッドから同時に呼ばれても世代を取りこぼさないよう、CAS で書く
    void external (int i, float value) noexcept
    {
        auto& reference = targets[i].reference;
        uint32_t bits = 0;
        std::memcpy (&bits, &value, sizeof (bits));
        auto old = reference.load();
        while (! reference.compare_exchange_weak (old, (((old >> 32) + 1) << 32) | bits)) {}
    }

    // MIDI 入力のコールバックから呼ぶ。CC かノート 1 つを処理し、新しい値を pending に置く
    void receive (int channel, int number, int value, int device = 0, bool note = false) noexcept
    {
        if (! valid ({ channel, number, Mode::pickup, note }) || value < 0 || value > 127)
            return;

        // Learn 中は、最初に来たものだけを候補として記録する
        if (learning.load() == device)
        {
            if (note && (! learnAllowsNote || value == 0))
                return;
            int empty = 0;
            candidate.compare_exchange_strong (empty, packCandidate (channel, number, note, note ? value > 0 : value >= 64));
            return;
        }
        // 割り当てられた対象を探す
        auto& d = devices[device];
        int i = 0;
        for (; i < targetCount; ++i)
            if (d.bindings[i].channel == channel && d.bindings[i].cc == number && d.bindings[i].note == note)
                break;
        if (i == targetCount)
            return;
        sync (i);
        auto& t = targets[i];
        auto& s = d.states[i];
        const auto mode = d.bindings[i].mode;
        float next = t.current;

        // スイッチと Panic: hold は押している間だけ 1。ほかは押した瞬間にだけ動く
        if (isSwitch (i) || i == panic)
        {
            const bool down = note ? value > 0 : value >= 64;
            const bool rising = down && ! s.down;
            s.down = down;
            if (mode == Mode::hold)
                next = down ? 1.0f : 0.0f;
            else if (! rising)
                return;
            else if (i == panic)
                next = 1.0f;
            else
                next = t.current >= 0.5f ? 0.0f : 1.0f;
        }
        // relative: 1〜63 で増やし、65〜127 で減らす
        else if (mode == Mode::relative)
        {
            if (value == 0 || value == 64)
                return;
            next = std::clamp (t.current + static_cast<float> (value < 64 ? value : value - 128) / 127.0f, 0.0f, 1.0f);
        }
        // pickup: ノブの位置が今の値に追いつくか、今の値をまたいだら反映を始める
        else
        {
            const float physical = static_cast<float> (value) / 127.0f;
            if (! s.caught)
                s.caught = std::abs (physical - t.current) <= 0.5f / 127.0f
                    || (s.previous >= 0 && (s.previous - t.current) * (physical - t.current) <= 0);
            s.previous = physical;
            if (! s.caught)
                return;
            next = physical;
        }

        // Macro: 動かし始めた時点の 2 つのパラメータの値を基準に、Macro の変化分を足す。
        // ほかから 2 つの値が変わっていたら、基準を取り直す
        if (i == cloud || i == character)
        {
            const int index = i - cloud, a = i == cloud ? pBlur : pAge, b = i == cloud ? pHaze : pFeed;
            sync (a);
            sync (b);
            auto& anchor = anchors[index];
            if (! anchor.valid || anchor.lastA != targets[a].current || anchor.lastB != targets[b].current)
                anchor = { targets[a].current, targets[b].current, t.current, 0, 0, true };
            publish (a, spora::macroParameterValue (anchor.a, anchor.centre, next), device);
            publish (b, spora::macroParameterValue (anchor.b, anchor.centre, next), device);
            anchor.lastA = targets[a].current;
            anchor.lastB = targets[b].current;
        }
        publish (i, next, device);

        // Macro の対象のパラメータを直接動かしたら、Macro の値を 2 つの平均にし直し、基準と pickup を消す
        const int macro = i == pBlur || i == pHaze ? cloud : i == pAge || i == pFeed ? character : -1;
        if (macro >= 0)
        {
            const int a = macro == cloud ? pBlur : pAge, b = macro == cloud ? pHaze : pFeed;
            sync (a);
            sync (b);
            sync (macro);
            targets[macro].current = (targets[a].current + targets[b].current) * 0.5f;
            targets[macro].pending.store (0);
            anchors[macro - cloud].valid = false;
            resetOthers (macro, -1);
        }
    }

    // このデバイスの hold が押されたままで、その対象をまだこのデバイスが動かしているか
    bool ownsHold (int i, int device) const noexcept
    {
        return devices[device].bindings[i].mode == Mode::hold && devices[device].states[i].down && targets[i].owner == device;
    }

    // デバイスやチャンネルが外れたときに、押されたままの hold を離す。受信を止めてから呼ぶ。
    // ほかのデバイスが動かしている対象には触れない。デバイスが消えても Panic はしない
    void releaseChannel (int channel, int device) noexcept
    {
        for (int i = 0; i < targetCount; ++i)
            if (devices[device].bindings[i].channel == channel)
            {
                if (ownsHold (i, device))
                {
                    sync (i);
                    publish (i, 0.0f, device);
                }
                devices[device].states[i].down = false;
            }
    }

    // Learn に使った押下で、そのまま切り替わらないようにする
    void suppressLearnPress (int i, int device) noexcept
    {
        devices[device].states[i].down = true;
    }

    void resetPresses (int device) noexcept
    {
        for (auto& s : devices[device].states)
            s.down = false;
    }

    // 反映待ちの値を 1 つ取り出す。そのあとに外から世代が進んでいたら捨てる
    bool take (int i, float& value) noexcept
    {
        const auto command = targets[i].pending.exchange (0);
        if (command == 0 || (command >> 32) != (targets[i].reference.load() >> 32))
            return false;
        const auto bits = static_cast<uint32_t> (command);
        std::memcpy (&value, &bits, sizeof (value));
        return true;
    }

    // このデバイスが、今の世代でこの対象を動かしたか
    bool acquired (int i, int device = 0) const
    {
        return devices[device].states[i].activeEpoch.load() == static_cast<uint32_t> (targets[i].reference.load() >> 32);
    }

    // Learn を始める。allowNote が true なら、ノートも候補にする
    void beginLearn (int device = 0, bool allowNote = false)
    {
        candidate.store (0);
        learnAllowsNote = allowNote;
        learning.store (device);
    }

    void cancelLearn()
    {
        learning.store (-1);
        candidate.store (0);
    }

    int getCandidate() const
    {
        return candidate.load();
    }

private:
    // デバイスごと、対象ごとの受信の状態
    struct State
    {
        std::atomic<uint32_t> activeEpoch { 0 };
        bool caught = false, down = false;
        float previous = -1;
    };

    struct Device
    {
        std::array<Binding, targetCount> bindings {};
        std::array<State, targetCount> states;
    };

    // reference は外から来た値、pending は反映待ちの値。どちらも上位 32 ビットが世代、下位 32 ビットが float のビット。
    // current と seen は受信側が見ている値と世代。owner は最後に動かしたデバイス
    struct Target
    {
        std::atomic<uint64_t> reference { static_cast<uint64_t> (1) << 32 }, pending { 0 };
        uint32_t seen = 0;
        float current = 0;
        int owner = -1;
    };

    // Macro の基準。a と b は動かし始めた時点の 2 つのパラメータ、centre はそのときの Macro の値。
    // lastA と lastB は最後に書いた値で、ほかから変わったかを見るのに使う
    struct Anchor
    {
        float a = 0, b = 0, centre = 0, lastA = 0, lastB = 0;
        bool valid = false;
    };

    // 外から値が変わっていたら、その値を取り込み、pickup をやり直させる
    void sync (int i) noexcept
    {
        auto& t = targets[i];
        const auto ref = t.reference.load();
        const auto epoch = static_cast<uint32_t> (ref >> 32);
        if (epoch != t.seen)
        {
            t.seen = epoch;
            const auto bits = static_cast<uint32_t> (ref);
            std::memcpy (&t.current, &bits, sizeof (t.current));
            resetOthers (i, -1);
            if (i == cloud || i == character)
                anchors[i - cloud].valid = false;
        }
    }

    // 新しい値を pending に置く。値が変わったら、ほかのデバイスの pickup をやり直させる
    void publish (int i, float value, int device) noexcept
    {
        auto& t = targets[i];
        if (value != t.current)
            resetOthers (i, device);
        t.current = value;
        t.owner = device;
        uint32_t bits = 0;
        std::memcpy (&bits, &value, sizeof (bits));
        devices[device].states[i].activeEpoch.store (t.seen);
        t.pending.store ((static_cast<uint64_t> (t.seen) << 32) | bits);
    }

    // source 以外のデバイスの、この対象の pickup の状態を消す。source が -1 ならすべて
    void resetOthers (int target, int source) noexcept
    {
        for (int d = 0; d < deviceCount; ++d)
            if (d != source)
            {
                auto& s = devices[d].states[target];
                s.caught = false;
                s.previous = -1;
                s.activeEpoch.store (0);
            }
    }

    static_assert (std::atomic<uint64_t>::is_always_lock_free);
    std::array<Target, targetCount> targets;
    std::array<Device, deviceCount> devices;
    std::array<Anchor, 2> anchors;
    std::atomic<int> learning { -1 }, candidate { 0 };
    bool learnAllowsNote = false;
};
}
}
