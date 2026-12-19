#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "RingBuffer.h"
#include "GrainEngine.h"
#include "GrainScheduler.h"
#include "AgeChain.h"
#include "HazeDiffuser.h"
#include "FeedPath.h"
#include "FreezeSlots.h"

namespace spora
{

//==============================================================================
// Parameter descriptors (PLAN §1 / §2.0). IDs are frozen: never change or remove.
struct ParamDesc
{
    enum class Type { Float, Choice, Bool };

    const char* id;          // identical to the APVTS parameter ID
    const char* name;
    Type type;
    float min = 0.0f, max = 1.0f, def = 0.0f;      // Float
    const char* const* choices = nullptr;          // Choice
    int numChoices = 0, defaultIndex = 0;          // Choice
    bool defaultOn = false;                        // Bool
};

// Existing values must never change (state compatibility). Append new params only.
enum ParamIndex
{
    pClock = 0, pBlur, pAge, pFeed, pSpread, pMix, pPitch,
    pFreeze1, pFreeze2, pFreeze3, pMonoOut, pInputGain, pOutputGain,
    pHaze,
    // `pitchMode` (direction 0710_1) occupied this slot; it is removed and replaced
    // by `chance` here (direction 0710_2 §1). Both are unreleased dev-only IDs, so
    // this reuse of the last enum slot carries no host-compatibility cost (PLAN §1
    // pre-release amendment note).
    pChance,
    // Clock BPM sync + clock randomize + Decay (direction 0710_3 §1). Appended at the
    // end of the enum; all values above are unchanged (PLAN §1: append only).
    pClockSync, pSyncDiv, pBpm, pClockRand, pDecay,
    // Release - input-stop capture hold (PLAN §3.12, direction 0711_1 §1). Appended
    // at the very end; all values above are unchanged (PLAN §1: append only).
    pRelease,
    // Per-slot Freeze levels (direction 0730_4). Appended only: all prior indices
    // and parameter IDs remain unchanged.
    pFreeze1Level, pFreeze2Level, pFreeze3Level,
    // Input bus source (direction 0730_7). Appended only. The default preserves
    // the existing stereo input path.
    pInputSource,
    numParams
};

//==============================================================================
// DSP core. Depends only on juce_core / juce_audio_basics (PLAN §2.0).
class SporaEngine
{
public:
    SporaEngine();

    void prepare (double sampleRate, int maxBlockSize);
    void process (juce::AudioBuffer<float>& io, const juce::MidiBuffer& midi);
    void reset();
    void panic();
    void recoverAfterPause() noexcept;

    // normalized: 0..1 across the descriptor range. Smoothing happens inside.
    void setParameter (int index, float normalized);

    // Host tempo, read by PluginProcessor::processBlock from the PlayHead (PLAN §2.0
    // keeps juce_audio_processors out of the engine, so only the plain BPM double
    // crosses the boundary). 0 or negative means "no host tempo available", in which
    // case the `bpm` parameter is used instead when clockSync = Sync (direction
    // 0710_3 §2). Safe to call once per block from the audio thread; recompute is
    // skipped when the value has not changed.
    void setHostTempo (double bpmOrZero) noexcept;

    static const ParamDesc* getParamDescs (int& count);

    // observation hooks for the offline self-test harness (not used by the plugin)
    int getActiveGrainCount() const noexcept       { return grains.activeCount(); }
    juce::int64 getTotalGrainsSpawned() const noexcept { return grains.totalSpawned(); }
    juce::int64 getTotalGrainsRejected() const noexcept{ return grains.totalRejected(); }
    juce::int64 getTotalGrainsReversed() const noexcept{ return grains.totalReversed(); }
    juce::int64 getFireEventCount() const noexcept { return sched.fireEventCount(); }
    juce::int64 getGrainsFromSlots() const noexcept { return grainsFromSlots; }   // harness observation
    double getFireIntervalCV() const noexcept      { return sched.fireIntervalCV(); }

    // Feed watchdog observation hooks (PLAN §3.6, direction 0709_3 §3; self-test use)
    float getWatchdogGainMin() const noexcept      { return watchdogGainMin; }
    void  resetWatchdogStats() noexcept            { watchdogGainMin = 1.0f; }

    // Release capture-hold observation hooks (self-test/diagnostic use only): plain
    // reads of the state machine, safe to call from the harness between blocks.
    // 0 = active, 1 = held, 2 = expired.
    int getCaptureStateDebug() const noexcept      { return (int) captureState; }
    int getRingWriteIndexDebug() const noexcept    { return ring.writeIndex(); }
    int getLastLoudIdxDebug() const noexcept       { return lastLoudIdx; }
    int getFreezeHeadDebug (int slot) const noexcept { return freezeSlots.headIndex (slot); }

private:
    static float softClip (float x) noexcept;   // transparent below knee, tanh above, |y| < 1

    int fireGrains (int count, int forcedFreezeSlot = -1,
                    int forcedLengthSamples = 0,
                    bool fastAttackWindow = false) noexcept;
    void updateWatchdog (float writeVal) noexcept;   // feed-path energy monitor (PLAN §3.6)
    float processFeedPath (float wetMono, float smoothedFeedGain) noexcept;

    // Recomputes the scheduler's Sync period from clockSync/syncDiv/bpm/hostBpm, but
    // only when one of those inputs actually changed (direction 0710_3 §2: no
    // unconditional per-block recompute). Called from setParameter() and
    // setHostTempo().
    void updateSyncPeriod() noexcept;

    void resetHoldState() noexcept;
    bool isFreezeOn (int slot) const noexcept;

    double sr = 48000.0;
    int    maxBlock = 0;
    bool   prepared = false;

    std::array<float, numParams> plainValue {}; // de-normalized targets

    juce::SmoothedValue<float> inputGainSm, outputGainSm, mixSm, monoSm;
    juce::SmoothedValue<float> ageSm, feedGainSm;
    std::array<juce::SmoothedValue<float>, FreezeSlots::numSlots> freezeLevelSm;
    std::array<float, FreezeSlots::numSlots> freezeLevelGainCurrent {};

    RingBuffer     ring;
    FreezeSlots    freezeSlots;   // 3 snapshot slots (PLAN §3.7, direction 0711_3)
    GrainEngine    grains;
    GrainScheduler sched;
    HazeDiffuser   diffuser;    // wet-bus diffusion (PLAN §3.10, direction 0709_2); sits
                                 // between grain synthesis and AgeChain (see process())
    AgeChain       ageChain;
    FeedPath       feedPath;
    juce::Random   rng { 0x51023a };            // engine-owned, audio thread only (PLAN §3.2)

    // wow: shared sine LFO driving the granular read-position offset (PLAN §3.5,
    // direction 0709_3 §2). Lives in the engine, not AgeChain, because every grain
    // must read the same offset on a given sample.
    double wowPhase = 0.0;
    double wowPhaseInc = 0.0;      // 2*pi*0.7 Hz / sr

    // flutter: fast, irregular wobble layered on top of wow (PLAN §3.5, direction
    // 0710_2 §3.2). One-pole-smoothed uniform noise, ~6 Hz cutoff; its offset is
    // summed with the wow offset before being handed to GrainEngine::renderAdd, so
    // the renderAdd signature (one shared offset) does not change.
    float  flutterState = 0.0f;
    float  flutterCoeff = 0.0f;        // one-pole pole, recomputed once in prepare()
    float  flutterNorm = 1.0f;         // undoes the one-pole's amplitude shrink, prepare()-computed

    // feed path state (PLAN §3.6, direction 0709_3 §3)
    float feedReturn = 0.0f;       // one-sample-delayed feedback added at the ring write
    float dcPrevIn = 0.0f, dcPrevOut = 0.0f;   // 1st-order 20 Hz HPF (DC blocker) state
    float dcR = 0.0f;                          // HPF pole, recomputed in prepare()

    float watchdogGain = 1.0f;
    float watchdogGainMin = 1.0f;    // minimum observed since reset()/resetWatchdogStats()
    float watchdogRmsSq = 0.0f;      // one-pole average of the write-value's square
    float watchdogRmsCoeff = 0.0f;   // 50 ms time constant, recomputed in prepare()
    float watchdogDownCoeff = 0.0f;  // 10 ms time constant (gain falling)
    float watchdogUpCoeff = 0.0f;    // 500 ms time constant (gain recovering)

    // BPM sync (PLAN §3.2, direction 0710_3 §2). hostBpm crosses the juce_audio_
    // processors boundary as a plain double set once per block by the wrapper; the
    // last* fields let updateSyncPeriod() skip its (cheap, but not free-per-sample)
    // recompute unless clockSync/syncDiv/bpm/hostBpm actually changed. Defaults mirror
    // the descriptor defaults (clockSync=Free, syncDiv="1/4"=index 4, bpm=120,
    // hostBpm=0) so the first updateSyncPeriod() call after prepare() is a no-op
    // exactly when nothing has changed from those defaults.
    double hostBpm = 0.0;
    bool   lastSyncOn = false;
    int    lastSyncDivIdx = 4;
    double lastBpmParam = 120.0;
    double lastHostBpmUsed = 0.0;

    // Decay: material-age falloff plus a per-grain monotonic lifetime envelope.
    // It has no shared generation gate or onset state (direction 0730_5).
    float decayTau = 8.0f;
    float grainDecayMul = 1.0f;
    int   decayToMinus60Samples = 1;
    float lastDecayForTau = -1.0f;

    // Bounded Freeze maintenance layer (direction 0730_3): one 250 ms grain every
    // 125 ms for each ON slot, hence at most two maintenance voices per slot.
    std::array<int, FreezeSlots::numSlots> freezeMaintenanceCountdown {};
    int freezeMaintenanceLengthSamples = 1;

    // Release: input-stop capture-hold state machine (PLAN §3.12, direction 0711_1;
    // adaptive thresholds added 2026-07-11). Tracks the *pre-feed* input's envelope
    // (one-pole |inputMono| follower, attack 2 ms / release 50 ms, coefficients
    // computed once in prepare()) and gates ring-buffer writes so grains keep
    // reading the last-heard material once the input stops, instead of reading into
    // freshly-recorded near-silence. release == 0 keeps writes/audio behaviour
    // identical to before 0711_1, while the internal latch still follows new input
    // so a later knob raise cannot revive an ended sound (direction 0730_1).
    enum class CaptureState { active, held, expired };
    CaptureState captureState = CaptureState::active;
    float       captureEnv = 0.0f;          // one-pole |inputMono| follower
    float       envAttackCoeff = 0.0f;      // 2 ms attack, prepare()-computed
    float       envReleaseCoeff = 0.0f;     // 50 ms release, prepare()-computed

    // Signal-adaptive open/close thresholds (2026-07-11 fix, PLAN §3.12 amendment):
    // fixed absolute thresholds could not close on a raised noise floor, and could
    // not open on a quiet performance peak. capturePeak/captureFloor are tracked
    // unconditionally (same cadence as captureEnv) and combined into per-sample
    // closeThr/openThr - see process(). All coefficients are prepare()-computed;
    // the per-sample cost is a handful of multiplies/compares (PLAN §0 rule: no
    // pow()/exp() in the audio inner loop).
    float       capturePeak = 0.0f;         // recent-peak follower, ~3 s decay
    float       peakDecayCoeff = 0.0f;      // exp(-1/(3.0*sr)), prepare()-computed
    float       captureFloor = 0.0f;        // noise-floor follower, asymmetric one-pole
    float       floorFastCoeff = 0.0f;      // 50 ms, used when absIn < captureFloor (tracks down fast)
    float       floorSlowCoeff = 0.0f;      // 10 s, used when absIn > captureFloor (rises slowly)

    int         closeStreak = 0;            // consecutive samples with env < close threshold
    int         closeStreakSamples = 0;     // 120 ms, prepare()-computed
    int         lastLoudIdx = 0;            // ring.writeIndex() last seen while env > open (Active only)
    int         rewindSamples = 0;          // 30 ms rewind margin, prepare()-computed

    // Revival gate (PLAN §3.12 amendment, direction 0712_1 §3): counts samples since
    // |inputMono| last exceeded openThr, tracked unconditionally (same cadence as
    // lastLoudIdx above) so a knob nudge minutes into a long silence cannot rewind to
    // ancient material. Active->Held only proceeds when lastLoudAge is within the
    // gate; otherwise the machine stays Active (does nothing) and retries on the next
    // 120 ms close-confirm window. Initialized large in prepare()/reset()/panic() so
    // a fresh start with no material played yet cannot be mistaken for "recent".
    juce::int64 lastLoudAge = 0;
    juce::int64 lastLoudAgeGateSamples = 0; // 4 s, prepare()-computed
    juce::int64 holdElapsed = 0;            // samples spent in Held (reset to 0 on entering Held)
    juce::int64 holdTimeSamples = 0;        // Held -> Expired threshold; meaningless when holdInfinite
    bool        holdInfinite = false;       // release >= 0.99 (PLAN §3.12: infinite hold)
    float       holdGain = 1.0f;            // monotonic Held gain; never rises on automation
    float       holdDecayMul = 1.0f;        // reaches -60 dB over holdTimeSamples
    float       lastReleaseForHold = 0.0f;  // mirrors lastDecayForTau's pattern: matches the release
                                             // descriptor's default (0.0), so nothing is computed until
                                             // the parameter actually changes away from "off"

    juce::int64 grainsFromSlots = 0;   // harness observation: grains sourced from a slot

    // panic state machine (PLAN §3.8; extended by direction 0711_3 to also cascade
    // through the Freeze slot buffers). clearStage walks ring -> slot0 -> slot1 ->
    // slot2 -> done, sharing one 16384-sample/block clear budget across all four
    // buffers (a stage's leftover budget rolls into the next stage within the same
    // block, rather than each buffer getting its own full 16384/block allowance).
    std::atomic<bool> panicPending { false };
    int panicFadeRemaining = 0;   // 20 ms wet fade, then kill grains + start split clear
    int panicFadeLength = 1;
    enum class ClearStage { ring, slot0, slot1, slot2, done };
    ClearStage clearStage = ClearStage::done;
    int clearRemaining = 0;       // samples left to clear in the *current* stage's buffer
    int clearCursor = 0;          // cursor within the current stage's buffer

    JUCE_DECLARE_NON_COPYABLE (SporaEngine)
};

} // namespace spora
