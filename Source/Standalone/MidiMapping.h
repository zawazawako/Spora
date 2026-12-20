#pragma once
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace spora
{
inline float macroParameterValue (float start, float startMacro, float value) noexcept
{ return std::clamp (start + (value - startMacro), 0.0f, 1.0f); }
namespace mapping
{
inline constexpr int parameterCount = 25, cloud = 25, character = 26, panic = 27, targetCount = 28, deviceCount = 16;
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
inline bool isSwitch (int i) noexcept { return i >= 7 && i <= 10; }
enum class Mode { pickup, relative, hold, toggle, press };
struct Binding { int channel = 0, cc = 0; Mode mode = Mode::pickup; bool note = false; };
inline Mode defaultMode (int i) { return isSwitch (i) ? Mode::toggle : i == panic ? Mode::press : Mode::pickup; }
inline std::array<Binding, targetCount> emptyBindings()
{
    std::array<Binding, targetCount> result {};
    for (int i = 0; i < targetCount; ++i) result[i].mode = defaultMode (i);
    return result;
}
inline bool valid (Binding b) noexcept
{ return b.channel >= 1 && b.channel <= 16 && b.cc >= 0 && b.cc < (b.note ? 128 : 120); }
inline bool validMode (int i, Mode mode, bool note = false) noexcept
{
    if (i == panic) return mode == Mode::press;
    if (isSwitch (i)) return mode == Mode::hold || mode == Mode::toggle;
    return ! note && (mode == Mode::pickup || mode == Mode::relative);
}
inline int packCandidate (int channel, int number, bool note, bool down = false) noexcept
{ return (down ? 1 << 17 : 0) | (note ? 1 << 16 : 0) | (channel << 8) | (number + 1); }
inline Binding candidateBinding (int value) noexcept
{ return { (value >> 8) & 255, (value & 255) - 1, Mode::pickup, (value & (1 << 16)) != 0 }; }

// Adapted from VoxChord e55a78f. Receivers are serialised by AudioDeviceManager.
// Non-atomic state below belongs to those callbacks; edits require detaching all
// receivers synchronously. APVTS listeners only publish epoch-tagged atomics.
class Core
{
public:
    void configure (const std::array<Binding, targetCount>& bindings, int device = 0)
    {
        auto& d = devices[device]; d.bindings = bindings;
        for (auto& s : d.states) { s.previous = -1; s.caught = false; s.down = false; s.activeEpoch.store (0); }
        cancelLearn();
    }
    void discardPending (int device, const std::array<float, targetCount>& actual)
    {
        for (int i = 0; i < targetCount; ++i)
            if (targets[i].owner == device && targets[i].pending.exchange (0) != 0)
            { targets[i].current = actual[i]; resetOthers (i, -1); }
    }
    void clear()
    {
        cancelLearn();
        for (auto& t : targets) { t.pending.store (0); t.seen = 0; }
        for (auto& d : devices)
            for (auto& s : d.states) { s.previous = -1; s.caught = false; s.activeEpoch.store (0); }
        anchors = {};
    }
    void external (int i, float value) noexcept
    {
        auto& reference = targets[i].reference;
        uint32_t bits = 0; std::memcpy (&bits, &value, sizeof (bits));
        auto old = reference.load();
        while (! reference.compare_exchange_weak (old, (((old >> 32) + 1) << 32) | bits)) {}
    }
    void receive (int channel, int number, int value, int device = 0, bool note = false) noexcept
    {
        if (! valid ({ channel, number, Mode::pickup, note }) || value < 0 || value > 127) return;
        if (learning.load() == device)
        {
            if (note && (! learnAllowsNote || value == 0)) return;
            int empty = 0;
            candidate.compare_exchange_strong (empty, packCandidate (channel, number, note, note ? value > 0 : value >= 64));
            return;
        }
        auto& d = devices[device];
        int i = 0;
        for (; i < targetCount; ++i)
            if (d.bindings[i].channel == channel && d.bindings[i].cc == number && d.bindings[i].note == note) break;
        if (i == targetCount) return;
        sync (i);
        auto& t = targets[i];
        auto& s = d.states[i];
        const auto mode = d.bindings[i].mode;
        float next = t.current;
        if (isSwitch (i) || i == panic)
        {
            const bool down = note ? value > 0 : value >= 64;
            const bool rising = down && ! s.down;
            s.down = down;
            if (mode == Mode::hold) next = down ? 1.0f : 0.0f;
            else if (! rising) return;
            else if (i == panic) next = 1.0f;
            else next = t.current >= 0.5f ? 0.0f : 1.0f;
        }
        else if (mode == Mode::relative)
        {
            if (value == 0 || value == 64) return;
            next = std::clamp (t.current + float (value < 64 ? value : value - 128) / 127.0f, 0.0f, 1.0f);
        }
        else
        {
            const float physical = float (value) / 127.0f;
            if (! s.caught)
                s.caught = std::abs (physical - t.current) <= 0.5f / 127.0f
                    || (s.previous >= 0 && (s.previous - t.current) * (physical - t.current) <= 0);
            s.previous = physical;
            if (! s.caught) return;
            next = physical;
        }
        if (i == cloud || i == character)
        {
            const int index = i - cloud, a = i == cloud ? 1 : 2, b = i == cloud ? 13 : 3;
            sync (a); sync (b);
            auto& anchor = anchors[index];
            if (! anchor.valid || anchor.lastA != targets[a].current || anchor.lastB != targets[b].current)
                anchor = { targets[a].current, targets[b].current, t.current, 0, 0, true };
            publish (a, spora::macroParameterValue (anchor.a, anchor.centre, next), device);
            publish (b, spora::macroParameterValue (anchor.b, anchor.centre, next), device);
            anchor.lastA = targets[a].current; anchor.lastB = targets[b].current;
        }
        publish (i, next, device);
        // Basic controls invalidate the related macro anchor and Pickup.
        const int macro = i == 1 || i == 13 ? cloud : i == 2 || i == 3 ? character : -1;
        if (macro >= 0)
        {
            const int a = macro == cloud ? 1 : 2, b = macro == cloud ? 13 : 3;
            sync (a); sync (b); sync (macro);
            targets[macro].current = (targets[a].current + targets[b].current) * 0.5f;
            targets[macro].pending.store (0); anchors[macro - cloud].valid = false;
            resetOthers (macro, -1);
        }
    }
    // Called with receivers detached; only release a hold if this port still
    // owns the shared target. Never globally Panic when a mapping port disappears.
    bool ownsHold (int i, int device) const noexcept
    { return devices[device].bindings[i].mode == Mode::hold && devices[device].states[i].down && targets[i].owner == device; }
    void releaseChannel (int channel, int device) noexcept
    {
        for (int i = 0; i < targetCount; ++i)
            if (devices[device].bindings[i].channel == channel)
            {
                if (ownsHold (i, device)) { sync (i); publish (i, 0.0f, device); }
                devices[device].states[i].down = false;
            }
    }
    void suppressLearnPress (int i, int device) noexcept { devices[device].states[i].down = true; }
    void resetPresses (int device) noexcept { for (auto& s : devices[device].states) s.down = false; }
    bool take (int i, float& value) noexcept
    {
        const auto command = targets[i].pending.exchange (0);
        if (command == 0 || (command >> 32) != (targets[i].reference.load() >> 32)) return false;
        const auto bits = static_cast<uint32_t> (command);
        std::memcpy (&value, &bits, sizeof (value)); return true;
    }
    bool acquired (int i, int device = 0) const
    { return devices[device].states[i].activeEpoch.load() == static_cast<uint32_t> (targets[i].reference.load() >> 32); }
    void beginLearn (int device = 0, bool allowNote = false)
    { candidate.store (0); learnAllowsNote = allowNote; learning.store (device); }
    void cancelLearn() { learning.store (-1); candidate.store (0); }
    int getCandidate() const { return candidate.load(); }
private:
    struct State { std::atomic<uint32_t> activeEpoch { 0 }; bool caught = false, down = false; float previous = -1; };
    struct Device { std::array<Binding, targetCount> bindings {}; std::array<State, targetCount> states; };
    struct Target
    {
        std::atomic<uint64_t> reference { uint64_t (1) << 32 }, pending { 0 };
        uint32_t seen = 0; float current = 0; int owner = -1;
    };
    struct Anchor { float a = 0, b = 0, centre = 0, lastA = 0, lastB = 0; bool valid = false; };
    void sync (int i) noexcept
    {
        auto& t = targets[i]; const auto ref = t.reference.load();
        const auto epoch = static_cast<uint32_t> (ref >> 32);
        if (epoch != t.seen)
        {
            t.seen = epoch; const auto bits = static_cast<uint32_t> (ref);
            std::memcpy (&t.current, &bits, sizeof (t.current)); resetOthers (i, -1);
            if (i == cloud || i == character) anchors[i - cloud].valid = false;
        }
    }
    void publish (int i, float value, int device) noexcept
    {
        auto& t = targets[i];
        if (value != t.current) resetOthers (i, device);
        t.current = value; t.owner = device;
        uint32_t bits = 0; std::memcpy (&bits, &value, sizeof (bits));
        devices[device].states[i].activeEpoch.store (t.seen);
        t.pending.store ((uint64_t (t.seen) << 32) | bits);
    }
    void resetOthers (int target, int source) noexcept
    {
        for (int d = 0; d < deviceCount; ++d) if (d != source)
        { auto& s = devices[d].states[target]; s.caught = false; s.previous = -1; s.activeEpoch.store (0); }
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
