// Spora processor-wrapper beta validation. No editor is linked or constructed.

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#include <vector>
#if defined (_MSC_VER)
 #include <malloc.h>
#endif

#include "PluginProcessor.h"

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

void* operator new[] (std::size_t size) { return ::operator new (size); }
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

static int failures = 0;

static void check (bool ok, const char* name, const juce::String& detail = {})
{
    std::printf ("[%s] %-48s %s\n", ok ? "PASS" : "FAIL", name,
                 detail.toRawUTF8());
    if (! ok)
        ++failures;
}

static void setNormalized (SporaAudioProcessor& processor, int index, float normalized)
{
    if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (
            processor.getParameters()[index]))
    {
        const float bounded = juce::jlimit (0.0f, 1.0f, normalized);
        parameter->setValueNotifyingHost (
            parameter->convertTo0to1 (parameter->convertFrom0to1 (bounded)));
    }
}

static void setPlain (SporaAudioProcessor& processor, int index, float plain)
{
    if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (
            processor.getParameters()[index]))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (plain));
}

static juce::AudioProcessor::BusesLayout layoutFor (const juce::AudioChannelSet& in,
                                                     const juce::AudioChannelSet& out)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (in);
    layout.outputBuses.add (out);
    return layout;
}

static void testBusLayouts()
{
    SporaAudioProcessor processor;
    check (processor.isBusesLayoutSupported (
               layoutFor (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono())),
           "Mono input -> mono output supported");
    check (processor.isBusesLayoutSupported (
               layoutFor (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo())),
           "Mono input -> stereo output supported");
    check (processor.isBusesLayoutSupported (
               layoutFor (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())),
           "Stereo input -> stereo output supported");
    check (! processor.isBusesLayoutSupported (
               layoutFor (juce::AudioChannelSet::createLCR(), juce::AudioChannelSet::stereo())),
           "Three-channel input rejected");
}

static void testHostTailPolicy()
{
    SporaAudioProcessor processor;
    const auto tail = processor.getTailLengthSeconds();
    check (std::isinf (tail) && tail > 0.0,
           "Host tail policy is positive infinity",
           "JUCE VST3 wrapper maps this to kInfiniteTail");
}

static void testHostBooleanState()
{
    SporaAudioProcessor processor;
    check (processor.getProgramName (0).isNotEmpty(), "Program 0 has a non-empty name");
    for (const auto* id : { "freeze1", "freeze2", "freeze3", "monoOut" })
    {
        auto* p = processor.apvts.getParameter (id);
        bool restored = true;
        // A host is permitted to send fractional normalised values to bools.
        // Do not use setNormalized(), which snaps before calling the parameter.
        for (const float original : { 0.192833f, 0.362104f, 0.48993f, 0.73f, 1.0f, 0.0f })
        {
            p->setValueNotifyingHost (original);
            juce::MemoryBlock state;
            processor.getStateInformation (state);
            p->setValueNotifyingHost (original >= 0.5f ? 0.81f : 0.0389104f);
            processor.setStateInformation (state.getData(), (int) state.getSize());
            restored &= std::abs (p->getValue() - original) < 1.0e-6f;
        }
        check (restored, "Host bool fractions round-trip", id);
        bool fallback = true;
        for (const auto* metadata : { "", "garbage", "nan", "1.5", "0.9", "0.2junk" })
        {
            p->setValueNotifyingHost (0.0f);
            auto legacy = processor.apvts.copyState();
            auto child = legacy.getChildWithProperty ("id", id);
            child.removeProperty ("hostNormalizedValue", nullptr);
            if (*metadata != '\0') child.setProperty ("hostNormalizedValue", metadata, nullptr);
            juce::MemoryBlock state;
            juce::AudioProcessor::copyXmlToBinary (*legacy.createXml(), state);
            p->setValueNotifyingHost (0.37f);
            processor.setStateInformation (state.getData(), (int) state.getSize());
            fallback &= p->getValue() == 0.0f;
        }
        check (fallback, "Legacy/invalid bool metadata uses canonical value", id);
    }
}

static void testStateRoundTrip()
{
    SporaAudioProcessor source;
    const auto parameters = source.getParameters();
    std::vector<float> expected;
    expected.reserve ((size_t) parameters.size());
    for (int i = 0; i < parameters.size(); ++i)
    {
        const float normalized = (float) ((i * 37 + 11) % 101) / 100.0f;
        setNormalized (source, i, normalized);
        expected.push_back (parameters[i]->getValue());
    }

    juce::MemoryBlock state;
    source.getStateInformation (state);
    SporaAudioProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());

    bool ok = restored.getParameters().size() == parameters.size();
    juce::String mismatch;
    for (int i = 0; ok && i < restored.getParameters().size(); ++i)
    {
        const float actual = restored.getParameters()[i]->getValue();
        if (std::abs (actual - expected[(size_t) i]) >= 1.0e-6f)
        {
            ok = false;
            mismatch = "index=" + juce::String (i) + " expected="
                     + juce::String (expected[(size_t) i], 8) + " actual="
                     + juce::String (actual, 8);
        }
    }
    check (ok, "All APVTS parameters survive state roundtrip",
           ok ? juce::String (parameters.size()) + " parameters" : mismatch);
}

static void testMalformedAndPartialState()
{
    SporaAudioProcessor processor;
    setPlain (processor, spora::pMix, 0.23f);
    const float before = processor.getParameters()[spora::pMix]->getValue();
    const unsigned char garbage[] = { 0xde, 0xad, 0xbe, 0xef, 0x00, 0x11 };
    processor.setStateInformation (garbage, (int) sizeof (garbage));
    check (processor.getParameters()[spora::pMix]->getValue() == before,
           "Corrupt binary state is ignored");

    auto partial = processor.apvts.copyState();
    partial.removeProperty ("mix", nullptr);
    partial.setProperty ("unknownFutureParameter", 0.75f, nullptr);
    juce::MemoryBlock binary;
    if (auto xml = partial.createXml())
        juce::AudioProcessor::copyXmlToBinary (*xml, binary);
    processor.setStateInformation (binary.getData(), (int) binary.getSize());
    check (processor.apvts.state.hasProperty ("unknownFutureParameter")
               && ! processor.apvts.state.hasProperty ("mix"),
           "Partial/unknown state loads without crash",
           "ValueTree replacement preserves host-supplied forward fields");
}

static void settleRoute (SporaAudioProcessor& processor, juce::AudioBuffer<float>& buffer,
                         float left, float right)
{
    juce::MidiBuffer midi;
    for (int block = 0; block < 20; ++block)
    {
        buffer.clear();
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            buffer.setSample (0, i, left);
            buffer.setSample (1, i, right);
        }
        processor.processBlock (buffer, midi);
    }
}

static void testInputRoutingAndLifecycle()
{
    SporaAudioProcessor processor;
    processor.setBusesLayout (layoutFor (juce::AudioChannelSet::stereo(),
                                         juce::AudioChannelSet::stereo()));
    processor.prepareToPlay (48000.0, 128);
    setPlain (processor, spora::pMix, 0.0f);
    setPlain (processor, spora::pInputGain, 0.0f);
    setPlain (processor, spora::pOutputGain, 0.0f);
    juce::AudioBuffer<float> buffer (2, 128);

    setPlain (processor, spora::pInputSource, 1.0f);
    settleRoute (processor, buffer, 0.1f, 0.3f);
    check (std::abs (buffer.getSample (0, 127) - 0.1f) < 0.002f
               && std::abs (buffer.getSample (1, 127) - 0.1f) < 0.002f,
           "Input 1 routes to both engine channels");

    setPlain (processor, spora::pInputSource, 2.0f);
    settleRoute (processor, buffer, 0.1f, 0.3f);
    check (std::abs (buffer.getSample (0, 127) - 0.3f) < 0.002f
               && std::abs (buffer.getSample (1, 127) - 0.3f) < 0.002f,
           "Input 2 routes to both engine channels");

    setPlain (processor, spora::pInputSource, 3.0f);
    settleRoute (processor, buffer, 0.1f, 0.3f);
    check (std::abs (buffer.getSample (0, 127) - 0.1f) < 0.002f
               && std::abs (buffer.getSample (1, 127) - 0.3f) < 0.002f,
           "Stereo input preserves channel separation");

    bool finite = true;
    juce::MidiBuffer midi;
    for (const auto& config : { std::pair<double, int> { 44100.0, 64 },
                                { 96000.0, 127 }, { 192000.0, 512 } })
    {
        processor.releaseResources();
        processor.prepareToPlay (config.first, config.second);
        juce::AudioBuffer<float> cycle (2, config.second);
        cycle.clear();
        processor.requestPanic();
        processor.processBlock (cycle, midi);
        for (int ch = 0; ch < cycle.getNumChannels(); ++ch)
            for (int i = 0; i < cycle.getNumSamples(); ++i)
                finite = finite && std::isfinite (cycle.getSample (ch, i));
    }
    check (finite && processor.getLatencySamples() == 0,
           "Processor prepare/release/panic lifecycle stable",
           "latency=" + juce::String (processor.getLatencySamples()));

    juce::AudioBuffer<float> zero (2, 0);
    processor.processBlock (zero, midi);
    check (true, "Zero-sample processBlock returns without crash");
}

static void testStateBeforeAndAfterPrepare()
{
    SporaAudioProcessor source;
    setPlain (source, spora::pClock, 0.87f);
    setPlain (source, spora::pRelease, 1.0f);
    juce::MemoryBlock state;
    source.getStateInformation (state);

    SporaAudioProcessor beforePrepare;
    beforePrepare.setStateInformation (state.getData(), (int) state.getSize());
    beforePrepare.prepareToPlay (48000.0, 128);

    SporaAudioProcessor afterPrepare;
    afterPrepare.prepareToPlay (48000.0, 128);
    afterPrepare.setStateInformation (state.getData(), (int) state.getSize());
    check (std::abs (beforePrepare.getParameters()[spora::pClock]->getValue()
                    - afterPrepare.getParameters()[spora::pClock]->getValue()) < 1.0e-6f
               && std::abs (beforePrepare.getParameters()[spora::pRelease]->getValue()
                           - afterPrepare.getParameters()[spora::pRelease]->getValue()) < 1.0e-6f,
           "State application order independent of prepare");
}

static void testProcessorRealtimeCppAllocations()
{
    SporaAudioProcessor processor;
    processor.prepareToPlay (48000.0, 128);
    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    for (int block = 0; block < 1000; ++block)
    {
        buffer.clear();
        processor.processBlock (buffer, midi);
    }

    cppAllocationCount.store (0, std::memory_order_relaxed);
    countCppAllocations.store (true, std::memory_order_release);
    for (int block = 0; block < 4000; ++block)
    {
        buffer.clear();
        processor.processBlock (buffer, midi);
    }
    countCppAllocations.store (false, std::memory_order_release);
    const auto allocations = cppAllocationCount.load (std::memory_order_relaxed);
    check (allocations == 0, "Processor processBlock C++ allocations == 0",
           "allocations=" + juce::String ((juce::int64) allocations));
}

int testStandaloneMidi();

static void testBetaSafety()
{
    SporaAudioProcessor processor;
    processor.prepareToPlay (48000, 128);
    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    bool finite = true;
    for (float mix : { 0.0f, 0.4f, 1.0f })
    {
        setPlain (processor, spora::pMix, mix);
        for (int block = 0; block < 100; ++block)
        {
            buffer.clear();
            if (block < 5)
            {
                buffer.setSample (0, 0, std::numeric_limits<float>::quiet_NaN());
                buffer.setSample (1, 1, std::numeric_limits<float>::infinity());
                buffer.setSample (0, 2, -std::numeric_limits<float>::infinity());
            }
            processor.processBlock (buffer, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int n = 0; n < 128; ++n)
                    finite &= std::isfinite (buffer.getSample (ch, n))
                           && std::abs (buffer.getSample (ch, n)) <= 1.0f;
        }
    }
    check (finite, "NaN/Inf input cannot escape Dry/Wet output");
    spora::SporaEngine direct;
    direct.prepare (48000, 128);
    bool directFinite = true;
    for (int block = 0; block < 100; ++block)
    {
        buffer.clear();
        if (block < 5)
        {
            buffer.setSample (0, 0, std::numeric_limits<float>::quiet_NaN());
            buffer.setSample (1, 1, std::numeric_limits<float>::infinity());
        }
        direct.process (buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < 128; ++n)
                directFinite &= std::isfinite (buffer.getSample (ch, n));
    }
    check (directFinite, "Engine without wrapper rejects non-finite input");
    setPlain (processor, spora::pMix, 0.0f);
    setPlain (processor, spora::pInputGain, 0.0f);
    setPlain (processor, spora::pOutputGain, 0.0f);
    for (int block = 0; block < 100; ++block)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < 128; ++n) buffer.setSample (ch, n, 0.1f);
        processor.processBlock (buffer, midi);
    }
    check (std::abs (buffer.getSample (0, 127) - 0.1f) < 1.0e-5f,
           "Valid Dry input recovers after non-finite samples");
    for (auto* id : { "freeze1", "freeze2", "freeze3" })
        processor.apvts.getParameter (id)->setValueNotifyingHost (1.0f);
    processor.requestPanic();
    bool off = true;
    for (auto* id : { "freeze1", "freeze2", "freeze3" })
        off &= processor.apvts.getParameter (id)->getValue() == 0.0f;
    check (off, "Panic clears Freeze parameters without an editor");
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::printf ("Spora processor validation harness\n======================================\n");
    testBusLayouts();
    testHostTailPolicy();
    testStateRoundTrip();
    testHostBooleanState();
    testMalformedAndPartialState();
    testInputRoutingAndLifecycle();
    testStateBeforeAndAfterPrepare();
    testProcessorRealtimeCppAllocations();
    testBetaSafety();
    failures += testStandaloneMidi();
    std::printf ("======================================\n%d check(s) failed\n", failures);
    return failures;
}
