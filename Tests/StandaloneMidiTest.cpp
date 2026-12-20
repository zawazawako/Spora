#include "Standalone/MidiMappingPanel.h"
#include <cstdio>
#include <thread>
#include <mutex>
#if defined (_MSC_VER) && defined (_DEBUG)
#include <crtdbg.h>
#endif
namespace
{
int failures = 0;
void check (bool ok, const char* name) { std::printf ("%s %s\n", ok ? "PASS" : "FAIL", name); if (! ok) ++failures; }
bool near (float a, float b) { return std::abs (a - b) < 0.00001f; }
struct FakeDevices final : spora::MidiDevices
{
    juce::Array<juce::MidiDeviceInfo> available { juce::MidiDeviceInfo { "Keyboard", "A" }, juce::MidiDeviceInfo { "Other", "B" } };
    juce::StringArray active { "A", "B" };
    bool fail = false;
    int opens = 0, closes = 0;
    std::array<juce::MidiInputCallback*, 2> callbacks {};
    bool hasCallbacks() const { return callbacks[0] != nullptr || callbacks[1] != nullptr; }
    std::mutex dispatch;
    juce::Array<juce::MidiDeviceInfo> list() override { return available; }
    bool enabled (const juce::String& id) override { return active.contains (id); }
    void enable (const juce::String& id, bool on)
    {
        if (on) { ++opens; if (! fail) active.addIfNotAlreadyThere (id); }
        else { ++closes; active.removeString (id); }
    }
    void attach (const juce::String& id, juce::MidiInputCallback* cb) override { std::lock_guard<std::mutex> lock (dispatch); callbacks[id == "A" ? 0 : 1] = cb; }
    void detach (const juce::String& id, juce::MidiInputCallback*) override { std::lock_guard<std::mutex> lock (dispatch); callbacks[id == "A" ? 0 : 1] = nullptr; }
    void note (int number, int value, const char* port = "A")
    {
        const auto message = juce::MidiMessage::noteOn (1, number, juce::uint8 (value));
        std::lock_guard<std::mutex> lock (dispatch);
        if (auto* callback = callbacks[port[0] == 'A' ? 0 : 1]) callback->handleIncomingMidiMessage (nullptr, message);
    }
    void send (int cc, int value, int channel = 1, const char* port = "A")
    {
        const auto message = juce::MidiMessage::controllerEvent (channel, cc, value);
        std::lock_guard<std::mutex> lock (dispatch);
        if (auto* callback = callbacks[port[0] == 'A' ? 0 : 1]) callback->handleIncomingMidiMessage (nullptr, message);
    }
};

void bind (spora::StandaloneMidi& m, FakeDevices& d, int i, int cc)
{ m.learn (i); d.send (cc, 64, 1, m.selectedDevice().toRawUTF8()); check (m.acceptLearn (false), "Learn accepted"); }
#if defined (_MSC_VER) && defined (_DEBUG)
thread_local bool observe = false;
thread_local int allocations = 0;
int __cdecl allocationHook (int, void*, size_t, int type, long, const unsigned char*, int)
{ if (observe && type != _CRT_BLOCK) ++allocations; return 1; }
#endif
void timingTest (SporaAudioProcessor& processor, FakeDevices& devices, const juce::File& file)
{
    spora::StandaloneMidi midi (processor, devices, file);
    midi.selectDevice ("A"); midi.setMode (0, spora::mapping::Mode::relative); bind (midi, devices, 0, 10);
    auto* p = processor.apvts.getParameter ("clock"); p->setValueNotifyingHost (.5f);
   #if defined (_MSC_VER) && defined (_DEBUG)
    const auto previous = _CrtSetAllocHook (allocationHook); observe = true;
    for (int i = 0; i < 10000; ++i) devices.send (10, (i & 1) ? 1 : 127);
    observe = false; _CrtSetAllocHook (previous);
    check (allocations == 0, "receiver performs no CRT heap operations");
   #endif
    midi.pump();
    struct Probe final : juce::MultiTimer, juce::AudioProcessorValueTreeState::Listener
    {
        explicit Probe (FakeDevices& d) : devices (d) {}
        FakeDevices& devices;
        double sent = 0;
        int tick = 0, count = 0;
        std::array<double, 40> delays {};
        void timerCallback (int id) override
        {
            if (id == 2) { juce::MessageManager::getInstance()->stopDispatchLoop(); return; }
            sent = juce::Time::getMillisecondCounterHiRes(); devices.send (10, (++tick & 1) ? 1 : 127);
        }
        void parameterChanged (const juce::String&, float) override
        {
            if (count < int (delays.size())) delays[count++] = juce::Time::getMillisecondCounterHiRes() - sent;
            if (count == int (delays.size())) juce::MessageManager::getInstance()->stopDispatchLoop();
        }
    } probe (devices);
    processor.apvts.addParameterListener ("clock", &probe);
    probe.startTimer (1, 11); probe.startTimer (2, 5000);
    juce::MessageManager::getInstance()->runDispatchLoop();
    probe.stopTimer (1); probe.stopTimer (2);
    processor.apvts.removeParameterListener ("clock", &probe);
    check (probe.count >= 20, "real message loop delivers MIDI changes through timer");
    if (probe.count > 0)
    {
        std::sort (probe.delays.begin(), probe.delays.begin() + probe.count);
        std::printf ("METRIC MIDI -> APVTS (synthetic): median %.3f p95 %.3f max %.3f ms\n",
            probe.delays[probe.count / 2], probe.delays[(probe.count - 1) * 95 / 100], probe.delays[probe.count - 1]);
    }
}
}
int testStandaloneMidi()
{
    using namespace spora;
    using namespace spora::mapping;
    failures = 0;
    auto processor = std::make_unique<SporaAudioProcessor>();
    FakeDevices d;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("Spora-midi-multi-tests", "");
    dir.createDirectory();
    const auto file = dir.getChildFile ("mapping.xml");
    auto* p = processor->apvts.getParameter ("clock");
    {
        StandaloneMidi m (*processor, d, dir.getChildFile ("panic.xml"), false);
        m.selectDevice ("A");
        bind (m, d, 7, 40); // Freeze Toggle
        bind (m, d, panic, 41);
        d.send (40, 0); d.send (41, 0); m.pump();
        d.send (40, 127); m.pump();
        check (processor->apvts.getParameter ("freeze1")->getValue() == 1.0f,
               "MIDI Toggle arms Freeze before Panic");
        d.send (41, 127); m.pump();
        check (processor->apvts.getParameter ("freeze1")->getValue() == 0.0f,
               "MIDI Panic resets Freeze with no editor");
        d.send (40, 0); d.send (40, 127); m.pump();
        check (processor->apvts.getParameter ("freeze1")->getValue() == 1.0f,
               "First new Toggle after Panic re-arms Freeze");
        m.setMode (7, Mode::hold);
        d.send (40, 127); m.pump();
        d.send (41, 0); d.send (41, 127); m.pump();
        check (processor->apvts.getParameter ("freeze1")->getValue() == 0.0f,
               "Panic also clears an active MIDI Hold");
        d.send (40, 0); m.pump();
        d.send (40, 127); m.pump();
        check (processor->apvts.getParameter ("freeze1")->getValue() == 1.0f,
               "New Hold press after Panic re-arms Freeze");
        processor->requestPanic();
    }
    {
        FakeDevices inactive;
        inactive.active.clear();
        StandaloneMidi m (*processor, inactive, dir.getChildFile ("inactive.xml"), false);
        m.selectDevice ("A"); m.learn (0);
        check (!m.isConnected() && m.learningTarget() == -1,
               "Selecting a disabled port cannot arm Learn");
        inactive.enable ("A", true); m.pollDevices(); m.learn (0);
        inactive.send (48, 64);
        check (m.isConnected() && m.learningTarget() == 0 && m.acceptLearn (false),
               "Enabling input after selection restores Learn without restart");
    }
    {
        StandaloneMidi m (*processor, d, file, false);
        m.selectDevice ("A");
        for (int i = 0; i < parameterCount; ++i)
        {
            auto* parameter = processor->apvts.getParameter (ids[i]);
            parameter->setValueNotifyingHost (.5f); const float before = parameter->getValue();
            bind (m, d, i, i + 20); m.pump();
            check (parameter->getValue() == before, "Learn event preserves parameter");
            if (isSwitch (i)) m.setMode (i, Mode::hold);
            d.send (i + 20, 0); d.send (i + 20, 127); m.pump();
            check (parameter->getValue() == 1, "all parameter high endpoints");
            d.send (i + 20, 0); m.pump();
            check (parameter->getValue() == 0, "all parameter low endpoints");
        }
        m.setMode (0, Mode::relative); bind (m, d, 0, 48);
        m.selectDevice ("B"); m.setMode (0, Mode::relative); bind (m, d, 0, 48);
        check (d.enabled ("A") && d.enabled ("B") && d.opens == 0 && d.closes == 0, "selection never changes active inputs");
        p->setValueNotifyingHost (.5f);
        d.send (48, 1); d.send (48, 1, 1, "B"); m.pump();
        check (near (p->getValue(), .5f + 2.0f/127), "two relative controllers accumulate");
        m.selectDevice ({}); d.send (48, 1); m.pump();
        check (near (p->getValue(), .5f + 3.0f/127), "unselected profiles remain active");
        m.selectDevice ("B"); m.learn (1);
        const float before = p->getValue(); d.send (48, 1); m.pump();
        check (m.candidate() == 0 && p->getValue() > before, "Learn on B preserves A operation");
        d.send (49, 127, 1, "B"); const auto revision = m.learnRevision(); m.cancelLearn();
        check (m.learnRevision() != revision, "cancel invalidates async confirmation generation");
        m.learn (1); d.send (48, 1, 1, "B");
        check (m.conflict() == 0 && ! m.acceptLearn (false), "duplicate same-port requires replacement");
        m.cancelLearn(); check (m.binding (0).cc == 48, "cancel retains old assignment");
        p->setValueNotifyingHost (.25f); juce::MemoryBlock state; processor->getStateInformation (state);
        d.send (48, 1); processor->setStateInformation (state.getData(), int (state.getSize())); m.pump();
        check (near (p->getValue(), .25f), "same-value restore discards pending motion");
        d.send (48, 1); p->setValueNotifyingHost (.7f); m.pump();
        check (near (p->getValue(), .7f), "external edit wins over pending value");
        m.selectDevice ("A"); m.setMode (0, Mode::pickup);
        p->setValueNotifyingHost (.5f); d.send (48, 0); d.send (48, 80); m.pump();
        m.selectDevice ("B"); m.learn (1); m.cancelLearn(); m.selectDevice ("A");
        check (m.acquired (0), "other-port Learn retains acquired Pickup");
        d.send (48, 1, 1, "B"); m.pump();
        check (! m.acquired (0), "relative controller rearms other absolute control");
        const auto current = p->getValue(); d.send (48, 80); m.pump();
        check (p->getValue() == current, "stale absolute position cannot jump");
        m.setMode (0, Mode::relative);
        p->setValueNotifyingHost (.5f);
        std::thread a ([&] { for (int i=0; i<10000; ++i) { d.send (48, 1); d.send (48, 127); } });
        std::thread b ([&] { for (int i=0; i<10000; ++i) { d.send (48, 1, 1, "B"); d.send (48, 127, 1, "B"); } });
        a.join(); b.join(); m.pump();
        check (near (p->getValue(), .5f), "serialised concurrent ports retain relative steps");
        std::atomic<bool> run { true };
        std::thread input ([&] { while (run.load()) d.send (48, 1); });
        for (int i=0; i<100; ++i) { m.rearm(); m.pump(); }
        run.store (false); input.join();
        check (m.isConnected(), "reconfiguration waits for active callbacks");
        auto* pitch = processor->apvts.getParameter ("pitch");
        pitch->setValueNotifyingHost (.5f); m.setMode (6, Mode::relative); bind (m,d,6,60);
        for (int i=0; i<32; ++i) { d.send (60,1); m.pump(); }
        check (near (pitch->getValue(), .75f), "sub-step relative increments survive choice snapping");
        auto* freeze = processor->apvts.getParameter ("freeze1");
        freeze->setValueNotifyingHost (0); m.learn (7); d.note (36,100);
        check (m.acceptLearn (false), "Note Learn accepted");
        m.pump(); check (freeze->getValue() == 0, "Note Learn does not freeze");
        m.setMode (7,Mode::toggle); d.note (36,0); d.note (36,100); m.pump();
        check (freeze->getValue() == 1, "Note Toggle retained");
        m.setMode (7,Mode::hold); d.note (36,100); m.pump(); d.note (36,0); m.pump();
        check (freeze->getValue() == 0, "Hold velocity-zero release");
        d.note (36,100); m.pump(); m.selectDevice ("B");
        check (freeze->getValue() == 1, "display selection preserves held Freeze");
        d.enable ("A",false); m.pollDevices(); m.pump();
        check (freeze->getValue() == 0 && d.enabled ("B"), "actual port loss releases owned Hold, not other port");
        const auto after = p->getValue(); d.send (48,127,1,"B"); m.pump();
        check (p->getValue() < after, "remaining port operates after input loss");
        d.enable ("A",true); m.pollDevices(); m.selectDevice ("A");
        { MidiMappingPanel panel (m); m.learn (0); }
        check (m.learningTarget() == -1 && d.enabled ("A"), "closing panel cancels Learn without disabling input");
        m.save();
    }
    check (! d.hasCallbacks() && d.enabled ("A") && d.enabled ("B"), "destruction preserves active inputs");
    {
        StandaloneMidi restored (*processor,d,file,false);
        p->setValueNotifyingHost (.5f); d.send (48,1,1,"B"); restored.pump();
        check (p->getValue() > .5f, "restart operates nonselected saved port");
        check (restored.binding (7).note && restored.binding (7).mode == Mode::hold, "Note Hold persistence");
    }
    {
        auto m = std::make_unique<StandaloneMidi> (*processor,d,file,false);
        std::atomic<bool> run {true}; std::thread t ([&] { while(run.load()) d.send (48,1); });
        m.reset(); run.store(false); t.join(); check (! d.hasCallbacks(), "destruction waits for in-flight callback");
    }
    const auto bad = dir.getChildFile ("bad.xml");
    bad.replaceWithText ("<!DOCTYPE MidiMapping><MidiMapping version='1'/>");
    { StandaloneMidi m (*processor,d,bad,false); check (m.status().contains ("unsupported"), "DTD rejected"); }
    bad.replaceWithText (juce::String::repeatedString ("x",65537));
    { StandaloneMidi m (*processor,d,bad,false); check (m.status().contains ("too large"), "oversized settings rejected"); }
    bad.replaceWithText ("broken");
    { StandaloneMidi m (*processor,d,bad,false); check (m.status().contains ("Invalid"), "corrupt settings reported"); }
    const auto blocked = dir.getChildFile ("not-directory"); blocked.replaceWithText ("x");
    { StandaloneMidi m (*processor,d,blocked.getChildFile("map.xml"),false); m.selectDevice("A"); check(!m.save() && m.isConnected(), "save failure preserves operation"); }
    // Legacy settings migration never changes Active MIDI Inputs.
    juce::PropertiesFile::Options options; options.applicationName = "SporaMidiTest"; options.filenameSuffix=".settings";
    {
        juce::PropertiesFile legacy (dir.getChildFile("old.settings"),options);
        legacy.setValue ("midiMappingDevice","A");
        legacy.setValue ("midiMappingsV1","<MidiMappings><Device id='A'><Binding target='clock' channel='1' number='20' mode='2'/><Binding target='freeze1' channel='1' number='36' mode='3' note='1'/></Device></MidiMappings>");
        StandaloneMidi m (*processor,d,dir.getChildFile("migrated.xml"),false,&legacy);
        check (m.binding(0).mode == Mode::pickup && m.binding(0).cc==20 && m.binding(7).note && m.binding(7).mode==Mode::hold, "Direct migrates to Absolute; Hold and Note retained");
    }
    {
        // Real PropertiesFile XML storage, not just in-memory legacy values.
        const auto oldFile = dir.getChildFile ("disk-legacy.settings");
        {
            juce::PropertiesFile old (oldFile, options);
            old.setValue ("midiMappingDevice", "B");
            old.setValue ("midiMappingsV1", "<MidiMappings><Device id='A'><Binding target='clock' channel='1' number='48' note='0' mode='2'/><Binding target='blur' channel='1' number='49' note='0' mode='2'/></Device><Device id='B'><Binding target='freeze1' channel='1' number='48' note='1' mode='4'/></Device></MidiMappings>");
            check (old.save(), "Legacy PropertiesFile fixture saved");
        }
        juce::PropertiesFile old (oldFile, options);
        StandaloneMidi m (*processor, d, dir.getChildFile ("disk-migrated.xml"), false, &old);
        check (m.binding (7).note && m.binding (7).mode == Mode::toggle,
               "Disk legacy Note Toggle migrates on selected port");
        m.selectDevice ("A");
        check (m.binding (0).cc == 48 && m.binding (1).cc == 49
                   && m.binding (0).mode == Mode::pickup,
               "Disk legacy CC mappings migrate on second port");
    }
    timingTest (*processor, d, dir.getChildFile ("timing.xml"));
    check (dir.deleteRecursively(), "temporary test directory removed");
    std::printf ("%d MIDI integration check(s) failed\n",failures); return failures;
}
