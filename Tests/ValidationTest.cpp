// Spora beta validation harness. Kept outside the product binary.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#include <vector>
#if defined (_MSC_VER)
 #include <malloc.h>
#endif

#include "engine/SporaEngine.h"

namespace
{
std::atomic<bool> countCppAllocations { false };
std::atomic<unsigned long long> cppAllocationCount { 0 };
}

void* operator new (std::size_t size)
{
    if (countCppAllocations.load (std::memory_order_relaxed))
        cppAllocationCount.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (size))
        return p;
    throw std::bad_alloc();
}

void* operator new[] (std::size_t size)
{
    return ::operator new (size);
}

void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
#if defined (_MSC_VER)
void* operator new (std::size_t size, std::align_val_t alignment)
{
    if (countCppAllocations.load (std::memory_order_relaxed))
        cppAllocationCount.fetch_add (1, std::memory_order_relaxed);
    if (void* p = _aligned_malloc (size, (std::size_t) alignment))
        return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t size, std::align_val_t alignment)
{
    return ::operator new (size, alignment);
}
void operator delete (void* p, std::align_val_t) noexcept { _aligned_free (p); }
void operator delete[] (void* p, std::align_val_t) noexcept { _aligned_free (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { _aligned_free (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { _aligned_free (p); }
#endif

using spora::ParamDesc;
using spora::SporaEngine;

static int failures = 0;

static void check (bool ok, const char* name, const juce::String& detail = {})
{
    std::printf ("[%s] %-48s %s\n", ok ? "PASS" : "FAIL", name,
                 detail.toRawUTF8());
    if (! ok)
        ++failures;
}

static void setPlain (SporaEngine& engine, int index, float plain)
{
    int count = 0;
    const auto* descs = SporaEngine::getParamDescs (count);
    const auto& d = descs[index];
    float normalized = plain;
    if (d.type == ParamDesc::Type::Float)
        normalized = (plain - d.min) / (d.max - d.min);
    else if (d.type == ParamDesc::Type::Choice)
        normalized = d.numChoices > 1 ? plain / (float) (d.numChoices - 1) : 0.0f;
    engine.setParameter (index, normalized);
}

static float fillAndProcess (SporaEngine& engine, juce::AudioBuffer<float>& buffer,
                             juce::MidiBuffer& midi, juce::Random& random,
                             bool noise)
{
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            buffer.setSample (ch, i, noise ? random.nextFloat() * 0.4f - 0.2f : 0.0f);

    engine.process (buffer, midi);
    float peak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float sample = buffer.getSample (ch, i);
            if (! std::isfinite (sample))
                return std::numeric_limits<float>::infinity();
            peak = juce::jmax (peak, std::abs (sample));
        }
    return peak;
}

static void configureWorstCase (SporaEngine& engine, int freezeCount)
{
    setPlain (engine, spora::pMix, 1.0f);
    setPlain (engine, spora::pClock, 1.0f);
    setPlain (engine, spora::pBlur, 1.0f);
    setPlain (engine, spora::pHaze, 1.0f);
    setPlain (engine, spora::pAge, 1.0f);
    setPlain (engine, spora::pFeed, 1.0f);
    setPlain (engine, spora::pChance, 1.0f);
    setPlain (engine, spora::pClockRand, 1.0f);
    setPlain (engine, spora::pDecay, 0.5f);
    setPlain (engine, spora::pRelease, 1.0f);
    for (int slot = 0; slot < freezeCount; ++slot)
        setPlain (engine, spora::pFreeze1 + slot, 1.0f);
}

static void testRealtimeCppAllocations()
{
    SporaEngine engine;
    constexpr int block = 128;
    engine.prepare (48000.0, block);
    configureWorstCase (engine, 3);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    juce::Random random (0x4205);

    for (int i = 0; i < 1000; ++i)
        fillAndProcess (engine, buffer, midi, random, true);

    cppAllocationCount.store (0, std::memory_order_relaxed);
    countCppAllocations.store (true, std::memory_order_release);
    float peak = 0.0f;
    for (int i = 0; i < 4000; ++i)
        peak = juce::jmax (peak, fillAndProcess (engine, buffer, midi, random, true));
    countCppAllocations.store (false, std::memory_order_release);

    const auto allocations = cppAllocationCount.load (std::memory_order_relaxed);
    check (allocations == 0 && std::isfinite (peak) && peak <= 1.0f,
           "Realtime process C++ allocations == 0",
           "allocations=" + juce::String ((juce::int64) allocations)
               + ", peak=" + juce::String (peak, 5));
}

static void testLifecycleMatrix()
{
    const double rates[] = { 44100.0, 48000.0, 96000.0, 192000.0 };
    const int blocks[] = { 16, 64, 127, 128, 512, 941, 2048 };
    bool ok = true;
    float worstPeak = 0.0f;
    juce::Random random (0x7182);
    juce::MidiBuffer midi;

    for (double rate : rates)
        for (int block : blocks)
        {
            SporaEngine engine;
            engine.prepare (rate, block);
            configureWorstCase (engine, 3);
            juce::AudioBuffer<float> buffer (2, block);
            for (int i = 0; i < 12; ++i)
                worstPeak = juce::jmax (worstPeak,
                    fillAndProcess (engine, buffer, midi, random, true));
            engine.reset();
            engine.prepare (rate, block);
            engine.panic();
            for (int i = 0; i < 12; ++i)
                worstPeak = juce::jmax (worstPeak,
                    fillAndProcess (engine, buffer, midi, random, i < 2));
            ok = ok && std::isfinite (worstPeak) && worstPeak <= 1.0f;
        }

    check (ok, "Lifecycle/rate/block matrix finite and bounded",
           "28 combinations, peak=" + juce::String (worstPeak, 5));
}

static void primeFreezeMaterial (SporaEngine& engine, juce::AudioBuffer<float>& buffer,
                                 juce::MidiBuffer& midi)
{
    double phase = 0.0;
    const double inc = juce::MathConstants<double>::twoPi * 440.0 / 48000.0;
    for (int block = 0; block < 400; ++block)
    {
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float s = 0.2f * (float) std::sin (phase);
            phase += inc;
            buffer.setSample (0, i, s);
            buffer.setSample (1, i, s);
        }
        engine.process (buffer, midi);
    }
}

static juce::int64 grainsAfterMidi (const juce::MidiMessage& message)
{
    SporaEngine engine;
    constexpr int block = 128;
    engine.prepare (48000.0, block);
    setPlain (engine, spora::pMix, 1.0f);
    setPlain (engine, spora::pClock, 1.0f);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer empty;
    primeFreezeMaterial (engine, buffer, empty);

    juce::MidiBuffer midi;
    midi.addEvent (message, 0);
    buffer.clear();
    engine.process (buffer, midi);
    empty.clear();
    for (int i = 0; i < 300; ++i)
    {
        buffer.clear();
        engine.process (buffer, empty);
    }
    return engine.getGrainsFromSlots();
}

static bool controllerClearsFreeze (int controller)
{
    SporaEngine engine;
    constexpr int block = 128;
    engine.prepare (48000.0, block);
    setPlain (engine, spora::pMix, 1.0f);
    setPlain (engine, spora::pClock, 1.0f);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer empty;
    primeFreezeMaterial (engine, buffer, empty);
    setPlain (engine, spora::pFreeze1, 1.0f);
    for (int i = 0; i < 300; ++i)
    {
        buffer.clear();
        engine.process (buffer, empty);
    }
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::controllerEvent (1, controller, 0), 0);
    buffer.clear();
    engine.process (buffer, midi);
    float latePeak = 0.0f;
    for (int i = 0; i < 800; ++i)
    {
        buffer.clear();
        engine.process (buffer, empty);
        if (i >= 400)
            latePeak = juce::jmax (latePeak, buffer.getMagnitude (0, 0, block),
                                   buffer.getMagnitude (1, 0, block));
    }
    return latePeak < 1.0e-4f;
}

static void testMidiBoundaries()
{
    for (int note : { 36, 38, 40 })
        check (grainsAfterMidi (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100)) == 0,
               "Engine has no implicit fixed MIDI mapping (Standalone owns mapping)",
               "note=" + juce::String (note));

    check (grainsAfterMidi (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100)) == 0,
           "Unassigned MIDI note is ignored", "note=37");
    check (grainsAfterMidi (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 0)) == 0,
           "Velocity-zero NoteOn does not toggle Freeze", "note=36 velocity=0");
    check (! controllerClearsFreeze (120), "Engine does not implicitly map CC120 to Panic");
    check (! controllerClearsFreeze (123), "Engine does not implicitly map CC123 to Panic");
}

struct CpuStats
{
    double median = 0.0, p95 = 0.0, p99 = 0.0, maximum = 0.0, totalPercent = 0.0;
};

static CpuStats measureScenario (bool inputNoise, int freezeCount, bool worst,
                                 bool primeThenExpire)
{
    constexpr double sr = 48000.0;
    constexpr int block = 128;
    constexpr int warmBlocks = 750;
    constexpr int measureBlocks = 7500;
    SporaEngine engine;
    engine.prepare (sr, block);
    if (worst)
        configureWorstCase (engine, freezeCount);
    else
    {
        setPlain (engine, spora::pMix, 1.0f);
        setPlain (engine, spora::pRelease,
                  primeThenExpire ? 0.3f : (freezeCount < 0 ? 1.0f : 0.0f));
        for (int slot = 0; slot < juce::jmax (0, freezeCount); ++slot)
            setPlain (engine, spora::pFreeze1 + slot, 1.0f);
    }

    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    juce::Random random (0x9981 + freezeCount * 17 + (worst ? 1 : 0));
    if (primeThenExpire)
    {
        for (int i = 0; i < 375; ++i) // 1 s input
            fillAndProcess (engine, buffer, midi, random, true);
        for (int i = 0; i < 3750; ++i) // 10 s silence: Release/diffuser tail has ended
            fillAndProcess (engine, buffer, midi, random, false);
    }
    for (int i = 0; i < warmBlocks; ++i)
        fillAndProcess (engine, buffer, midi, random, inputNoise);

    std::vector<double> micros;
    micros.reserve (measureBlocks);
    double totalEngineSeconds = 0.0;
    for (int i = 0; i < measureBlocks; ++i)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
                buffer.setSample (ch, sample,
                    inputNoise ? random.nextFloat() * 0.4f - 0.2f : 0.0f);
        const auto start = std::chrono::steady_clock::now();
        engine.process (buffer, midi);
        const auto end = std::chrono::steady_clock::now();
        totalEngineSeconds += std::chrono::duration<double> (end - start).count();
        micros.push_back (std::chrono::duration<double, std::micro> (end - start).count());
    }
    std::sort (micros.begin(), micros.end());
    const auto percentile = [&] (double p)
    {
        const auto index = (size_t) std::ceil (p * (double) micros.size()) - 1;
        return micros[juce::jmin (index, micros.size() - 1)];
    };
    CpuStats stats;
    stats.median = percentile (0.50);
    stats.p95 = percentile (0.95);
    stats.p99 = percentile (0.99);
    stats.maximum = micros.back();
    const double audioSeconds = (double) measureBlocks * block / sr;
    stats.totalPercent = 100.0 * totalEngineSeconds / audioSeconds;
    return stats;
}

static void testCpuDistribution()
{
    struct Scenario
    {
        const char* name;
        bool noise;
        int freeze;
        bool worst;
        bool primeThenExpire;
    };
    const Scenario scenarios[] =
    {
        { "silent-default", false, 0, false, false },
        { "release-expired", false, 0, false, true },
        { "release-infinite-silent", false, -1, false, false },
        { "freeze-1", true, 1, false, false },
        { "freeze-3", true, 3, false, false },
        { "haze-freeze-worst", true, 3, true, false }
    };

    std::array<std::vector<CpuStats>, 6> allRepeats;
    juce::Random orderRandom (0x4c11a);
    for (int repeat = 0; repeat < 7; ++repeat)
    {
        std::array<int, 6> order { 0, 1, 2, 3, 4, 5 };
        for (int i = (int) order.size() - 1; i > 0; --i)
            std::swap (order[(size_t) i], order[(size_t) orderRandom.nextInt (i + 1)]);
        for (int index : order)
        {
            const auto& scenario = scenarios[(size_t) index];
            allRepeats[(size_t) index].push_back (
                measureScenario (scenario.noise, scenario.freeze, scenario.worst,
                                 scenario.primeThenExpire));
        }
    }

    for (size_t index = 0; index < std::size (scenarios); ++index)
    {
        const auto& scenario = scenarios[index];
        auto& repeats = allRepeats[index];
        std::sort (repeats.begin(), repeats.end(), [] (const auto& a, const auto& b)
        {
            return a.totalPercent < b.totalPercent;
        });
        const auto& s = repeats[repeats.size() / 2];
        std::printf ("[PERF] %-24s realtime=%6.3f%% block-us median=%7.3f p95=%7.3f p99=%7.3f max=%8.3f\n",
                     scenario.name, s.totalPercent, s.median, s.p95, s.p99, s.maximum);
       #if defined (NDEBUG)
        check (std::isfinite (s.totalPercent) && s.totalPercent < 5.0,
               "Release CPU scenario below 5% realtime", scenario.name);
       #else
        check (std::isfinite (s.totalPercent),
               "Debug CPU scenario measured (informational)", scenario.name);
       #endif
    }
}

static void runEnduranceFuzz (double audioSeconds)
{
    constexpr double sr = 48000.0;
    constexpr int block = 128;
    const juce::int64 blocks = (juce::int64) std::ceil (audioSeconds * sr / block);
    SporaEngine engine;
    engine.prepare (sr, block);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    juce::Random random (0x62a103);
    float peak = 0.0f;
    bool ok = true;

    for (juce::int64 b = 0; b < blocks; ++b)
    {
        if ((b % 7) == 0)
            engine.setParameter (random.nextInt (spora::numParams), random.nextFloat());
        if ((b % 257) == 0)
            engine.panic();
        if ((b % 4001) == 0 && b > 0)
        {
            engine.reset();
            engine.prepare (sr, block);
        }
        midi.clear();
        if ((b % 311) == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 36 + 2 * random.nextInt (3),
                                                      (juce::uint8) 100), 0);
        const float p = fillAndProcess (engine, buffer, midi, random, (b % 29) < 21);
        peak = juce::jmax (peak, p);
        if (! std::isfinite (p) || p > 1.0f || engine.getActiveGrainCount() > 256)
        {
            ok = false;
            break;
        }
    }
    check (ok, "Long fixed-seed automation fuzz finite/bounded",
           juce::String (audioSeconds, 0) + " audio seconds, peak="
               + juce::String (peak, 5));
}

int main (int argc, char** argv)
{
    double enduranceSeconds = 600.0;
    if (argc == 3 && juce::String (argv[1]) == "--endurance-seconds")
        enduranceSeconds = juce::jmax (1.0, juce::String (argv[2]).getDoubleValue());

    std::printf ("Spora beta validation harness\n======================================\n");
    testRealtimeCppAllocations();
    testLifecycleMatrix();
    testMidiBoundaries();
    testCpuDistribution();
    runEnduranceFuzz (enduranceSeconds);
    std::printf ("======================================\n%d check(s) failed\n", failures);
    return failures;
}
