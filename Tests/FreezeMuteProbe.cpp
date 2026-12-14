// SporaFreezeMuteProbe - offline probe for "Freeze sound returns when a muted track
// is unmuted". Drives SporaEngine directly through the sequence
//   play -> Freeze 1 ON -> input stops -> mute -> Freeze 1 OFF -> unmute
// under several host behaviours during the mute, and reports what is heard after
// the unmute. It changes nothing in the plugin; it only observes.
//
//   SporaFreezeMuteProbe [--wav <dir>]
//
// Host behaviours during the mute:
//   stop          the host stops calling process(). JUCE's VST3 wrapper then calls
//                 AudioProcessor::reset(), which Spora does not override, so the
//                 engine is left untouched.
//   stop+prepare  as stop, and the host re-activates the plugin on unmute, so
//                 prepareToPlay() (SporaEngine::prepare) runs again.
//   stop+reset    reference only: as stop, but SporaEngine::reset() is called at the
//                 start of the mute. The plugin does not do this today.
//   run           the host keeps calling process() and discards the output.
//
// A control run with Freeze never switched on is made for every case, so sound
// that would be there without Freeze can be told apart from Freeze sound.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include <cmath>
#include <memory>
#include <vector>

#include "engine/SporaEngine.h"

using spora::SporaEngine;
using spora::ParamDesc;

namespace
{
constexpr double probeSampleRate = 48000.0;
constexpr int blockSize = 128;

// Timeline in seconds.
constexpr double playEnd = 3.0;
constexpr double freezeOnAt = 2.0;
constexpr double muteAt = 5.0;
constexpr double freezeOffAt = 5.5;
constexpr double listenAfterUnmute = 4.0;

enum class Host { stop, stopPrepare, stopReset, run };
enum class Floor { silence, noise };

struct ParamSet
{
    const char* name;
    float release, feed, haze, age;
};

const ParamSet paramSets[] =
{
    { "default",      0.0f, 0.0f, 0.3f, 0.25f },
    { "release=inf",  1.0f, 0.0f, 0.3f, 0.25f },
    { "feed=0.6",     0.0f, 0.6f, 0.3f, 0.25f },
    { "haze=0,age=0", 0.0f, 0.0f, 0.0f, 0.0f  },
};

const char* hostName (Host h)
{
    switch (h)
    {
        case Host::stop:        return "stop";
        case Host::stopPrepare: return "stop+prepare";
        case Host::stopReset:   return "stop+reset(ref)";
        case Host::run:         return "run";
    }
    return "?";
}

void setPlain (SporaEngine& e, int index, float plain)
{
    int count = 0;
    const ParamDesc& p = SporaEngine::getParamDescs (count)[index];
    float norm = 0.0f;
    switch (p.type)
    {
        case ParamDesc::Type::Float:  norm = (plain - p.min) / (p.max - p.min); break;
        case ParamDesc::Type::Choice: norm = plain / (float) (p.numChoices - 1); break;
        case ParamDesc::Type::Bool:   norm = plain; break;
    }
    e.setParameter (index, norm);
}

// Plucked notes until playEnd, then nothing. Same signal on both channels.
float playedInput (juce::int64 n)
{
    const double t = (double) n / probeSampleRate;
    if (t >= playEnd)
        return 0.0f;

    static constexpr double noteHz[] = { 220.0, 277.18, 329.63, 440.0 };
    const int note = (int) (t / 0.5);
    const double local = t - 0.5 * note;
    const double f = noteHz[note % 4];
    const double attack = juce::jmin (1.0, local / 0.005);
    const double env = attack * std::exp (-local / 0.6);
    double s = 0.0;
    for (int h = 1; h <= 4; ++h)
        s += std::sin (juce::MathConstants<double>::twoPi * f * h * local) / h;
    return (float) (0.25 * env * s);
}

// Noise floor at about -70 dBFS RMS from a fixed LCG, so every run gets the same noise.
struct FloorNoise
{
    uint32_t state = 12345u;
    float next()
    {
        state = state * 1664525u + 1013904223u;
        const float u = (float) (state >> 8) / 16777216.0f * 2.0f - 1.0f;
        return u * 0.000548f;   // uniform: RMS = 0.000548 / sqrt(3) = -70 dBFS
    }
};

struct RunResult
{
    std::vector<float> beforeMuteL, beforeMuteR;   // 0 .. muteAt
    std::vector<float> afterL, afterR;             // unmute .. +listenAfterUnmute
    int activeGrainsAtUnmute = 0;
    juce::int64 slotGrainsAfterUnmute = 0;
    bool finite = true;
};

double rmsDb (const std::vector<float>& l, const std::vector<float>& r, double from, double to)
{
    const auto a = (size_t) juce::jlimit (0.0, (double) l.size(), from * probeSampleRate);
    const auto b = (size_t) juce::jlimit (0.0, (double) l.size(), to * probeSampleRate);
    if (b <= a)
        return -200.0;
    double acc = 0.0;
    for (size_t i = a; i < b; ++i)
        acc += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]);
    const double rms = std::sqrt (acc / (double) (b - a));
    return rms > 1.0e-10 ? 20.0 * std::log10 (rms) : -200.0;
}

double peakDb (const std::vector<float>& l, const std::vector<float>& r, double from, double to)
{
    const auto a = (size_t) juce::jlimit (0.0, (double) l.size(), from * probeSampleRate);
    const auto b = (size_t) juce::jlimit (0.0, (double) l.size(), to * probeSampleRate);
    float peak = 0.0f;
    for (size_t i = a; i < b; ++i)
        peak = juce::jmax (peak, std::abs (l[i]), std::abs (r[i]));
    return peak > 1.0e-10f ? 20.0 * std::log10 ((double) peak) : -200.0;
}

RunResult runScenario (Host host, Floor floor, const ParamSet& params, bool freeze, double muteSeconds)
{
    auto engine = std::make_unique<SporaEngine>();
    auto& e = *engine;
    e.prepare (probeSampleRate, blockSize);
    setPlain (e, spora::pRelease, params.release);
    setPlain (e, spora::pFeed, params.feed);
    setPlain (e, spora::pHaze, params.haze);
    setPlain (e, spora::pAge, params.age);

    const double unmuteAt = freezeOffAt + muteSeconds;
    const double endAt = unmuteAt + listenAfterUnmute;
    const auto toSamples = [] (double s) { return (juce::int64) std::llround (s * probeSampleRate); };
    const juce::int64 muteStart = toSamples (muteAt);
    const juce::int64 offAt = toSamples (freezeOffAt);
    const juce::int64 onAt = toSamples (freezeOnAt);
    const juce::int64 unmuteStart = toSamples (unmuteAt);
    const juce::int64 total = toSamples (endAt);

    RunResult r;
    FloorNoise noise;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    bool unmuted = false;
    juce::int64 slotGrainsAtUnmute = 0;

    for (juce::int64 pos = 0; pos < total; pos += blockSize)
    {
        // Parameter changes land on block boundaries, as host automation does.
        if (freeze && pos <= onAt && onAt < pos + blockSize)
            setPlain (e, spora::pFreeze1, 1.0f);
        if (freeze && pos <= offAt && offAt < pos + blockSize)
            setPlain (e, spora::pFreeze1, 0.0f);

        const bool muted = pos >= muteStart && pos < unmuteStart;

        if (host == Host::stopReset && pos <= muteStart && muteStart < pos + blockSize)
            e.reset();

        if (! unmuted && pos >= unmuteStart)
        {
            unmuted = true;
            if (host == Host::stopPrepare)
                e.prepare (probeSampleRate, blockSize);
            r.activeGrainsAtUnmute = e.getActiveGrainCount();
            slotGrainsAtUnmute = e.getGrainsFromSlots();
        }

        const bool processes = ! muted || host == Host::run;
        if (! processes)
            continue;

        for (int i = 0; i < blockSize; ++i)
        {
            const juce::int64 n = pos + i;
            float x = playedInput (n);
            if (floor == Floor::noise)
                x += noise.next();
            buffer.setSample (0, i, x);
            buffer.setSample (1, i, x);
        }

        e.process (buffer, midi);

        for (int i = 0; i < blockSize; ++i)
        {
            const float l = buffer.getSample (0, i);
            const float rr = buffer.getSample (1, i);
            if (! std::isfinite (l) || ! std::isfinite (rr))
                r.finite = false;
            if (pos + i < muteStart)
            {
                r.beforeMuteL.push_back (l);
                r.beforeMuteR.push_back (rr);
            }
            else if (pos + i >= unmuteStart)
            {
                r.afterL.push_back (l);
                r.afterR.push_back (rr);
            }
        }
    }

    r.slotGrainsAfterUnmute = e.getGrainsFromSlots() - slotGrainsAtUnmute;
    return r;
}

void writeWav (const juce::File& dir, const juce::String& name, const RunResult& r)
{
    // What a listener hears: the output up to the mute, then the output after the
    // unmute. The muted stretch is left out.
    const int n = (int) (r.beforeMuteL.size() + r.afterL.size());
    juce::AudioBuffer<float> audio (2, n);
    int k = 0;
    for (size_t i = 0; i < r.beforeMuteL.size(); ++i, ++k)
    {
        audio.setSample (0, k, r.beforeMuteL[i]);
        audio.setSample (1, k, r.beforeMuteR[i]);
    }
    for (size_t i = 0; i < r.afterL.size(); ++i, ++k)
    {
        audio.setSample (0, k, r.afterL[i]);
        audio.setSample (1, k, r.afterR[i]);
    }

    const auto file = dir.getChildFile (name + ".wav");
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr)
        return;
    const auto options = juce::AudioFormatWriterOptions{}
                             .withSampleRate (probeSampleRate)
                             .withNumChannels (2)
                             .withBitsPerSample (24);
    auto writer = wav.createWriterFor (stream, options);
    if (writer != nullptr)
        writer->writeFromAudioSampleBuffer (audio, 0, n);
}
} // namespace

int main (int argc, char** argv)
{
    juce::File wavDir;
    for (int i = 1; i + 1 < argc; ++i)
        if (juce::String (argv[i]) == "--wav")
            wavDir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1]);
    if (wavDir != juce::File())
        wavDir.createDirectory();

    std::printf ("SporaFreezeMuteProbe: play 0-%.1f s, Freeze 1 ON at %.1f s, mute at %.1f s, "
                 "Freeze 1 OFF at %.1f s, unmute after the mute length below.\n",
                 playEnd, freezeOnAt, muteAt, freezeOffAt);
    std::printf ("Levels are output dBFS RMS in windows after the unmute (ms). "
                 "'ctl' is the same run with Freeze never on.\n\n");
    std::printf ("%-16s %-8s %-13s %5s | %7s | %7s %7s %7s %7s | %7s | %6s %6s | %7s %7s\n",
                 "host", "floor", "params", "mute",
                 "pre", "0-50", "50-250", "250-1k", "1k-3k", "pk0-1k",
                 "grains", "slotGr", "ctl0-1k", "ctl pk");

    const Host hosts[] = { Host::stop, Host::stopPrepare, Host::stopReset, Host::run };
    const Floor floors[] = { Floor::silence, Floor::noise };
    const double muteLengths[] = { 2.0, 10.0 };

    int nonFinite = 0;
    for (const auto& params : paramSets)
    {
        for (auto floor : floors)
        {
            for (auto host : hosts)
            {
                for (auto muteSeconds : muteLengths)
                {
                    const auto withFreeze = runScenario (host, floor, params, true, muteSeconds);
                    const auto control = runScenario (host, floor, params, false, muteSeconds);
                    if (! withFreeze.finite || ! control.finite)
                        ++nonFinite;

                    const auto& a = withFreeze;
                    std::printf ("%-16s %-8s %-13s %4.0fs | %7.1f | %7.1f %7.1f %7.1f %7.1f | %7.1f | %6d %6lld | %7.1f %7.1f\n",
                                 hostName (host),
                                 floor == Floor::silence ? "silence" : "noise",
                                 params.name, muteSeconds,
                                 rmsDb (a.beforeMuteL, a.beforeMuteR, muteAt - 0.5, muteAt),
                                 rmsDb (a.afterL, a.afterR, 0.0, 0.05),
                                 rmsDb (a.afterL, a.afterR, 0.05, 0.25),
                                 rmsDb (a.afterL, a.afterR, 0.25, 1.0),
                                 rmsDb (a.afterL, a.afterR, 1.0, 3.0),
                                 peakDb (a.afterL, a.afterR, 0.0, 1.0),
                                 a.activeGrainsAtUnmute,
                                 (long long) a.slotGrainsAfterUnmute,
                                 rmsDb (control.afterL, control.afterR, 0.0, 1.0),
                                 peakDb (control.afterL, control.afterR, 0.0, 1.0));

                    if (wavDir != juce::File() && &params == &paramSets[0])
                    {
                        const juce::String base = juce::String (hostName (host)).replace ("+", "-").replace ("(ref)", "")
                            + "_" + (floor == Floor::silence ? "silence" : "noise")
                            + "_mute" + juce::String ((int) muteSeconds) + "s";
                        writeWav (wavDir, base + "_freeze", withFreeze);
                        writeWav (wavDir, base + "_control", control);
                    }
                }
            }
        }
    }

    std::printf ("\n%d run(s) produced non-finite output.\n", nonFinite);
    return nonFinite;
}
