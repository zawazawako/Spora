// SporaGoldenRender - renders fixed inputs through the real processor (without its
// editor) and either writes the output as a reference or compares the output with
// a reference written earlier. Used to show that a refactor leaves the sound
// byte-for-byte unchanged, or to measure how far a deliberate change moves it.
//
//   SporaGoldenRender --write <dir>     render every scenario and store it in <dir>
//   SporaGoldenRender --compare <dir>   render again and compare with <dir>
//   SporaGoldenRender --self-check      render every scenario twice and compare
//   --input-dir <dir>                   also render each WAV file found in <dir>
//
// Every input is generated from fixed formulas or a fixed-seed LCG, and the engine's
// own random generator has a fixed seed, so two renders of the same sources must
// match exactly. Compare only builds made with the same compiler and settings: a
// different optimisation level may change the last bits of the float results.
// The exit code is the number of scenarios that differ (or failed).

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <vector>

#include "PluginProcessor.h"

namespace
{
//==============================================================================
// Inputs

// Plucked notes on a four-note cycle, the same on both channels.
float plucks (double t, double endSec)
{
    if (t >= endSec)
        return 0.0f;
    static constexpr double noteHz[] = { 196.0, 246.94, 293.66, 392.0, 329.63, 220.0 };
    const int note = (int) (t / 0.4);
    const double local = t - 0.4 * note;
    const double f = noteHz[note % 6];
    const double env = juce::jmin (1.0, local / 0.004) * std::exp (-local / 0.5);
    double s = 0.0;
    for (int h = 1; h <= 5; ++h)
        s += std::sin (juce::MathConstants<double>::twoPi * f * h * local) / (h * h);
    return (float) (0.3 * env * s);
}

// Fixed-seed uniform noise.
struct Lcg
{
    uint32_t state;
    explicit Lcg (uint32_t seed) : state (seed) {}
    float next()
    {
        state = state * 1664525u + 1013904223u;
        return (float) (state >> 8) / 16777216.0f * 2.0f - 1.0f;
    }
};

// One input sample pair for time t (seconds). Stateful generators keep their state
// in the closure, so each render must build a fresh generator.
using InputFn = std::function<void (double t, float& l, float& r)>;

InputFn makePlucks (double endSec)
{
    return [endSec] (double t, float& l, float& r) { l = r = plucks (t, endSec); };
}

// Noise bursts of 0.6 s every 1.5 s, then silence, over a -70 dBFS floor.
InputFn makeNoiseBursts (double endSec)
{
    auto noise = std::make_shared<Lcg> (2024u);
    auto floor = std::make_shared<Lcg> (77u);
    return [=] (double t, float& l, float& r)
    {
        const double local = std::fmod (t, 1.5);
        const bool on = t < endSec && local < 0.6;
        const double env = on ? juce::jmin (1.0, local / 0.01) * juce::jmin (1.0, (0.6 - local) / 0.05) : 0.0;
        const float x = (float) (0.1 * env) * noise->next();
        const float fl = 0.000548f * floor->next();
        l = x + fl;
        r = x * 0.8f + fl;
    };
}

// Left: log sine sweep 60 Hz - 8 kHz with tremolo. Right: plucks. Exercises the
// input routing with different material on each channel.
InputFn makeSweepAndPlucks (double lengthSec)
{
    return [lengthSec] (double t, float& l, float& r)
    {
        const double f0 = 60.0, f1 = 8000.0;
        const double k = std::log (f1 / f0) / lengthSec;
        const double phase = juce::MathConstants<double>::twoPi * f0 * (std::exp (k * t) - 1.0) / k;
        const double trem = 0.6 + 0.4 * std::sin (juce::MathConstants<double>::twoPi * 3.0 * t);
        l = (float) (0.2 * trem * std::sin (phase));
        r = plucks (t, lengthSec);
    };
}

// Clicks every 0.25 s.
InputFn makeClicks()
{
    return [] (double t, float& l, float& r)
    {
        const double local = std::fmod (t, 0.25);
        l = r = local < 0.0005 ? (float) (0.5 * (1.0 - local / 0.0005)) : 0.0f;
    };
}

// Reads a WAV file into memory and plays it once, then silence.
InputFn makeFileInput (const juce::File& file, double& lengthSec)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return {};
    auto data = std::make_shared<juce::AudioBuffer<float>> ((int) reader->numChannels,
                                                            (int) reader->lengthInSamples);
    reader->read (data.get(), 0, (int) reader->lengthInSamples, 0, true, true);
    const double fileRate = reader->sampleRate;
    lengthSec = (double) reader->lengthInSamples / fileRate;
    return [data, fileRate] (double t, float& l, float& r)
    {
        // Nearest sample: the reference only needs to be deterministic.
        const int i = (int) (t * fileRate);
        if (i >= data->getNumSamples())
        {
            l = r = 0.0f;
            return;
        }
        l = data->getSample (0, i);
        r = data->getSample (juce::jmin (1, data->getNumChannels() - 1), i);
    };
}

//==============================================================================
// Scenarios

struct ParamEvent
{
    double atSec;
    const char* id;
    float plain;
};

struct Scenario
{
    juce::String name;
    double sampleRate = 48000.0;
    std::vector<int> blockSizes { 128 };   // cycled
    double lengthSec = 10.0;
    bool monoInput = false;
    std::function<InputFn()> input;
    std::vector<ParamEvent> events;        // sorted by time
    std::vector<double> panicAt;
};

// Steps every float parameter through a few values, one parameter at a time, and
// cycles the choice parameters. Times start at `fromSec`.
std::vector<ParamEvent> automationSweep (double fromSec, double step)
{
    std::vector<ParamEvent> ev;
    double t = fromSec;
    const auto add = [&] (const char* id, std::initializer_list<float> values)
    {
        for (auto v : values)
        {
            ev.push_back ({ t, id, v });
            t += step;
        }
    };
    add ("clock", { 0.2f, 0.85f, 0.5f });
    add ("blur", { 0.0f, 1.0f, 0.4f });
    add ("age", { 0.8f, 0.0f, 0.25f });
    add ("spread", { 0.0f, 1.0f, 0.6f });
    add ("mix", { 1.0f, 0.2f, 0.5f });
    add ("pitch", { 0.0f, 1.0f, 3.0f, 4.0f, 2.0f });
    add ("haze", { 1.0f, 0.0f, 0.3f });
    add ("chance", { 0.5f, 1.0f, -0.4f, -1.0f, 0.0f });
    add ("clockRand", { 0.6f, -0.7f, 0.0f });
    add ("decay", { 0.7f, 0.0f });
    add ("feed", { 0.5f, 0.0f });
    add ("monoOut", { 1.0f, 0.0f });
    add ("inputGain", { 6.0f, -12.0f, 0.0f });
    add ("outputGain", { 3.0f, -3.0f });
    add ("inputSource", { 1.0f, 2.0f, 0.0f, 3.0f });
    return ev;
}

std::vector<Scenario> builtInScenarios()
{
    std::vector<Scenario> list;

    {
        Scenario s;
        s.name = "default_plucks_48k_128";
        s.lengthSec = 12.0;
        s.input = [] { return makePlucks (8.0); };
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "automation_48k_128";
        s.input = [] { return makePlucks (30.0); };
        s.events = automationSweep (0.5, 0.3);
        s.lengthSec = s.events.back().atSec + 3.0;
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "freeze_cycle_48k_128";
        s.lengthSec = 14.0;
        s.input = [] { return makePlucks (7.0); };
        s.events = {
            { 2.0, "freeze1", 1.0f }, { 3.0, "freeze2", 1.0f },
            { 4.0, "freeze1Level", -18.0f },
            { 5.0, "freeze1", 0.0f }, { 5.4, "freeze1", 1.0f },     // re-ON during the fade
            { 6.0, "freeze3", 1.0f }, { 6.05, "freeze3", 0.0f },    // OFF during the copy
            { 7.5, "freeze2Level", 0.0f },
            { 9.0, "freeze1", 0.0f }, { 9.0, "freeze2", 0.0f },
        };
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "release_hold_48k_128";
        s.lengthSec = 18.0;
        s.input = [] { return makeNoiseBursts (6.0); };
        s.events = { { 0.0, "release", 0.5f }, { 9.0, "release", 1.0f }, { 12.0, "release", 0.2f } };
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "feed_haze_stress_44k_64";
        s.sampleRate = 44100.0;
        s.blockSizes = { 64 };
        s.lengthSec = 10.0;
        s.input = [] { return makeSweepAndPlucks (6.0); };
        s.events = { { 0.0, "feed", 1.0f }, { 0.0, "haze", 1.0f }, { 0.0, "age", 1.0f },
                     { 0.0, "inputSource", 0.0f }, { 4.0, "freeze1", 1.0f } };
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "sync_96k_512";
        s.sampleRate = 96000.0;
        s.blockSizes = { 512 };
        s.lengthSec = 8.0;
        s.input = [] { return makeClicks(); };
        s.events = { { 0.0, "clockSync", 1.0f }, { 0.0, "bpm", 90.0f },
                     { 2.0, "syncDiv", 7.0f }, { 4.0, "clockRand", 0.8f },
                     { 6.0, "syncDiv", 9.0f }, { 6.0, "clockRand", -0.5f } };
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "irregular_blocks_48k";
        s.blockSizes = { 1, 17, 128, 511, 64, 2048, 3, 256 };
        s.lengthSec = 10.0;
        s.input = [] { return makePlucks (7.0); };
        s.events = { { 1.0, "chance", 0.8f }, { 3.0, "pitch", 0.0f }, { 4.0, "freeze1", 1.0f },
                     { 6.0, "freeze1", 0.0f }, { 6.5, "decay", 0.5f } };
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "panic_48k_128";
        s.lengthSec = 9.0;
        s.input = [] { return makePlucks (5.0); };
        s.events = { { 1.5, "freeze1", 1.0f }, { 2.0, "feed", 0.6f }, { 2.0, "release", 0.6f } };
        s.panicAt = { 4.0 };
        list.push_back (s);
    }
    {
        // Loud enough to drive the output soft clip, which the other scenarios do not reach.
        Scenario s;
        s.name = "hot_output_48k_128";
        s.lengthSec = 8.0;
        s.input = [] { return makePlucks (6.0); };
        s.events = { { 0.0, "inputGain", 12.0f }, { 0.0, "outputGain", 6.0f },
                     { 0.0, "mix", 0.8f }, { 3.0, "feed", 0.8f } };
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "mono_in_48k_128";
        s.monoInput = true;
        s.lengthSec = 8.0;
        s.input = [] { return makeNoiseBursts (5.0); };
        s.events = { { 2.0, "inputSource", 1.0f }, { 4.0, "monoOut", 1.0f } };
        list.push_back (s);
    }
    return list;
}

//==============================================================================
// Rendering

juce::AudioProcessor::BusesLayout layoutFor (const juce::AudioChannelSet& in,
                                             const juce::AudioChannelSet& out)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (in);
    layout.outputBuses.add (out);
    return layout;
}

void setPlain (SporaAudioProcessor& p, const char* id, float plain)
{
    auto* parameter = p.apvts.getParameter (id);
    jassert (parameter != nullptr);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (plain));
}

// Interleaved stereo output of one scenario.
std::vector<float> render (const Scenario& s)
{
    SporaAudioProcessor processor;
    processor.setBusesLayout (layoutFor (s.monoInput ? juce::AudioChannelSet::mono()
                                                     : juce::AudioChannelSet::stereo(),
                                         juce::AudioChannelSet::stereo()));
    int maxBlock = 0;
    for (auto b : s.blockSizes)
        maxBlock = juce::jmax (maxBlock, b);
    processor.prepareToPlay (s.sampleRate, maxBlock);

    auto input = s.input();
    const auto total = (juce::int64) std::llround (s.lengthSec * s.sampleRate);
    std::vector<float> out;
    out.reserve ((size_t) total * 2);

    juce::AudioBuffer<float> buffer (2, maxBlock);
    juce::MidiBuffer midi;
    size_t nextEvent = 0;
    size_t nextPanic = 0;
    size_t blockIndex = 0;

    for (juce::int64 pos = 0; pos < total;)
    {
        const int n = (int) juce::jmin ((juce::int64) s.blockSizes[blockIndex++ % s.blockSizes.size()],
                                        total - pos);
        const double blockStart = (double) pos / s.sampleRate;

        // Events and Panic land on the first block that starts at or after their time.
        while (nextEvent < s.events.size() && s.events[nextEvent].atSec <= blockStart)
        {
            setPlain (processor, s.events[nextEvent].id, s.events[nextEvent].plain);
            ++nextEvent;
        }
        while (nextPanic < s.panicAt.size() && s.panicAt[nextPanic] <= blockStart)
        {
            processor.requestPanic();
            ++nextPanic;
        }

        buffer.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            input ((double) (pos + i) / s.sampleRate, l, r);
            buffer.setSample (0, i, l);
            buffer.setSample (1, i, s.monoInput ? 0.0f : r);
        }

        processor.processBlock (buffer, midi);

        for (int i = 0; i < n; ++i)
        {
            out.push_back (buffer.getSample (0, i));
            out.push_back (buffer.getSample (1, i));
        }
        pos += n;
    }
    return out;
}

uint64_t fnv1a (const std::vector<float>& data)
{
    uint64_t h = 1469598103934665603ull;
    const auto* bytes = reinterpret_cast<const unsigned char*> (data.data());
    for (size_t i = 0; i < data.size() * sizeof (float); ++i)
    {
        h ^= bytes[i];
        h *= 1099511628211ull;
    }
    return h;
}

struct Difference
{
    bool identical = true;
    size_t firstIndex = 0;
    float maxAbs = 0.0f;
    double diffRelDb = -200.0;   // RMS of the difference relative to the RMS of the reference
};

Difference compare (const std::vector<float>& reference, const std::vector<float>& now)
{
    Difference d;
    if (reference.size() != now.size())
    {
        d.identical = false;
        d.diffRelDb = 0.0;
        return d;
    }
    double refSq = 0.0, diffSq = 0.0;
    for (size_t i = 0; i < now.size(); ++i)
    {
        const float delta = now[i] - reference[i];
        if (std::memcmp (&now[i], &reference[i], sizeof (float)) != 0 && d.identical)
        {
            d.identical = false;
            d.firstIndex = i;
        }
        d.maxAbs = juce::jmax (d.maxAbs, std::abs (delta));
        refSq += (double) reference[i] * reference[i];
        diffSq += (double) delta * delta;
    }
    if (! d.identical && diffSq > 0.0 && refSq > 0.0)
        d.diffRelDb = 10.0 * std::log10 (diffSq / refSq);
    return d;
}

bool writeFloats (const juce::File& file, const std::vector<float>& data)
{
    file.deleteFile();
    juce::FileOutputStream stream (file);
    return stream.openedOk() && stream.write (data.data(), data.size() * sizeof (float));
}

std::vector<float> readFloats (const juce::File& file)
{
    juce::MemoryBlock block;
    if (! file.loadFileAsData (block))
        return {};
    std::vector<float> data (block.getSize() / sizeof (float));
    std::memcpy (data.data(), block.getData(), data.size() * sizeof (float));
    return data;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    enum class Mode { none, write, compare, selfCheck } mode = Mode::none;
    juce::File dir, inputDir;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        const bool hasValue = i + 1 < argc;
        if (arg == "--write" && hasValue)        { mode = Mode::write;   dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]); }
        else if (arg == "--compare" && hasValue) { mode = Mode::compare; dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]); }
        else if (arg == "--self-check")          { mode = Mode::selfCheck; }
        else if (arg == "--input-dir" && hasValue) { inputDir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]); }
    }
    if (mode == Mode::none)
    {
        std::printf ("usage: SporaGoldenRender (--write <dir> | --compare <dir> | --self-check) [--input-dir <dir>]\n");
        return 1;
    }

    auto scenarios = builtInScenarios();
    if (inputDir.isDirectory())
    {
        for (const auto& file : inputDir.findChildFiles (juce::File::findFiles, false, "*.wav"))
        {
            for (int variant = 0; variant < 2; ++variant)
            {
                double fileSec = 0.0;
                if (! makeFileInput (file, fileSec))
                    continue;
                Scenario s;
                s.name = "file_" + file.getFileNameWithoutExtension() + (variant == 0 ? "_default" : "_automation");
                s.input = [file] { double unused = 0.0; return makeFileInput (file, unused); };
                if (variant == 1)
                    s.events = automationSweep (0.5, juce::jmax (0.1, fileSec / 50.0));
                const double lastEvent = s.events.empty() ? 0.0 : s.events.back().atSec;
                s.lengthSec = juce::jmax (fileSec, lastEvent) + 4.0;
                scenarios.push_back (s);
            }
        }
    }

    if (mode == Mode::write)
        dir.createDirectory();

    int differing = 0;
    juce::String manifest;
    for (const auto& s : scenarios)
    {
        const auto out = render (s);
        const auto hash = fnv1a (out);
        const auto file = dir.getChildFile (s.name + ".f32");
        double sumSq = 0.0;
        float peak = 0.0f;
        for (auto x : out)
        {
            sumSq += (double) x * x;
            peak = juce::jmax (peak, std::abs (x));
        }
        const double rms = std::sqrt (sumSq / (double) juce::jmax ((size_t) 1, out.size()));
        juce::String line = s.name.paddedRight (' ', 34)
                          + juce::String::toHexString ((juce::int64) hash).paddedLeft ('0', 16)
                          + "  " + juce::String ((int) (out.size() / 2)) + " frames"
                          + "  rms " + juce::String (juce::Decibels::gainToDecibels (rms), 1) + " dB"
                          + "  peak " + juce::String (juce::Decibels::gainToDecibels ((double) peak), 1) + " dB";

        if (mode == Mode::write)
        {
            if (! writeFloats (file, out))
            {
                line << "  WRITE FAILED";
                ++differing;
            }
            manifest << line << "\n";
        }
        else if (mode == Mode::compare)
        {
            const auto reference = readFloats (file);
            if (reference.empty())
            {
                line << "  NO REFERENCE";
                ++differing;
            }
            else
            {
                const auto d = compare (reference, out);
                if (d.identical)
                    line << "  identical";
                else
                {
                    ++differing;
                    line << "  DIFFERS: first frame " << (int) (d.firstIndex / 2)
                         << " (" << juce::String ((double) (d.firstIndex / 2) / s.sampleRate, 3) << " s)"
                         << ", max |diff| " << juce::String (d.maxAbs, 8)
                         << ", diff " << juce::String (d.diffRelDb, 1) << " dB rel. reference";
                }
            }
        }
        else
        {
            const auto again = render (s);
            const auto d = compare (out, again);
            line << (d.identical ? "  repeatable" : "  NOT REPEATABLE");
            if (! d.identical)
                ++differing;
        }
        std::printf ("%s\n", line.toRawUTF8());
    }

    if (mode == Mode::write)
        dir.getChildFile ("manifest.txt").replaceWithText (manifest);

    const char* outcome = "not repeatable";
    if (mode == Mode::compare)
        outcome = "differ";
    else if (mode == Mode::write)
        outcome = "failed";
    std::printf ("%d scenario(s) %s.\n", differing, outcome);
    return differing;
}
