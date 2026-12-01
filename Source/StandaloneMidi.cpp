#include "StandaloneMidi.h"

namespace spora
{
thread_local const StandaloneMidi* StandaloneMidi::writer = nullptr;
StandaloneMidi::StandaloneMidi (SporaAudioProcessor& p, MidiDevices& d, juce::File f, bool runTimer, juce::PropertiesFile* legacy)
    : processor (p), deviceAccess (d), file (std::move (f))
{
    for (int i = 0; i < mapping::parameterCount; ++i)
    {
        parameters[i] = processor.apvts.getParameter (mapping::ids[i]);
        jassert (parameters[i] != nullptr);
        processor.apvts.addParameterListener (mapping::ids[i], this);
    }
    stateRevision = processor.getStateRevision();
    for (int i = 0; i < mapping::deviceCount; ++i) { receivers[i].owner = this; receivers[i].index = i; }
    if (! file.existsAsFile() && legacy != nullptr) migrateLegacy (*legacy);
    load();
    for (int i = 0; i < int (profiles.size()); ++i)
    {
        core.configure (profiles[i].bindings, i);
        if (profiles[i].id == selected) selectedIndex = i;
    }
    rearm();
    pollDevices();
    if (runTimer) startTimer (5);
}
StandaloneMidi::~StandaloneMidi()
{
    stopTimer();
    detach();
    for (int d = 0; d < int (profiles.size()); ++d) releaseHolds (d);
    for (int i = 0; i < mapping::parameterCount; ++i) processor.apvts.removeParameterListener (mapping::ids[i], this);
}
StandaloneMidi::Profile* StandaloneMidi::profile()
{
    for (auto& p : profiles) if (p.id == selected) return &p;
    return nullptr;
}
const StandaloneMidi::Profile* StandaloneMidi::profile() const
{
    for (const auto& p : profiles) if (p.id == selected) return &p;
    return nullptr;
}
void StandaloneMidi::detach()
{
    for (int i = 0; i < int (profiles.size()); ++i)
        if (receivers[i].attached) deviceAccess.detach (profiles[i].id, &receivers[i]);
}
void StandaloneMidi::attach()
{
    for (int i = 0; i < int (profiles.size()); ++i)
        if (receivers[i].attached) deviceAccess.attach (profiles[i].id, &receivers[i]);
}
void StandaloneMidi::configure (bool allDevices)
{
    if (! allDevices && selectedIndex >= 0) { releaseHolds (selectedIndex); core.configure (profile()->bindings, selectedIndex); }
    if (allDevices)
    {
        core.clear();
        for (int i = 0; i < mapping::targetCount; ++i) core.external (i, readTarget (i));
    }
    else if (selectedIndex >= 0)
    {
        std::array<float, mapping::targetCount> actual {};
        for (int i = 0; i < mapping::targetCount; ++i) actual[i] = readTarget (i);
        core.discardPending (selectedIndex, actual);
    }
    learnTarget = -1;
    ++revision;
}
void StandaloneMidi::selectDevice (const juce::String& id)
{
    if (id == selected) return;
    if (id.length() > 1024) return;
    if (id.isNotEmpty())
    {
        bool present = false;
        for (const auto& d : devices()) if (d.identifier == id) present = true;
        if (! present) return;
        bool known = false;
        for (const auto& p : profiles) if (p.id == id) known = true;
        if (! known && profiles.size() >= 16) { saveError = "Maximum 16 controller profiles reached"; return; }
    }
    detach();
    core.cancelLearn(); learnTarget = -1; ++revision;
    selected = id;
    if (selected.isNotEmpty() && profile() == nullptr) profiles.push_back ({ selected, mapping::emptyBindings() });
    selectedIndex = -1;
    for (int i = 0; i < int (profiles.size()); ++i) if (profiles[i].id == selected) selectedIndex = i;
    attach();
    pollDevices();
    save();
}
juce::Array<juce::MidiDeviceInfo> StandaloneMidi::devices()
{
    auto result = deviceAccess.list();
    for (int i = 0; i < int (profiles.size()); ++i)
    {
        bool present = false;
        for (const auto& d : result) if (d.identifier == profiles[i].id) present = true;
        if (! present) result.add ({ "Saved input " + juce::String (i + 1) + " (disconnected)", profiles[i].id });
    }
    return result;
}
void StandaloneMidi::pollDevices()
{
    const auto available = deviceAccess.list();
    std::array<bool, mapping::deviceCount> enabled {};
    bool changed = false;
    for (int i = 0; i < int (profiles.size()); ++i)
    {
        for (const auto& d : available)
            if (d.identifier == profiles[i].id) enabled[i] = deviceAccess.enabled (d.identifier);
        changed |= enabled[i] != receivers[i].attached;
    }
    if (changed)
    {
        detach();
        for (int i = 0; i < int (profiles.size()); ++i)
            if (receivers[i].attached && ! enabled[i]) releaseHolds (i);
        configure (true); // discard stale controls; never reopen a port
        for (int i = 0; i < int (profiles.size()); ++i)
        {
            receivers[i].attached = enabled[i];
        }
        attach();
    }
    connected = selectedIndex >= 0 && enabled[selectedIndex];
    connectionStatus = selected.isEmpty() ? ""
        : connected ? ""
        : "Enable this input in Audio/MIDI Settings";
}
void StandaloneMidi::rearm()
{
    detach();
    configure (true);
    attach();
}
void StandaloneMidi::learn (int target)
{
    if (! connected || target < 0 || target >= mapping::targetCount) return;
    detach(); configure(); learnTarget = target; core.beginLearn (selectedIndex, mapping::isSwitch (target) || target == mapping::panic); attach();
}
void StandaloneMidi::cancelLearn() { if (learnTarget >= 0) { detach(); configure(); attach(); } }
int StandaloneMidi::conflict() const
{
    if (learnTarget < 0 || candidate() == 0 || profile() == nullptr) return -1;
    const auto source = mapping::candidateBinding (candidate());
    for (int i = 0; i < mapping::targetCount; ++i)
        if (i != learnTarget && binding (i).channel == source.channel && binding (i).cc == source.cc && binding (i).note == source.note) return i;
    return -1;
}
bool StandaloneMidi::acceptLearn (bool replace)
{
    if (learnTarget < 0 || candidate() == 0 || profile() == nullptr) return false;
    const int other = conflict();
    if (other >= 0 && ! replace) return false;
    const auto source = mapping::candidateBinding (candidate());
    detach();
    if (other >= 0) profile()->bindings[other] = { 0, 0, mapping::defaultMode (other), false };
    const auto mode = profile()->bindings[learnTarget].mode;
    const int target = learnTarget;
    const bool wasPressed = (candidate() & (1 << 17)) != 0;
    profile()->bindings[target] = { source.channel, source.cc, mode, source.note };
    configure();
    if (wasPressed && (mapping::isSwitch (target) || target == mapping::panic)) core.suppressLearnPress (target, selectedIndex);
    attach(); save();
    return true;
}
void StandaloneMidi::clear (int target)
{
    if (profile() == nullptr || target < 0 || target >= mapping::targetCount) return;
    detach(); profile()->bindings[target] = { 0, 0, mapping::defaultMode (target), false }; configure(); attach(); save();
}
void StandaloneMidi::setMode (int target, mapping::Mode mode)
{
    if (profile() == nullptr || target < 0 || target >= mapping::targetCount) return;
    if (! mapping::validMode (target, mode, profile()->bindings[target].note) || mode == profile()->bindings[target].mode) return;
    detach(); profile()->bindings[target].mode = mode; configure(); attach(); save();
}
mapping::Binding StandaloneMidi::binding (int target) const
{
    return profile() != nullptr ? profile()->bindings[target] : mapping::Binding { 0, 0, mapping::defaultMode (target), false };
}
void StandaloneMidi::parameterChanged (const juce::String& id, float)
{
    if (writer == this) return;
    for (int i = 0; i < mapping::parameterCount; ++i)
        if (id == mapping::ids[i])
        {
            core.external (i, readTarget (i));
            if (i == 1 || i == 13) core.external (mapping::cloud, readTarget (mapping::cloud));
            if (i == 2 || i == 3) core.external (mapping::character, readTarget (mapping::character));
            break;
        }
}
void StandaloneMidi::Receiver::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{ owner->receive (index, message); }
void StandaloneMidi::receive (int device, const juce::MidiMessage& message)
{
    if (message.getRawDataSize() != 3) return;
    const auto* data = message.getRawData();
    if (data[1] > 127 || data[2] > 127) return;
    const int kind = data[0] & 0xf0, channel = (data[0] & 15) + 1;
    if (kind == 0xb0 && (data[1] == 120 || data[1] == 121 || data[1] == 123))
        core.releaseChannel (channel, device);
    else if (kind == 0xb0 || kind == 0x80 || kind == 0x90)
        core.receive (channel, data[1], kind == 0x80 ? 0 : data[2], device, kind != 0xb0);
}
void StandaloneMidi::pump()
{
    const auto state = processor.getStateRevision();
    if (state != stateRevision) { stateRevision = state; rearm(); }
    for (int i = 0; i < mapping::targetCount; ++i)
    {
        float value = 0;
        if (! core.take (i, value)) continue;
        if (i == mapping::panic) { processor.requestPanic(); continue; }
        if (i >= mapping::parameterCount) continue; // macros expand in Core before coalescing
        auto& p = *parameters[i];
        value = p.convertTo0to1 (p.convertFrom0to1 (value));
        if (value == p.getValue()) continue;
        juce::ScopedValueSetter<const StandaloneMidi*> scopedWriter (writer, this);
        p.beginChangeGesture(); p.setValueNotifyingHost (value); p.endChangeGesture();
    }
}
void StandaloneMidi::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (now >= nextPoll) { nextPoll = now + 1000.0; pollDevices(); }
    pump();
}

float StandaloneMidi::readTarget (int i) const
{
    if (i == mapping::cloud) return (readTarget (1) + readTarget (13)) * 0.5f;
    if (i == mapping::character) return (readTarget (2) + readTarget (3)) * 0.5f;
    if (i == mapping::panic) return 0;
    return parameters[i]->getValue();
}
void StandaloneMidi::releaseHolds (int device)
{
    for (int i = 0; i < mapping::parameterCount; ++i)
        if (core.ownsHold (i, device)) parameters[i]->setValueNotifyingHost (0.0f);
    core.resetPresses (device);
}
}
