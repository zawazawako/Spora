// SporaFreezeMuteProbe - ホストの呼び出しが止まったあとに何が鳴るかを、エンジンを直接
// 動かして測る道具。プラグインの中身は何も変えず、観測だけをする。
//
//   SporaFreezeMuteProbe [--wav <dir>] [--no-recover]
//
// 基本の流れは「演奏 -> Freeze 1 ON -> 入力が止まる -> ホストが止まる -> Freeze 1 OFF
// -> 再開」。止まっている間のホストのふるまいを、次の型ごとに試す。
//   stop          何の合図もなく process() を呼ばなくなる(Waveform のミュートとバイパス)
//   stop+signal   止まるときに reset() の合図がある(Live のデバイスのバイパス)
//   stop+prepare  再開のときに prepareToPlay() をやり直す
//   stop+reset    参考: 止まるときにエンジンの reset() を呼んだ場合。プラグインはこうしない
//   run           止めずに process() を呼び続け、出力を捨てる(Live のミュート)
//
// stop と stop+signal では、プロセッサと同じ判定で、再開時に recoverAfterPause() を呼ぶ。
// 合図があるか、0.5 秒より長く止まっていたら呼ぶ。--no-recover を付けると呼ばない
// (後始末を入れる前の結果と比べるため)。
//
// Freeze を一度も ON にしない対照の実行を各行に付け、Freeze がなくても鳴る音と区別する。
//
// 表のあとに、次の確かめを行う。
//   live-tail     止まる直前まで演奏する。Freeze なし。止まる前のライブの音が戻るか
//   freeze-kept   止まる直前まで演奏し、Freeze 1 は ON のまま。Freeze は鳴り続けるべき
//   後始末の確かめ  止まっている間に ON、短い停止、コピー中の停止、止まっている間の Panic
//   後始末の重さ  recoverAfterPause() 1 回にかかる時間

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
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

// プロセッサ(PluginProcessor の pauseThresholdMs)と同じ値
constexpr double pauseThresholdSeconds = 0.5;

enum class Host { stop, stopSignal, stopPrepare, stopReset, run };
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
        case Host::stopSignal:  return "stop+signal";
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

// 1 回の実行で、いつ何が起きるか(秒)。負の値は「起きない」
struct Timeline
{
    double playUntil = playEnd;
    double freezeOn = -1.0;     // Freeze 1 を ON にする時刻
    double freezeOff = -1.0;    // Freeze 1 を OFF にする時刻
    double pauseStart = muteAt;
    double pauseEnd = muteAt;
    double panic = -1.0;        // Panic を押す時刻
};

// 基本の流れ: 3 s まで演奏、2 s で ON、5 s で停止、5.5 s で OFF、停止は 5.5 s + muteSeconds まで
Timeline mainTimeline (bool withFreeze, double muteSeconds)
{
    Timeline t;
    t.freezeOn = withFreeze ? freezeOnAt : -1.0;
    t.freezeOff = withFreeze ? freezeOffAt : -1.0;
    t.pauseEnd = freezeOffAt + muteSeconds;
    return t;
}

// Plucked notes until playUntil, then nothing. Same signal on both channels.
float playedInput (juce::int64 n, double playUntil)
{
    const double t = (double) n / probeSampleRate;
    if (t >= playUntil)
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
    std::vector<float> beforeMuteL, beforeMuteR;   // 0 .. pauseStart
    std::vector<float> afterL, afterR;             // pauseEnd .. +listenAfterUnmute
    int activeGrainsAtUnmute = 0;
    juce::int64 slotGrainsAfterUnmute = 0;
    juce::int64 grainsFirstSecondAfterUnmute = 0;   // every source
    bool recovered = false;                         // 再開時に recoverAfterPause() を呼んだか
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

RunResult runScenario (Host host, Floor floor, const ParamSet& params, const Timeline& tl, bool allowRecover)
{
    auto engine = std::make_unique<SporaEngine>();
    auto& e = *engine;
    e.prepare (probeSampleRate, blockSize);
    setPlain (e, spora::pRelease, params.release);
    setPlain (e, spora::pFeed, params.feed);
    setPlain (e, spora::pHaze, params.haze);
    setPlain (e, spora::pAge, params.age);

    const auto toSamples = [] (double s) { return s < 0.0 ? (juce::int64) -1 : (juce::int64) std::llround (s * probeSampleRate); };
    const auto inBlock = [] (juce::int64 at, juce::int64 pos) { return at >= 0 && pos <= at && at < pos + blockSize; };
    const juce::int64 pauseStart = toSamples (tl.pauseStart);
    const juce::int64 pauseEnd = toSamples (tl.pauseEnd);
    const juce::int64 onAt = toSamples (tl.freezeOn);
    const juce::int64 offAt = toSamples (tl.freezeOff);
    const juce::int64 panicAt = toSamples (tl.panic);
    const juce::int64 total = toSamples (tl.pauseEnd + listenAfterUnmute);

    RunResult r;
    FloorNoise noise;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    bool resumed = false;
    bool firstSecondCounted = false;
    juce::int64 slotGrainsAtUnmute = 0;
    juce::int64 grainsAtUnmute = 0;
    const juce::int64 oneSecondAfterUnmute = pauseEnd + toSamples (1.0);

    for (juce::int64 pos = 0; pos < total; pos += blockSize)
    {
        // Parameter changes land on block boundaries, as host automation does.
        if (inBlock (onAt, pos))
            setPlain (e, spora::pFreeze1, 1.0f);
        if (inBlock (offAt, pos))
            setPlain (e, spora::pFreeze1, 0.0f);
        // Panic は画面のボタンなので、ホストが止まっていても押せる
        if (inBlock (panicAt, pos))
            e.panic();

        const bool paused = pos >= pauseStart && pos < pauseEnd;

        if (host == Host::stopReset && inBlock (pauseStart, pos))
            e.reset();

        if (! resumed && pos >= pauseEnd)
        {
            resumed = true;
            if (host == Host::stopPrepare)
                e.prepare (probeSampleRate, blockSize);

            // プロセッサと同じ判定: reset() の合図があるか、しきい値より長く止まっていたら後始末をする
            const bool hostStopped = host == Host::stop || host == Host::stopSignal;
            const bool detected = host == Host::stopSignal
                                  || tl.pauseEnd - tl.pauseStart > pauseThresholdSeconds;
            if (allowRecover && hostStopped && detected)
            {
                e.recoverAfterPause();
                r.recovered = true;
            }

            r.activeGrainsAtUnmute = e.getActiveGrainCount();
            slotGrainsAtUnmute = e.getGrainsFromSlots();
            grainsAtUnmute = e.getTotalGrainsSpawned();
        }
        if (! firstSecondCounted && pos >= oneSecondAfterUnmute)
        {
            firstSecondCounted = true;
            r.grainsFirstSecondAfterUnmute = e.getTotalGrainsSpawned() - grainsAtUnmute;
        }

        const bool processes = ! paused || host == Host::run;
        if (! processes)
            continue;

        for (int i = 0; i < blockSize; ++i)
        {
            const juce::int64 n = pos + i;
            float x = playedInput (n, tl.playUntil);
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
            if (pos + i < pauseStart)
            {
                r.beforeMuteL.push_back (l);
                r.beforeMuteR.push_back (rr);
            }
            else if (pos + i >= pauseEnd)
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

// recoverAfterPause() 1 回にかかる時間(マイクロ秒)。slotsCopying なら、Freeze 1〜3 を
// ON にした直後(3 つともコピーの途中)で止まった、いちばん重い場合を測る
std::vector<double> timeRecovery (double sampleRate, bool slotsCopying, int trials)
{
    std::vector<double> micros;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    for (int trial = 0; trial < trials; ++trial)
    {
        auto engine = std::make_unique<SporaEngine>();
        auto& e = *engine;
        e.prepare (sampleRate, blockSize);

        const int warmBlocks = (int) (sampleRate / blockSize);   // 約 1 秒演奏してリングを埋める
        juce::int64 n = 0;
        for (int b = 0; b < warmBlocks; ++b)
        {
            for (int i = 0; i < blockSize; ++i, ++n)
            {
                const float x = playedInput (n, 1.0e9);
                buffer.setSample (0, i, x);
                buffer.setSample (1, i, x);
            }
            e.process (buffer, midi);
        }

        if (slotsCopying)
        {
            for (int slot = 0; slot < 3; ++slot)
                setPlain (e, spora::pFreeze1 + slot, 1.0f);
            e.process (buffer, midi);   // ON の境目と、最初の 8192 サンプル分のコピー
        }

        const auto t0 = juce::Time::getHighResolutionTicks();
        e.recoverAfterPause();
        const auto t1 = juce::Time::getHighResolutionTicks();
        micros.push_back (1.0e6 * juce::Time::highResolutionTicksToSeconds (t1 - t0));
    }
    return micros;
}
} // namespace

int main (int argc, char** argv)
{
    juce::File wavDir;
    bool recover = true;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        if (arg == "--wav" && i + 1 < argc)
            wavDir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
        else if (arg == "--no-recover")
            recover = false;
    }
    if (wavDir != juce::File())
        wavDir.createDirectory();

    std::printf ("SporaFreezeMuteProbe: play 0-%.1f s, Freeze 1 ON at %.1f s, mute at %.1f s, "
                 "Freeze 1 OFF at %.1f s, unmute after the mute length below.\n",
                 playEnd, freezeOnAt, muteAt, freezeOffAt);
    std::printf ("Recovery on resume: %s\n", recover ? "on (as the plugin does)" : "off (--no-recover)");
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
                    const auto withFreeze = runScenario (host, floor, params, mainTimeline (true, muteSeconds), recover);
                    const auto control = runScenario (host, floor, params, mainTimeline (false, muteSeconds), recover);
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

    // Played right up to the mute. 'live-tail' has no Freeze; 'freeze-kept' turns
    // Freeze 1 ON at 2 s and never turns it off, and its 'ctl' columns are the
    // matching live-tail run.
    std::printf ("\nPlayed right up to the mute at %.1f s; silent input after it. "
                 "'gr@un' = grains sounding at the unmute, 'new1s' = grains started in "
                 "the first second after it.\n\n", muteAt);
    std::printf ("%-12s %-6s %-8s %-13s %5s | %7s | %7s %7s %7s %7s | %6s %6s | %7s %7s\n",
                 "sequence", "host", "floor", "params", "mute",
                 "pre", "0-50", "50-250", "250-1k", "1k-3k",
                 "gr@un", "new1s", "ctl0-1k", "ctl1-3k");

    const Host tailHosts[] = { Host::stop, Host::run };
    for (const auto& params : paramSets)
    {
        for (auto floor : floors)
        {
            for (auto host : tailHosts)
            {
                for (auto muteSeconds : muteLengths)
                {
                    Timeline tailTl = mainTimeline (false, muteSeconds);
                    tailTl.playUntil = muteAt;
                    Timeline keptTl = tailTl;
                    keptTl.freezeOn = freezeOnAt;
                    const auto tail = runScenario (host, floor, params, tailTl, recover);
                    const auto kept = runScenario (host, floor, params, keptTl, recover);
                    if (! tail.finite || ! kept.finite)
                        ++nonFinite;

                    const auto printRow = [&] (const char* name, const RunResult& a, const RunResult* ctl)
                    {
                        std::printf ("%-12s %-6s %-8s %-13s %4.0fs | %7.1f | %7.1f %7.1f %7.1f %7.1f | %6d %6lld | ",
                                     name, hostName (host),
                                     floor == Floor::silence ? "silence" : "noise",
                                     params.name, muteSeconds,
                                     rmsDb (a.beforeMuteL, a.beforeMuteR, muteAt - 0.5, muteAt),
                                     rmsDb (a.afterL, a.afterR, 0.0, 0.05),
                                     rmsDb (a.afterL, a.afterR, 0.05, 0.25),
                                     rmsDb (a.afterL, a.afterR, 0.25, 1.0),
                                     rmsDb (a.afterL, a.afterR, 1.0, 3.0),
                                     a.activeGrainsAtUnmute,
                                     (long long) a.grainsFirstSecondAfterUnmute);
                        if (ctl != nullptr)
                            std::printf ("%7.1f %7.1f\n",
                                         rmsDb (ctl->afterL, ctl->afterR, 0.0, 1.0),
                                         rmsDb (ctl->afterL, ctl->afterR, 1.0, 3.0));
                        else
                            std::printf ("%7s %7s\n", "-", "-");
                    };
                    printRow ("live-tail", tail, nullptr);
                    printRow ("freeze-kept", kept, &tail);

                    if (wavDir != juce::File() && &params == &paramSets[0] && floor == Floor::silence)
                    {
                        const juce::String base = juce::String (hostName (host))
                            + "_mute" + juce::String ((int) muteSeconds) + "s";
                        writeWav (wavDir, "livetail_" + base, tail);
                        writeWav (wavDir, "freezekept_" + base, kept);
                    }
                }
            }
        }
    }

    // 後始末の確かめ。各行は、同じ流れを後始末ありとなしで実行し、並べて出す。
    // 停止は 5.0 s から。params は default。
    struct Check
    {
        const char* name;
        const char* expect;
        Host host;
        Timeline tl;
    };

    Timeline onInPause;      // 止まる直前まで演奏し、止まっている間に ON
    onInPause.playUntil = muteAt;
    onInPause.freezeOn = 5.5;
    onInPause.pauseEnd = 7.5;

    Timeline shortPause;     // 0.3 秒だけ止まり、その間に OFF
    shortPause.freezeOn = freezeOnAt;
    shortPause.freezeOff = 5.1;
    shortPause.pauseEnd = 5.3;

    Timeline copyPause;      // ON にしてすぐ(コピーの途中で)止まり、ON のまま再開
    copyPause.playUntil = muteAt;
    copyPause.freezeOn = 4.99;
    copyPause.pauseEnd = 7.5;

    Timeline keptLong;       // 比較用: ON から 3 秒たってから止まり、ON のまま再開
    keptLong.playUntil = muteAt;
    keptLong.freezeOn = freezeOnAt;
    keptLong.pauseEnd = 7.5;

    Timeline panicInPause;   // ON のまま止まり、止まっている間に Panic
    panicInPause.playUntil = muteAt;
    panicInPause.freezeOn = freezeOnAt;
    panicInPause.pauseEnd = 7.5;
    panicInPause.panic = 6.0;

    const Check checks[] =
    {
        { "on-in-pause",    "silent",            Host::stop,       onInPause },
        { "short-silent",   "fade (limit)",      Host::stop,       shortPause },
        { "short-signal",   "silent",            Host::stopSignal, shortPause },
        { "copy-pause",     "Freeze continues",  Host::stop,       copyPause },
        { "kept-long",      "Freeze continues",  Host::stop,       keptLong },
        { "panic-in-pause", "silent",            Host::stop,       panicInPause },
    };

    std::printf ("\nRecovery checks: pause from %.1f s, params default. 'rec' = recoverAfterPause() was called. "
                 "'no-rec' columns are the same run without it.\n\n", muteAt);
    std::printf ("%-15s %-12s %-8s %-17s %5s | %3s | %7s %7s %7s %7s | %7s | %7s %7s\n",
                 "check", "host", "floor", "expect", "pause", "rec",
                 "0-50", "50-250", "250-1k", "1k-3k", "pk0-1k", "no-rec", "nr1-3k");

    for (const auto& c : checks)
    {
        for (auto floor : floors)
        {
            const auto a = runScenario (c.host, floor, paramSets[0], c.tl, recover);
            const auto ref = runScenario (c.host, floor, paramSets[0], c.tl, false);
            if (! a.finite || ! ref.finite)
                ++nonFinite;

            std::printf ("%-15s %-12s %-8s %-17s %4.1fs | %3s | %7.1f %7.1f %7.1f %7.1f | %7.1f | %7.1f %7.1f\n",
                         c.name, hostName (c.host),
                         floor == Floor::silence ? "silence" : "noise",
                         c.expect, c.tl.pauseEnd - c.tl.pauseStart,
                         a.recovered ? "yes" : "no",
                         rmsDb (a.afterL, a.afterR, 0.0, 0.05),
                         rmsDb (a.afterL, a.afterR, 0.05, 0.25),
                         rmsDb (a.afterL, a.afterR, 0.25, 1.0),
                         rmsDb (a.afterL, a.afterR, 1.0, 3.0),
                         peakDb (a.afterL, a.afterR, 0.0, 1.0),
                         rmsDb (ref.afterL, ref.afterR, 0.0, 1.0),
                         rmsDb (ref.afterL, ref.afterR, 1.0, 3.0));

            if (wavDir != juce::File() && floor == Floor::silence)
            {
                writeWav (wavDir, juce::String ("check_") + c.name, a);
                writeWav (wavDir, juce::String ("check_") + c.name + "_norec", ref);
            }
        }
    }

    // 後始末の重さ。ブロックの長さ(128 サンプル)と比べる
    std::printf ("\nRecovery cost (us), 25 trials each. Block = %d samples.\n\n", blockSize);
    std::printf ("%-8s %-22s | %8s %8s | %8s\n", "rate", "case", "median", "max", "block");
    for (double rate : { 48000.0, 96000.0, 192000.0 })
    {
        for (bool copying : { false, true })
        {
            auto us = timeRecovery (rate, copying, 25);
            std::sort (us.begin(), us.end());
            std::printf ("%-8.0f %-22s | %8.1f %8.1f | %8.1f\n",
                         rate, copying ? "3 slots mid-copy" : "ring only",
                         us[us.size() / 2], us.back(), 1.0e6 * blockSize / rate);
        }
    }

    std::printf ("\n%d run(s) produced non-finite output.\n", nonFinite);
    return nonFinite;
}
