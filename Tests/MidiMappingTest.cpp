#include "Standalone/MidiMapping.h"
#include <juce_core/juce_core.h>
#include <cstdio>
int failures = 0;
void check (bool ok, const char* text) { if (! ok) { ++failures; std::printf ("FAIL %s\n", text); } }
bool near (float a, float b) { return std::abs (a - b) < 0.00001f; }
void coreTests()
{
    using namespace spora::mapping;
    Core core; std::array<Binding, targetCount> routes {};
    routes[0] = { 1, 10 }; core.configure (routes); core.external (0, .5f);
    float value = 0;
    core.receive (1, 10, 10); check (! core.take (0, value), "Pickup blocks distant initial CC");
    core.receive (1, 10, 90); core.receive (1, 10, 5);
    check (core.take (0, value) && near (value, 5.0f / 127), "rapid crossing and return survives coalescing");
    core.receive (1, 10, 127); core.external (0, .2f);
    check (! core.take (0, value), "external change invalidates pending command");
    check (! core.acquired (0), "Pickup status immediately reflects external changes");
    core.receive (1, 10, 127); check (! core.take (0, value), "external change resets crossing history");
    core.receive (1, 10, 0); check (core.take (0, value) && value == 0, "crossing reaches low endpoint");
    core.receive (1, 10, 127); check (core.take (0, value) && value == 1, "high endpoint");
    core.receive (2, 10, 0); core.receive (1, 120, 0); core.receive (0, 10, 0); core.receive (1, 10, 128);
    check (! core.take (0, value), "wrong channel and invalid input ignored");
    core.clear(); core.beginLearn(); core.receive (16, 119, 127); core.receive (1, 10, 0);
    check ((core.getCandidate() & 65535) == ((16 << 8) | 120) && ! core.take (0, value), "Learn retains first valid event without parameter change");
    core.configure (routes); core.external (0, .5f); core.receive (1, 10, 0); core.receive (1, 10, 127);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 1000000; ++i) core.receive (1, 10, i & 127);
    const auto elapsed = juce::Time::getMillisecondCounterHiRes() - start;
    check (core.take (0, value) && near (value, float (999999 & 127) / 127) && ! core.take (0, value), "million-CC flood retains one latest value");
    std::printf ("METRIC core: %.2f ns/event, %.3f ms/million\n", elapsed, elapsed);
}
void relativeTests()
{
    using namespace spora::mapping;
    Core core; std::array<Binding, targetCount> bindings {};
    bindings[0] = { 1, 48, Mode::relative }; core.configure (bindings); core.external (0, .5f);
    float value = 0;
    core.receive (1, 48, 1); check (core.take (0, value) && near (value, .5f + 1.0f/127), "relative 1 increases from current value without Pickup");
    core.receive (1, 48, 127); check (core.take (0, value) && near (value, .5f), "relative 127 decreases instead of jumping to maximum");
    core.receive (1, 48, 3); core.receive (1, 48, 125);
    check (core.take (0, value) && near (value, .5f), "relative accelerated increments and decrements cancel");
    for (int i = 0; i < 20; ++i) core.receive (1, 48, 1);
    check (core.take (0, value) && near (value, .5f + 20.0f/127), "coalescing retains all relative rotation steps");
    core.receive (1, 48, 0); core.receive (1, 48, 64);
    check (! core.take (0, value), "relative neutral events do not move value");
    core.receive (1, 48, 1); core.external (0, .25f);
    check (! core.take (0, value), "external edit invalidates queued relative movement");
    core.receive (1, 48, 127); check (core.take (0, value) && near (value, .25f - 1.0f/127), "relative resumes from mouse or preset value");
    for (int i = 0; i < 100000; ++i) core.receive (1, 48, 1);
    check (core.take (0, value) && value == 1, "relative flood clamps at maximum without backlog");
    core.receive (1, 48, 127); check (core.take (0, value) && near (value, 126.0f/127), "reverse direction responds immediately at maximum");
    for (int i = 0; i < 200; ++i) core.receive (1, 48, 127);
    check (core.take (0, value) && value == 0, "relative clamps at minimum");
}

int main()
{
    coreTests(); relativeTests();
    using namespace spora::mapping;
    Core c;
    auto b = emptyBindings(); b[7] = { 1, 36, Mode::toggle, true };
    b[cloud] = { 1, 20, Mode::relative };
    c.configure (b); c.external (7, 0);
    c.receive (1, 36, 100, 0, true); float v = 0;
    check (c.take (7, v) && v == 1, "Note toggles on");
    c.receive (1, 36, 100, 0, true);
    check (! c.take (7, v), "Repeated press suppressed");
    c.receive (1, 36, 0, 0, true); c.receive (1, 36, 100, 0, true);
    check (c.take (7, v) && v == 0, "Note toggles off after velocity-zero release");
    c.external (1, .4f); c.external (13, .3f); c.external (cloud, .35f);
    c.receive (1, 20, 1);
    check (c.take (1, v) && near (v, .4f + 1.0f/127), "macro expands first parameter in receiver");
    check (c.take (13, v) && near (v, .3f + 1.0f/127), "macro expands second parameter in receiver");
    b[7].mode = Mode::hold; c.configure (b); c.external (7, 0);
    c.receive (1, 36, 100, 0, true); c.take (7, v);
    check (c.ownsHold (7, 0), "hold ownership recorded");
    c.releaseChannel (1, 0);
    check (c.take (7, v) && v == 0, "channel reset releases hold");
    std::printf ("%d check(s) failed\n", failures); return failures;
}
