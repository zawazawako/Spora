#include "SporaEngine.h"
#include <cmath>

namespace spora
{

// Pitch selector: the fourth choice is a perfect fourth below (-5 semitones).
// Choice count, ID, default index, and ordering are unchanged.
static const char* const pitchChoices[] = { "+12", "+7", "0", "-5", "-12" };

// Chance (direction 0710_2 §2): replaces `pitchMode` in the same enum/descriptor
// slot. `pitch` selects the center semitone; `chance` selects how far/likely a
// per-grain semitone *delta* is drawn from {-12,-5,0,+7,+12}. The composed ratio is
// center-ratio * delta-ratio, computed here in a compile-time table so fireGrains()
// never calls pow()/std::pow at fire time (PLAN §0 rule: no unnecessary per-sample
// or per-event heavy math).
//
// kCenterRatio matches the `pitch` selector's ratios/order (+12,+7,0,-5,-12) - it is
// what pitchRatios used to be before this table subsumed it.
// kDeltaRatio is the same five ratios in ascending-semitone order (-12,-5,0,+7,+12),
// which happens to be kCenterRatio reversed.
static constexpr double kCenterRatio[5] = { 2.0, 1.4983, 1.0, 0.749153538, 0.5 };
static constexpr double kDeltaRatio[5]  = { 0.5, 0.749153538, 1.0, 1.4983, 2.0 };

// delta index constants (direction 0710_2 §2): the "pairs" the chance distribution
// draws from. Ascending order -12,-5,0,+7,+12 -> indices 0,1,2,3,4.
static constexpr int kDeltaCenterIdx = 2;
static constexpr int kDeltaLowerPair[2] = { 0, 1 };   // -12, -5
static constexpr int kDeltaUpperPair[2] = { 3, 4 };   // +7, +12

static constexpr std::array<std::array<double, 5>, 5> buildChanceRatioTable() noexcept
{
    std::array<std::array<double, 5>, 5> t {};
    for (int c = 0; c < 5; ++c)
        for (int d = 0; d < 5; ++d)
            t[(size_t) c][(size_t) d] = kCenterRatio[(size_t) c] * kDeltaRatio[(size_t) d];
    return t;
}

// 5x5 = 25 composed ratios, computed entirely at compile time (constexpr). Range is
// 0.25 (center -12 * delta -12) .. 4.0 (center +12 * delta +12), i.e. +/-24 semitones
// (direction 0710_2 §2).
static constexpr std::array<std::array<double, 5>, 5> kChanceRatioTable = buildChanceRatioTable();

// Draws a per-grain delta index (0..4, matching kDeltaRatio's ascending order) from
// the chance distribution described in direction 0710_2 §2. Cheap arithmetic only
// (no pow/alloc), safe to call once per grain at fire time.
static int chooseChanceDeltaIndex (float chance, juce::Random& rng) noexcept
{
    constexpr float tau = 0.7f;
    const float a = std::abs (chance);

    if (a <= 0.0f)
        return kDeltaCenterIdx;

    const int* pair = chance > 0.0f ? kDeltaUpperPair : kDeltaLowerPair;

    if (a <= tau)
    {
        // inner zone: probability a/tau of randomizing to the sign-direction pair,
        // otherwise the grain stays at the center delta.
        const float p = a / tau;
        if (rng.nextFloat() >= p)
            return kDeltaCenterIdx;
        return pair[rng.nextInt (2)];
    }

    // wide-open zone: blend "sign pair only" with "all five uniform" by
    // beta = (a-tau)/(1-tau), reaching a full uniform draw (incl. center) at a=1.
    const float beta = (a - tau) / (1.0f - tau);
    float probs[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    probs[(size_t) pair[0]] += (1.0f - beta) * 0.5f;
    probs[(size_t) pair[1]] += (1.0f - beta) * 0.5f;
    for (auto& pr : probs)
        pr += beta * 0.2f;

    const float r = rng.nextFloat();
    float cum = 0.0f;
    for (int i = 0; i < 5; ++i)
    {
        cum += probs[(size_t) i];
        if (r < cum)
            return i;
    }
    return 4;   // float-rounding fallback
}

// Sync (direction 0710_3 §1): "Free" leaves the clock knob's log mapping in charge;
// "Sync" switches the scheduler's period to the syncDiv/bpm/host-tempo computation
// (§2, SporaEngine::updateSyncPeriod()).
static const char* const clockSyncChoices[] = { "Free", "Sync" };

// syncDiv (direction 0710_3 §1/§2): note values, ordered to match the beatsTable in
// SporaEngine::updateSyncPeriod() index-for-index.
static const char* const syncDivChoices[] =
{
    "1/1", "1/2.", "1/2", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16"
};

static const char* const inputSourceChoices[] =
{
    "Auto", "Input 1", "Input 2", "Stereo 1+2"
};

// Release (PLAN §3.12, direction 0711_1 §2, adaptive-threshold amendment
// 2026-07-11): fixed absolute open/close thresholds could not close on a raised
// noise floor and could not open on a quiet performance peak (diagnosed against
// real-world input). closeThr/openThr are now derived per-sample from a recent-peak
// follower (capturePeak) and a slow noise-floor follower (captureFloor); these
// constants are the multipliers/clamp bounds that combine them - see process().
static constexpr float kCaptureFloorMult  = 3.16f;    // close = floor + 10 dB
static constexpr float kCapturePeakMult   = 0.02f;    // close = peak - 34 dB
static constexpr float kCaptureHystMult   = 3.16f;    // open = close + 10 dB
static constexpr float kCaptureThreshMin  = 0.0001259f; // -78 dBFS floor clamp
static constexpr float kCaptureThreshMaxAbs      = 0.05f;   // -26 dBFS absolute ceiling
static constexpr float kCaptureThreshMaxPeakMult = 0.25f;   // or peak - 12 dB, whichever is smaller

static const ParamDesc paramDescs[numParams] =
{
    { "clock",      "Clock",    ParamDesc::Type::Float, 0.0f, 1.0f, 0.5f },
    { "blur",       "Blur",     ParamDesc::Type::Float, 0.0f, 1.0f, 0.4f },
    { "age",        "Age",      ParamDesc::Type::Float, 0.0f, 1.0f, 0.25f },
    { "feed",       "Feed",     ParamDesc::Type::Float, 0.0f, 1.0f, 0.0f },
    { "spread",     "Spread",   ParamDesc::Type::Float, 0.0f, 1.0f, 0.6f },
    { "mix",        "Mix",      ParamDesc::Type::Float, 0.0f, 1.0f, 0.5f },
    { "pitch",      "Pitch",    ParamDesc::Type::Choice, 0, 0, 0, pitchChoices, 5, 2 },
    { "freeze1",    "Freeze 1", ParamDesc::Type::Bool },
    { "freeze2",    "Freeze 2", ParamDesc::Type::Bool },
    { "freeze3",    "Freeze 3", ParamDesc::Type::Bool },
    { "monoOut",    "Mono Out", ParamDesc::Type::Bool },
    { "inputGain",  "Input",    ParamDesc::Type::Float, -24.0f, 24.0f, 0.0f },
    { "outputGain", "Output",   ParamDesc::Type::Float, -24.0f,  6.0f, -3.0f },
    { "haze",       "Haze",     ParamDesc::Type::Float, 0.0f, 1.0f, 0.3f },
    { "chance",     "Chance",   ParamDesc::Type::Float, -1.0f, 1.0f, 0.0f },
    // Clock BPM sync + clock randomize + Decay (direction 0710_3 §1).
    { "clockSync",  "Sync",     ParamDesc::Type::Choice, 0, 0, 0, clockSyncChoices, 2, 0 },
    { "syncDiv",    "Div",      ParamDesc::Type::Choice, 0, 0, 0, syncDivChoices, 10, 4 },
    { "bpm",        "BPM",      ParamDesc::Type::Float, 40.0f, 240.0f, 120.0f },
    { "clockRand",  "Rand",     ParamDesc::Type::Float, -1.0f, 1.0f, 0.0f },
    { "decay",      "Decay",    ParamDesc::Type::Float, 0.0f, 1.0f, 0.0f },
    // Release - input-stop capture hold (PLAN §3.12, direction 0711_1 §1).
    { "release",    "Release",  ParamDesc::Type::Float, 0.0f, 1.0f, 0.0f },
    // Per-slot Freeze output trims (direction 0730_4). Appended for state/index
    // compatibility; GenericAudioProcessorEditor exposes them automatically.
    { "freeze1Level", "Freeze 1 Level", ParamDesc::Type::Float, -24.0f, 0.0f, -6.0f },
    { "freeze2Level", "Freeze 2 Level", ParamDesc::Type::Float, -24.0f, 0.0f, -6.0f },
    { "freeze3Level", "Freeze 3 Level", ParamDesc::Type::Float, -24.0f, 0.0f, -6.0f },
    // Input source (direction 0730_7). Stereo is the compatibility default.
    { "inputSource", "Input Source", ParamDesc::Type::Choice, 0, 0, 0,
      inputSourceChoices, 4, 3 },
};

const ParamDesc* SporaEngine::getParamDescs (int& count)
{
    count = numParams;
    return paramDescs;
}

SporaEngine::SporaEngine()
{
    for (int i = 0; i < numParams; ++i)
    {
        const auto& d = paramDescs[i];
        switch (d.type)
        {
            case ParamDesc::Type::Float:  plainValue[(size_t) i] = d.def; break;
            case ParamDesc::Type::Choice: plainValue[(size_t) i] = (float) d.defaultIndex; break;
            case ParamDesc::Type::Bool:   plainValue[(size_t) i] = d.defaultOn ? 1.0f : 0.0f; break;
        }
    }
}

void SporaEngine::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    maxBlock = maxBlockSize;

    const double smoothSec = 0.02;
    inputGainSm.reset (sr, smoothSec);
    outputGainSm.reset (sr, smoothSec);
    mixSm.reset (sr, smoothSec);
    monoSm.reset (sr, smoothSec);
    ageSm.reset (sr, smoothSec);
    feedGainSm.reset (sr, smoothSec);
    for (auto& sm : freezeLevelSm)
        sm.reset (sr, smoothSec);

    inputGainSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (plainValue[pInputGain]));
    outputGainSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (plainValue[pOutputGain]));
    mixSm.setCurrentAndTargetValue (plainValue[pMix]);
    monoSm.setCurrentAndTargetValue (plainValue[pMonoOut]);
    ageSm.setCurrentAndTargetValue (plainValue[pAge]);
    feedGainSm.setCurrentAndTargetValue (
        0.9f * std::sqrt (juce::jlimit (0.0f, 1.0f, plainValue[pFeed])));
    for (int slot = 0; slot < FreezeSlots::numSlots; ++slot)
    {
        const float gain = juce::Decibels::decibelsToGain (
            plainValue[pFreeze1Level + slot]);
        freezeLevelSm[(size_t) slot].setCurrentAndTargetValue (gain);
        freezeLevelGainCurrent[(size_t) slot] = gain;
    }

    ring.prepare ((int) (4.0 * sr));            // 4.0 s mono buffer (PLAN §2.2)
    freezeSlots.prepare (ring.length(), sr);    // 3 snapshot slots, same length as the
                                                 // live ring (PLAN §3.7, direction 0711_3;
                                                 // fadeLengthSamples computed from sr, 0712_1 §2)
    grains.prepare();
    sched.prepare (sr);
    sched.setClock (plainValue[pClock]);
    sched.setBlur (plainValue[pBlur]);
    diffuser.prepare (sr);
    diffuser.primeHaze (plainValue[pHaze]);   // no 20 ms fade-in at load time (PLAN §3.10)
    ageChain.prepare (sr);
    ageChain.primeAge (plainValue[pAge]);
    feedPath.prepare (sr, plainValue[pAge]);

    wowPhase = 0.0;
    wowPhaseInc = juce::MathConstants<double>::twoPi * 0.7 / sr;   // 0.7 Hz wow LFO (PLAN §3.5)

    flutterState = 0.0f;
    flutterCoeff = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 6.0 / sr);   // ~6 Hz one-pole
    // A one-pole this heavy shrinks the noise variance by (1-c)/(1+c) (~1/2500 at
    // 48 kHz), which would leave the flutter ~0.5 cents deep - inaudible. Normalize
    // the smoothed state back to roughly unit spread so flutterDepthSamples means
    // what it says (direction 0710_2 §3.2: "flutterState は概ね ±1").
    flutterNorm = std::sqrt ((1.0f + flutterCoeff) / juce::jmax (1.0e-6f, 1.0f - flutterCoeff));

    feedReturn = 0.0f;
    dcPrevIn = dcPrevOut = 0.0f;
    dcR = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 20.0 / sr);   // 20 Hz HPF pole

    watchdogGain = 1.0f;
    watchdogGainMin = 1.0f;
    watchdogRmsSq = 0.0f;
    watchdogRmsCoeff  = (float) (1.0 - std::exp (-1.0 / (0.050 * sr)));   // 50 ms RMS average
    watchdogDownCoeff = (float) std::exp (-1.0 / (0.010 * sr));           // 10 ms fall
    watchdogUpCoeff   = (float) std::exp (-1.0 / (0.500 * sr));          // 500 ms recovery

    panicFadeLength = (int) (0.020 * sr);
    panicFadeRemaining = 0;
    clearStage = ClearStage::done;
    clearRemaining = 0;
    clearCursor = 0;

    // Release: capture-hold envelope/state machine (PLAN §3.12, direction 0711_1).
    envAttackCoeff  = (float) (1.0 - std::exp (-1.0 / (0.002 * sr)));   // 2 ms attack
    // Detection must beat the grain bridge (direction 0712_1 measurement): grains
    // fired at the moment the input stops keep sounding for ~L (~130 ms at low blur),
    // so Held must engage inside that window or a one-shot dip appears between "input
    // gone" and "hold resumed" (measured -43 dBFS for one 100 ms window with the old
    // 50 ms release + 120 ms confirm). 30 ms + 50 ms lands the rewind at ~80-90 ms.
    envReleaseCoeff = (float) (1.0 - std::exp (-1.0 / (0.030 * sr)));   // 30 ms release
    closeStreakSamples = (int) (0.050 * sr);                            // 50 ms close-confirm
    rewindSamples      = (int) (0.030 * sr);                            // 30 ms rewind margin

    // Adaptive open/close thresholds (2026-07-11 amendment): peak decays over 3 s;
    // the noise floor tracks down fast (50 ms) and up very slowly (10 s), so a
    // transient cannot drag the floor - and hence the close threshold - upward.
    peakDecayCoeff = (float) std::exp (-1.0 / (3.0 * sr));
    floorFastCoeff = (float) (1.0 - std::exp (-1.0 / (0.050 * sr)));
    // Rise time constant 2 s (was 10 s): the gate should adapt to a new noise floor
    // within a couple of seconds of exposure. Closing mid-performance is prevented
    // by the peak-relative upper bound on closeThr, not by making this slow.
    floorSlowCoeff = (float) (1.0 - std::exp (-1.0 / (2.0 * sr)));

    // Public Decay is an effect amount: 0 is exact bypass, 1 is the shortest
    // lifetime. The historical DSP curve is retained by mapping through retention.
    const float decayAmount = plainValue[pDecay];
    const float decayRetention = 1.0f - decayAmount;
    decayTau = 0.25f * std::pow (32.0f, decayRetention);
    const float decayToMinus60Sec = 0.06f * std::pow (128.0f, decayRetention);
    decayToMinus60Samples = juce::jmax (1, (int) (decayToMinus60Sec * (float) sr));
    grainDecayMul = decayAmount <= 0.0001f
        ? 1.0f
        : std::exp (-6.907755f / (decayToMinus60Sec * (float) sr));
    lastDecayForTau = decayAmount;

    freezeMaintenanceCountdown.fill (-1);
    freezeMaintenanceLengthSamples = juce::jmax (16, (int) (0.250 * sr));
    resetHoldState();
    lastLoudAgeGateSamples = (juce::int64) (4.0 * sr);

    updateSyncPeriod();   // establish initial Sync/Free period state (direction 0710_3 §2)

    prepared = true;
}

void SporaEngine::reset()
{
    if (! prepared)
        return;

    inputGainSm.setCurrentAndTargetValue (inputGainSm.getTargetValue());
    outputGainSm.setCurrentAndTargetValue (outputGainSm.getTargetValue());
    mixSm.setCurrentAndTargetValue (mixSm.getTargetValue());
    monoSm.setCurrentAndTargetValue (monoSm.getTargetValue());
    ageSm.setCurrentAndTargetValue (ageSm.getTargetValue());
    feedGainSm.setCurrentAndTargetValue (feedGainSm.getTargetValue());
    for (int slot = 0; slot < FreezeSlots::numSlots; ++slot)
    {
        auto& sm = freezeLevelSm[(size_t) slot];
        sm.setCurrentAndTargetValue (sm.getTargetValue());
        freezeLevelGainCurrent[(size_t) slot] = sm.getCurrentValue();
    }

    ring.clear();
    freezeSlots.reset();   // all slots inactive + cleared, immediate (PLAN §3.7)
    grains.killAll();
    sched.reset();
    diffuser.reset();
    ageChain.reset();
    feedPath.reset();

    wowPhase = 0.0;
    flutterState = 0.0f;
    feedReturn = 0.0f;
    dcPrevIn = dcPrevOut = 0.0f;
    watchdogGain = 1.0f;
    watchdogGainMin = 1.0f;
    watchdogRmsSq = 0.0f;

    resetHoldState();
    freezeMaintenanceCountdown.fill (-1);

    panicFadeRemaining = 0;
    clearStage = ClearStage::done;
    clearRemaining = 0;
    clearCursor = 0;
}

// 入力が止まったとき、直前の音を保持する機能の状態を全て初期状態に戻す。
// prepare、reset、Panic から呼ぶ。Freeze の状態には触らない
void SporaEngine::resetHoldState() noexcept
{
    captureState = CaptureState::active;
    captureEnv = 0.0f;
    capturePeak = 0.0f;
    captureFloor = 0.0f;
    closeStreak = 0;
    lastLoudIdx = ring.writeIndex();
    holdElapsed = 0;
    holdGain = 1.0f;
    // 弾く前に保持が始まらないよう、最後に弾いてから 10 秒たったことにする
    lastLoudAge = static_cast<juce::int64> (10.0 * sr);
}

void SporaEngine::panic()
{
    panicPending.store (true, std::memory_order_release);
}

// Freeze の ON/OFF 判定
bool SporaEngine::isFreezeOn (int slot) const noexcept
{
    return plainValue[static_cast<size_t> (pFreeze1 + slot)] != 0.0f;
}

// ホストの呼び出しが止まった後に、鳴らすべきでない音を消す
// process()と同じスレッドで、process()の直前に呼ぶ
void SporaEngine::recoverAfterPause() noexcept
{
    if (! prepared)
        return;

    // Freeze: 止まる前からONであり続けているスロットだけ残す
    for (int slot = 0; slot < FreezeSlots::numSlots; ++slot)
    {
        const bool onNow = isFreezeOn (slot);
        if (freezeSlots.wasOn (slot) && onNow)
        {
            // コピーの途中なら写しきって、リングを読んでいたグレインをスロットへ移す
            if (freezeSlots.isCopying (slot))
            {
                freezeSlots.finishCopyNow (slot, ring);
                grains.retargetSlot (slot, &ring, &freezeSlots.buffer (slot));
            }
        }
        else
        {
            freezeSlots.stopNow (slot);
            grains.killSlot (slot);
            freezeMaintenanceCountdown[static_cast<size_t> (slot)] = -1;
        }
    }

    // ホスト停止前の入力を読むグレインを止めてからリングを消す
    grains.killSource (&ring);
    ring.clear();

    // Haze、Age、Feed に保持されている音を消す
    diffuser.reset();
    ageChain.reset();
    feedPath.reset();
    feedReturn = 0.0f;
    dcPrevIn = dcPrevOut = 0.0f;

    resetHoldState();
}

void SporaEngine::setParameter (int index, float normalized)
{
    if (index < 0 || index >= numParams)
        return;

    const auto& d = paramDescs[index];
    float plain = 0.0f;

    switch (d.type)
    {
        case ParamDesc::Type::Float:
            plain = d.min + juce::jlimit (0.0f, 1.0f, normalized) * (d.max - d.min);
            break;
        case ParamDesc::Type::Choice:
            plain = (float) juce::roundToInt (juce::jlimit (0.0f, 1.0f, normalized) * (float) (d.numChoices - 1));
            break;
        case ParamDesc::Type::Bool:
            plain = normalized >= 0.5f ? 1.0f : 0.0f;
            break;
    }

    plainValue[(size_t) index] = plain;

    switch (index)
    {
        case pInputGain:  inputGainSm.setTargetValue (juce::Decibels::decibelsToGain (plain)); break;
        case pOutputGain: outputGainSm.setTargetValue (juce::Decibels::decibelsToGain (plain)); break;
        case pMix:        mixSm.setTargetValue (plain); break;
        case pMonoOut:    monoSm.setTargetValue (plain); break;
        case pAge:        ageSm.setTargetValue (plain); break;
        case pFeed:
            feedGainSm.setTargetValue (
                0.9f * std::sqrt (juce::jlimit (0.0f, 1.0f, plain)));
            break;
        case pFreeze1Level:
        case pFreeze2Level:
        case pFreeze3Level:
        {
            const int slot = index - pFreeze1Level;
            freezeLevelSm[(size_t) slot].setTargetValue (
                juce::Decibels::decibelsToGain (plain));
            break;
        }
        case pClock:      sched.setClock (plain); break;
        case pBlur:       sched.setBlur (plain); break;

        // BPM sync (PLAN §3.2, direction 0710_3 §2): setParameter() is called every
        // block for every param regardless of whether the value changed (see
        // PluginProcessor::processBlock), so the "recompute only on change" guard
        // lives inside updateSyncPeriod() itself.
        case pClockSync:
        case pSyncDiv:
        case pBpm:        updateSyncPeriod(); break;

        // Clock randomize (PLAN §3.2, direction 0710_3 §3): applied per-fire inside
        // GrainScheduler::tick(), so it is simply forwarded.
        case pClockRand:  sched.setClockRand (plain); break;

        // Decay (PLAN §3.11, direction 0730_5): material age plus an independent
        // per-grain lifetime. There is no onset-driven shared generation envelope.
        // Coefficients update only when the parameter changes.
        case pDecay:
            if (plain != lastDecayForTau)
            {
                lastDecayForTau = plain;
                const float retention = 1.0f - plain;
                decayTau = 0.25f * std::pow (32.0f, retention);
                const float decayToMinus60Sec = 0.06f * std::pow (128.0f, retention);
                decayToMinus60Samples = juce::jmax (1,
                    (int) (decayToMinus60Sec * (float) sr));
                grainDecayMul = plain <= 0.0001f
                    ? 1.0f
                    : std::exp (-6.907755f
                        / (decayToMinus60Sec * (float) sr));
            }
            break;

        // Release (PLAN §3.12, direction 0711_1 §1): hold time = 0.25 * 240^r seconds,
        // r >= 0.99 means infinite hold. Recomputed only when the parameter actually
        // changes (mirrors the pDecay case above: std::pow must not run every block).
        case pRelease:
            if (plain != lastReleaseForHold)
            {
                lastReleaseForHold = plain;
                holdInfinite = plain >= 0.99f;
                holdTimeSamples = holdInfinite
                    ? (juce::int64) 0
                    : (juce::int64) (0.25 * std::pow (240.0, (double) plain) * sr);
                holdDecayMul = holdInfinite
                    ? 1.0f
                    : std::exp (-6.907755f / (float) juce::jmax ((juce::int64) 1,
                                                                 holdTimeSamples));
            }
            break;

        default: break;   // pitch/spread are read at fire time (PLAN §3.4: next fire)
    }
}

void SporaEngine::setHostTempo (double bpmOrZero) noexcept
{
    if (hostBpm == bpmOrZero)
        return;
    hostBpm = bpmOrZero;
    updateSyncPeriod();
}

void SporaEngine::updateSyncPeriod() noexcept
{
    // beats-per-fire for each syncDiv choice, index-for-index with syncDivChoices
    // (direction 0710_3 §2): 1/1=4, 1/2.=3, 1/2=2, 1/4.=1.5, 1/4=1, 1/4T=2/3,
    // 1/8.=0.75, 1/8=0.5, 1/8T=1/3, 1/16=0.25.
    static constexpr double beatsTable[10] =
    {
        4.0, 3.0, 2.0, 1.5, 1.0, 2.0 / 3.0, 0.75, 0.5, 1.0 / 3.0, 0.25
    };

    const bool   syncOn   = plainValue[pClockSync] >= 0.5f;
    const int    divIdx   = juce::jlimit (0, 9, (int) plainValue[pSyncDiv]);
    const double bpmParam = (double) plainValue[pBpm];

    // Recompute only when one of the sync inputs actually changed (direction 0710_3
    // §2: no unconditional per-block recompute).
    if (syncOn == lastSyncOn && divIdx == lastSyncDivIdx
        && bpmParam == lastBpmParam && hostBpm == lastHostBpmUsed)
        return;

    lastSyncOn = syncOn;
    lastSyncDivIdx = divIdx;
    lastBpmParam = bpmParam;
    lastHostBpmUsed = hostBpm;

    if (! syncOn)
    {
        sched.setSyncPeriodMs (0.0);   // 0 = Free: scheduler falls back to the clock knob
        return;
    }

    // Host tempo takes priority when available; otherwise fall back to the bpm
    // parameter (PLAN §3.2, direction 0710_3 §2). No phase/beat-head alignment - the
    // scheduler stays free-running, only its period changes (click avoidance).
    const double effectiveBpm = hostBpm > 0.0 ? hostBpm : bpmParam;
    const double periodMs = effectiveBpm > 0.0
        ? juce::jlimit (40.0, 6000.0, (60000.0 / effectiveBpm) * beatsTable[(size_t) divIdx])
        : 500.0;
    sched.setSyncPeriodMs (periodMs);
}

float SporaEngine::softClip (float x) noexcept
{
    if (! std::isfinite (x)) return 0.0f;
    // Linear below the knee so nominal levels pass untouched; tanh above,
    // asymptotic to +/-1.0 (PLAN §0 rule 9).
    constexpr float knee = 0.5f;
    const float ax = std::abs (x);
    if (ax <= knee)
        return x;
    const float sign = x > 0.0f ? 1.0f : -1.0f;
    return sign * (knee + (1.0f - knee) * std::tanh ((ax - knee) / (1.0f - knee)));
}

void SporaEngine::updateWatchdog (float writeVal) noexcept
{
    // 50 ms one-pole average of the squared write value (PLAN §3.6). A true windowed
    // RMS is not required for a lightweight energy watchdog.
    const float x2 = writeVal * writeVal;
    watchdogRmsSq += watchdogRmsCoeff * (x2 - watchdogRmsSq);
    const float rms = std::sqrt (juce::jmax (0.0f, watchdogRmsSq));

    const bool  over   = rms > 0.501f;   // -6 dBFS (PLAN §3.6)
    const float target = over ? 0.0f : 1.0f;
    const float coeff  = over ? watchdogDownCoeff : watchdogUpCoeff;   // 10 ms down / 500 ms up
    watchdogGain = juce::jlimit (0.0f, 1.0f, target + (watchdogGain - target) * coeff);

    if (watchdogGain < watchdogGainMin)
        watchdogGainMin = watchdogGain;
}

float SporaEngine::processFeedPath (float wetMono,
                                    float smoothedFeedGain) noexcept
{
    // lightweight generational Age -> DC blocker -> perceptually curved Feed gain.
    const float inserted = feedPath.processInsert (wetMono);
    const float dcOut = inserted - dcPrevIn + dcR * dcPrevOut;
    dcPrevIn = inserted;
    dcPrevOut = dcOut;
    return dcOut * smoothedFeedGain * watchdogGain;
}

int SporaEngine::fireGrains (int count, int forcedFreezeSlot,
                             int forcedLengthSamples,
                             bool fastAttackWindow) noexcept
{
    int lastMaintenanceLength = 0;
    const double bufferLen   = (double) ring.length();
    const double grainLenAvg = sched.grainLengthSamples();
    const double spray       = sched.spraySamples();
    const float  spread      = plainValue[pSpread];
    const float  haze        = plainValue[pHaze];

    const int centerIdx = juce::jlimit (0, 4, (int) plainValue[pPitch]);
    const float chance = plainValue[pChance];

    // level compensation so wet loudness stays roughly constant across blur/clock
    // (window RMS ~0.61, uncorrelated overlap adds as sqrt(density))
    const float ampBase = juce::jmin (1.5f, 1.3f / std::sqrt (sched.sustainedDensity()));

    const double safety = 0.010 * sr;
    const float reverseProb = 0.4f * haze;

    // Freeze source candidates (PLAN §3.7, direction 0711_3): gather the currently
    // active slot indices once per fireGrains() call (the active set cannot change
    // mid-call - freezeSlots' on/off edges and copy ticks are block-rate, handled
    // once per block in process() before fireGrains() is ever reached). When no slot
    // is active, no rng draw happens below at all, so the pre-freeze RNG sequence -
    // and therefore every existing statistical self-test - is bit-for-bit unchanged.
    // isSelectable() includes copying as well as active/fading (direction 0730_2).
    // A copying slot reads its ON-edge-fixed loop from the live ring until the
    // split copy completes.
    int activeSlotIdx[FreezeSlots::numSlots];
    int numActiveSlots = 0;
    for (int s = 0; s < FreezeSlots::numSlots; ++s)
        if (freezeSlots.isSelectable (s))
            activeSlotIdx[numActiveSlots++] = s;

    // Once a finite Release has expired, old material still resident in the live
    // ring must not be selected again. Freeze slots remain independent and continue
    // normally (direction 0730_1).
    const bool liveSourceAllowed = ! (plainValue[pRelease] > 0.0f
                                      && captureState == CaptureState::expired);
    if (! liveSourceAllowed && numActiveSlots == 0)
        return 0;

    for (int k = 0; k < count; ++k)
    {
        // per-grain composed pitch ratio (direction 0710_2 §2): `pitch` selects the
        // center row, `chance` draws a per-grain semitone-delta column from the
        // precomputed 25-entry table. Decided once here at fire time, matching the
        // "next fire" principle already used for pitch/spread.
        const int deltaIdx = chooseChanceDeltaIndex (chance, rng);
        const double ratio = kChanceRatioTable[(size_t) centerIdx][(size_t) deltaIdx];

        // per-grain length variation +/-20% breaks the mechanical repeat
        const double lu = rng.nextDouble() * 2.0 - 1.0;
        int lengthSamples = forcedLengthSamples > 0
            ? juce::jmax (16, forcedLengthSamples)
            : juce::jmax (16, (int) (grainLenAvg * (1.0 + 0.2 * lu)));
        if (forcedFreezeSlot >= 0 && forcedLengthSamples <= 0)
            lengthSamples = juce::jmin (lengthSamples, juce::jmax (16, (int) (0.10 * sr)));
        double L = (double) lengthSamples;

        bool reverse = rng.nextFloat() < reverseProb;

        // Per-grain source selection (PLAN §3.7, direction 0711_3): uniform choice
        // among {live, each active Freeze slot}. Moved ahead of the minDelay/maxDelay
        // safety computation below. Direction 0730_1 now gives slots a moving local
        // head and a one-second source region; choosing the source first is still
        // required because both the head velocity and valid span are source-specific.
        const RingBuffer* sourceBuf = liveSourceAllowed ? &ring : nullptr;
        int headIdx = liveSourceAllowed ? ring.writeIndex() : 0;
        int sourceStart = 0;
        int selectedSlotIdx = -1;
        float freezeFadeAmp = 1.0f;
        if (forcedFreezeSlot >= 0)
        {
            selectedSlotIdx = forcedFreezeSlot;
            sourceBuf = freezeSlots.isCopying (forcedFreezeSlot)
                ? &ring : &freezeSlots.buffer (forcedFreezeSlot);
            sourceStart = freezeSlots.loopStartIndex (forcedFreezeSlot);
            headIdx = freezeSlots.playbackOffsetSamples (forcedFreezeSlot);
            ++grainsFromSlots;
        }
        else if (numActiveSlots > 0)
        {
            const int choice = rng.nextInt (numActiveSlots + (liveSourceAllowed ? 1 : 0));
            if (! liveSourceAllowed || choice > 0)
            {
                const int slotIdx = activeSlotIdx[liveSourceAllowed ? choice - 1 : choice];
                selectedSlotIdx = slotIdx;
                sourceBuf = freezeSlots.isCopying (slotIdx)
                    ? &ring : &freezeSlots.buffer (slotIdx);
                sourceStart = freezeSlots.loopStartIndex (slotIdx);
                headIdx = freezeSlots.playbackOffsetSamples (slotIdx);
                ++grainsFromSlots;   // harness observation only

                // Freeze OFF fade-out (PLAN §3.7, direction 0712_1 §2): decided once
                // here at fire time, matching the "next fire" principle used
                // elsewhere. Grains already spawned from this slot are never
                // revisited. Same "-60 dB exactly at the deadline" shape as
                // Release's Held decay below (single exp() per grain, not per
                // sample).
                if (freezeSlots.isFading (slotIdx))
                {
                    const float t = (float) freezeSlots.fadeElapsedSamples (slotIdx);
                    const float T = (float) juce::jmax (1, freezeSlots.fadeLengthSamplesTotal());
                    freezeFadeAmp = std::exp (-6.907755f * t / T);
                }
            }
        }

        // headVel: the source head's relative approach rate, in samples/sample. The
        // live ring's write head advances at 1/sample *unless* Release's capture-hold
        // has it in Held (PLAN §3.12, direction 0712_1 §1: the Held write head is
        // physically static, so a live
        // selection must use headVel=0 there too - otherwise a short-delay grain
        // reads straight through the still-write head into the near-silent tail
        // recorded right as Held was entered, which is what caused the "pulsing"
        // complaint). Freeze playback heads advance at 1/sample (direction 0730_1).
        const double headVel = (selectedSlotIdx < 0 && sourceBuf == &ring
                                && captureState == CaptureState::held) ? 0.0 : 1.0;
        const double len = selectedSlotIdx >= 0
            ? (double) freezeSlots.loopLengthSamplesTotal()
            : bufferLen;

        // A symmetric long grain can keep rising after the rest of a short Decay
        // has already become inaudible. Bound live-grain duration to the selected
        // -60 dB time; Freeze and exact Decay bypass retain their old lengths.
        if (selectedSlotIdx < 0 && plainValue[pDecay] > 0.0001f
            && lengthSamples > decayToMinus60Samples)
        {
            lengthSamples = juce::jmax (16, decayToMinus60Samples);
            L = (double) lengthSamples;
        }

        // keep the read span inside valid past material (PLAN §3.1), evaluated with
        // this grain's own ratio - chance can vary the ratio per grain (and reach the
        // +/-24-semitone extremes 0.25/4.0), so minDelay/maxDelay are computed inside
        // the loop (direction 0710_1 §2, extended by 0710_2 §2.1, source-relative
        // headVel added 2026-07-12).
        // forward: the read tap closes on a moving head (or approaches a static Held
        // live head) at (ratio-headVel)/sample.
        // reverse: the read walks away from the head at (headVel+ratio)/sample.
        double minDelay, maxDelay;
        const auto computeForward = [&] () noexcept
        {
            minDelay = L * juce::jmax (0.0, ratio - headVel) + safety;
            maxDelay = len - 1.0 - L;
        };
        const auto computeReverse = [&] () noexcept
        {
            minDelay = safety;
            maxDelay = len - 1.0 - L * (headVel + ratio) - safety;
        };

        if (reverse)
        {
            computeReverse();
            if (maxDelay < minDelay)
            {
                // reverse safety condition cannot be met for this ratio/length: fire
                // forward instead of rejecting the grain (direction 0710_2 §2.1).
                reverse = false;
                computeForward();
            }
        }
        else
        {
            computeForward();
        }

        if (minDelay > maxDelay)
        {
            // extreme composed ratio: shrink the grain length so the safety condition
            // can be satisfied, rather than degenerating to a single fixed delay
            // (direction 0710_2 §2.1).
            const double Leff = juce::jmin (L, 0.25 * len / juce::jmax (1.0, ratio));
            lengthSamples = juce::jmax (16, (int) Leff);
            L = (double) lengthSamples;
            if (reverse)
                computeReverse();
            else
                computeForward();
        }

        if (minDelay > maxDelay)
            continue;

        maxDelay = juce::jmax (minDelay, maxDelay);   // final guard against float edge cases

        const double delay = juce::jmin (maxDelay, minDelay + rng.nextDouble() * spray);

        Grain g;
        double start = (double) headIdx - delay;
        while (start < 0.0)
            start += len;
        g.readPos   = start;
        g.source    = sourceBuf;
        g.sourceStart = sourceStart;
        g.sourceLength = (int) len;
        g.increment = reverse ? -ratio : ratio;
        g.remaining = lengthSamples;
        g.winPhase  = 0.0f;
        g.winInc    = 1.0f / (float) lengthSamples;
        g.fastAttackWindow = fastAttackWindow
            || (selectedSlotIdx < 0 && plainValue[pDecay] > 0.0001f);
        g.maintenanceSlot = forcedFreezeSlot >= 0 && fastAttackWindow
            ? forcedFreezeSlot : -1;
        g.sourceSlot = selectedSlotIdx;
        g.decayGain = 1.0f;
        g.decayMul  = selectedSlotIdx < 0 ? grainDecayMul : 1.0f;

        // per-grain amplitude variation +/-1.5 dB
        const float ampVar = juce::Decibels::decibelsToGain ((rng.nextFloat() * 2.0f - 1.0f) * 1.5f);
        float amp = ampBase * ampVar;

        // Decay (material-age falloff, PLAN §3.11, direction 0710_3 §4): grains that
        // read further-back (older) material are quieter. d<=0.0001 is exactly "no
        // decay" - bit-for-bit identical to the pre-0710_3 behaviour (regression
        // gate). Applied after level compensation and the +/-1.5 dB variation above,
        // before the pan encode into ampL/ampR. tau is recomputed only when the decay
        // parameter changes (see setParameter's pDecay case), so this is a single
        // exp() per grain, not a pow()/exp() per sample.
        if (plainValue[pDecay] > 0.0001f)
        {
            const float ageSec = (float) (delay / sr);   // how old the read material is
            amp *= std::exp (-ageSec / decayTau);
        }

        // Release Held gain is accumulated monotonically per sample. Raising the
        // knob can slow future decay but can never increase this value and resurrect
        // an already-faded tail (direction 0730_1).
        if (selectedSlotIdx < 0 && captureState == CaptureState::held)
            amp *= holdGain;

        // Freeze OFF fade-out amplitude (PLAN §3.7, direction 0712_1 §2): computed
        // above at source-selection time (1.0 when the source isn't a fading slot).
        amp *= freezeFadeAmp;

        // Preserve aggregate Freeze energy when live input re-enters the uniform
        // source lottery. This adds no voices and therefore avoids the CPU increase
        // of an independent Freeze scheduler (direction 0730_2).
        if (selectedSlotIdx >= 0 && liveSourceAllowed && numActiveSlots > 0)
            amp *= std::sqrt ((float) (numActiveSlots + 1) / (float) numActiveSlots);

        const float pan = (rng.nextFloat() * 2.0f - 1.0f) * spread;   // -1..1
        const float angle = (pan + 1.0f) * 0.5f * juce::MathConstants<float>::halfPi;
        g.ampL = std::cos (angle) * amp;
        g.ampR = std::sin (angle) * amp;

        if (grains.spawn (g) && g.maintenanceSlot >= 0)
            lastMaintenanceLength = lengthSamples;
    }
    return lastMaintenanceLength;
}

void SporaEngine::process (juce::AudioBuffer<float>& io, const juce::MidiBuffer& midi)
{
    // PLAN §0 rule 8, at the engine boundary rather than only in the wrapper:
    // the test harnesses and a future multi-engine host call process() directly.
    // Without it, the tails that decay after the input stops go denormal and
    // cost several times more CPU.
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midi);

    if (! prepared)
        return;

    const int numSamples  = io.getNumSamples();
    const int numChannels = io.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    if (panicPending.exchange (false, std::memory_order_acquire))
    {
        panicFadeRemaining = panicFadeLength;
        // Feed returns to silence immediately; the DC blocker memory is cleared so it
        // cannot leak a click the next time feed is engaged (direction 0709_3 §3).
        feedReturn = 0.0f;
        dcPrevIn = dcPrevOut = 0.0f;

        resetHoldState();
        freezeMaintenanceCountdown.fill (-1);
    }

    // split clear: at most 16384 samples (64 KB) per block, shared across ring ->
    // slot0 -> slot1 -> slot2 in that order (PLAN §3.8 amendment, direction 0711_3).
    // A stage's leftover clear budget rolls straight into the next stage within the
    // same block, rather than each of the four buffers getting its own 16384/block
    // allowance.
    if (clearStage != ClearStage::done && panicFadeRemaining == 0)
    {
        int budget = 16384;
        while (budget > 0 && clearStage != ClearStage::done)
        {
            const int n = juce::jmin (budget, clearRemaining);
            if (clearStage == ClearStage::ring)
                ring.clearRange (clearCursor, n);
            else
                freezeSlots.clearRange ((int) clearStage - (int) ClearStage::slot0, clearCursor, n);

            clearCursor = ring.wrap (clearCursor + n);   // all buffers share ring's length
            clearRemaining -= n;
            budget -= n;

            if (clearRemaining <= 0)
            {
                clearStage = (ClearStage) ((int) clearStage + 1);
                clearCursor = 0;
                clearRemaining = clearStage != ClearStage::done ? ring.length() : 0;
            }
        }
    }

    // Diffuser/Age coefficients are recomputed once per block, never per-sample
    // (PLAN §3.5/§3.10, direction 0709_3 §2: no pow()/exp() in the audio inner loop).
    diffuser.setHaze (plainValue[pHaze]);
    ageChain.setAge (plainValue[pAge]);
    feedPath.setAge (plainValue[pAge]);

    // Freeze slots (PLAN §3.7, direction 0711_3): block-rate ON/OFF edge detection
    // plus one 8192-sample copy chunk per slot per block. This runs even while a
    // panic fade/clear is in progress; if the fade completes mid-block below,
    // freezeSlots.deactivateAll() simply overrides whatever tickCopy() did earlier
    // this same block (harmless one-block-late interaction, not a functional issue).
    for (int i = 0; i < FreezeSlots::numSlots; ++i)
    {
        const bool justTurnedOn = freezeSlots.setSlotOn (
            i, isFreezeOn (i), ring);
        freezeSlots.tickCopy (i, ring);
        freezeSlots.tickFade (i, numSamples);   // fade-out timer (PLAN §3.7, direction 0712_1 §2)

        // Direction 0730_3: arm the bounded maintenance layer on the ON edge. Its
        // first fire happens in the first rendered sample below; OFF/fading must not
        // continue creating maintenance grains.
        if (justTurnedOn)
            freezeMaintenanceCountdown[(size_t) i] = 0;
        else if (! isFreezeOn (i))
            freezeMaintenanceCountdown[(size_t) i] = -1;
    }

    // Release (PLAN §3.12): release == 0 keeps the pre-0711_1 write/audio behaviour,
    // while envelope, last-loud marker, and Active/Expired latch remain tracked.
    // Direction 0730_1 deliberately forbids a later knob raise from reviving a sound
    // that already ended; only genuinely new input re-opens Expired.
    const bool releaseEnabled = plainValue[pRelease] > 0.0f;

    float* left  = io.getWritePointer (0);
    float* right = numChannels > 1 ? io.getWritePointer (1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const float ageCurrent = ageSm.getNextValue();
        const float feedGainCurrent = feedGainSm.getNextValue();
        const float g = inputGainSm.getNextValue();
        const float gainedL = left[i] * g;
        const float gainedR = (right != nullptr ? right[i] : left[i]) * g;
        // Keep non-finite input out of the capture/filter state as well as Dry.
        const float dryL = std::isfinite (gainedL) ? gainedL : 0.0f;
        const float dryR = std::isfinite (gainedR) ? gainedR : 0.0f;
        const float inputMono = 0.5f * (dryL + dryR);

        // Release: capture-hold envelope + state machine (PLAN §3.12, direction
        // 0711_1 §2/§3). Tracks the pre-feed input (so feed-driven signal cannot hold
        // the gate open indefinitely). Active->Held rewinds the write head once so the
        // held material is the sounding tail, not the decayed-to-silence one; Held
        // suppresses ring writes entirely (the head must not move); Expired resumes
        // writing (silence flows in and the cloud dies out naturally, matching
        // pre-0711_1 behaviour).
        // Envelope + last-loud marker are tracked regardless of the release value
        // (diagnosis 2026-07-11): they must already be correct at the moment the user
        // *raises* the knob. Last-loud marking uses the instantaneous |input|, not the
        // envelope: the 50 ms release makes captureEnv linger ~160 ms past the real
        // end of the material, so an envelope-based marker (plus the +30 ms rewind
        // margin) parks the held head inside silence and low-blur grains (reading
        // only ~100 ms behind the head) never reach the material at all. The envelope
        // drives the open/close state transitions only.
        const float absIn = std::abs (inputMono);
        const float envCoeff = absIn > captureEnv ? envAttackCoeff : envReleaseCoeff;
        captureEnv += envCoeff * (absIn - captureEnv);

        // Signal-adaptive open/close thresholds (2026-07-11 amendment, PLAN §3.12):
        // fixed absolute thresholds could not close on a raised noise floor and could
        // not open on a quiet performance peak. Tracked unconditionally, same cadence
        // as captureEnv above, entirely per-sample multiplies/compares (no pow/exp).
        capturePeak = juce::jmax (absIn, capturePeak * peakDecayCoeff);
        // The floor follower must feed on the *envelope*, not |x|: any oscillating
        // signal passes near zero every cycle, so a min-tracker on |x| gets dragged
        // to ~0 and the floor term never contributes (measured: -42 dBFS noise still
        // failed to close). captureEnv's 50 ms release never dips between cycles, so
        // it represents the sustained level the floor should adapt to.
        const float floorCoeff = captureEnv < captureFloor ? floorFastCoeff : floorSlowCoeff;
        captureFloor += floorCoeff * (captureEnv - captureFloor);

        // closeThr = max(floor + 10 dB, peak - 34 dB), clamped to [-78 dBFS, min(-26
        // dBFS, peak - 12 dB)] so the gate cannot close mid-performance. The upper
        // clamp is applied first; the final max() with kCaptureThreshMin is applied
        // last so it always wins even when peak - 12 dB is still below -78 dBFS
        // (nothing has been played yet).
        float closeThr = juce::jmax (captureFloor * kCaptureFloorMult, capturePeak * kCapturePeakMult);
        const float closeThrUpperBound = juce::jmin (kCaptureThreshMaxAbs, capturePeak * kCaptureThreshMaxPeakMult);
        closeThr = juce::jmin (closeThr, closeThrUpperBound);
        closeThr = juce::jmax (closeThr, kCaptureThreshMin);
        const float openThr = closeThr * kCaptureHystMult;   // +10 dB hysteresis

        if (absIn > openThr && (captureState == CaptureState::active || ! releaseEnabled))
            lastLoudIdx = ring.writeIndex();

        // Revival gate input (PLAN §3.12 amendment, direction 0712_1 §3): tracked
        // unconditionally, same cadence/condition-free as lastLoudIdx's marker is
        // meant to be current at the moment the user raises Release. Instantaneous
        // |input|, not the envelope, for the same reason lastLoudIdx above uses it.
        if (absIn > openThr)
            lastLoudAge = 0;
        else
            ++lastLoudAge;

        bool writeAllowed = true;
        if (releaseEnabled)
        {
            switch (captureState)
            {
                case CaptureState::active:

                    if (captureEnv < closeThr)
                    {
                        if (++closeStreak >= closeStreakSamples)
                        {
                            // Revival gate (PLAN §3.12 amendment, direction 0712_1
                            // §3): only actually enter Held if the last loud sample
                            // was recent (<= 4 s). This is what stops "raise Release
                            // after minutes of silence" from rewinding to stale
                            // material - if the gate fails, do nothing (stay Active,
                            // keep writing) rather than get stuck retrying every
                            // sample; closeStreak resets either way.
                            if (lastLoudAge <= lastLoudAgeGateSamples)
                            {
                                captureState = CaptureState::held;
                                ring.setWriteIndex (ring.wrap (lastLoudIdx + rewindSamples));
                                holdElapsed = 0;
                                holdGain = 1.0f;

                                // Kick-start (direction 0712_1 measurement): between
                                // the last pre-stop grain's Hann tail dying and the
                                // next scheduled grain reaching audible level there
                                // is a ~100 ms energy hole at low blur, independent
                                // of how fast the close is detected (measured as an
                                // identical -43 dBFS dip across detection-timing
                                // variants). Fire one sustained-density's worth of
                                // grains immediately so the hold takes over the
                                // sound without a gap.
                                fireGrains (juce::jlimit (1, 8,
                                    (int) std::ceil (sched.sustainedDensity())));
                            }
                            closeStreak = 0;
                        }
                    }
                    else
                    {
                        closeStreak = 0;
                    }
                    break;

                case CaptureState::held:
                    if (captureEnv > openThr)
                    {
                        captureState = CaptureState::active;
                        closeStreak = 0;
                    }
                    else if (! holdInfinite && ++holdElapsed >= holdTimeSamples)
                    {
                        captureState = CaptureState::expired;
                        holdGain = 0.0f;
                        grains.killSource (&ring);
                    }
                    else if (! holdInfinite)
                        holdGain *= holdDecayMul;
                    break;

                case CaptureState::expired:
                    if (captureEnv > openThr)
                    {
                        captureState = CaptureState::active;
                        closeStreak = 0;
                    }
                    break;
            }

            writeAllowed = (captureState != CaptureState::held);
        }
        else
        {
            // Release off writes normally, but the latch still follows genuinely new
            // input. Raising the knob during silence therefore cannot revive an old
            // tail; only a new input crossing opens it again (direction 0730_1).
            if (captureEnv > openThr)
            {
                captureState = CaptureState::active;
                closeStreak = 0;
            }
            else
            {
                captureState = CaptureState::expired;
            }
        }

        // capture: mono sum + one-sample-delayed feed return (PLAN §3.6, direction
        // 0709_3 §3). Suppressed entirely while Held (PLAN §3.12 §2: the write head
        // must not move so grains keep reading the last-captured material).
        if (writeAllowed)
        {
            const float writeVal = inputMono + feedReturn;
            updateWatchdog (writeVal);
            ring.write (writeVal);
        }

        // Frozen snapshots run as chronological tape loops. Advance before scheduler
        // fire so their head keeps sample-accurate pace with the live write head.
        freezeSlots.advancePlaybackHeads();

        for (int slot = 0; slot < FreezeSlots::numSlots; ++slot)
            freezeLevelGainCurrent[(size_t) slot]
                = freezeLevelSm[(size_t) slot].getNextValue();

        // Bounded Freeze maintenance (direction 0730_3): a 250 ms grain every
        // 125 ms gives two overlapping voices per ON slot, independent of live
        // input and of the global Clock/source lottery. The fixed 32-voice pool
        // remains the final overload guard.
        if (panicFadeRemaining == 0 && clearStage == ClearStage::done)
        {
            for (int slot = 0; slot < FreezeSlots::numSlots; ++slot)
            {
                auto& countdown = freezeMaintenanceCountdown[(size_t) slot];
                if (isFreezeOn (slot)
                    && freezeSlots.isSelectable (slot)
                    && ! freezeSlots.isFading (slot))
                {
                    if (countdown <= 0
                        && grains.activeMaintenanceCount (slot) < 2)
                    {
                        const int actualLength = fireGrains (
                            1, slot, freezeMaintenanceLengthSamples, true);
                        countdown = actualLength > 0
                            ? juce::jmax (1, actualLength / 2)
                            : 16;
                    }
                    --countdown;
                }
            }

            // Global scheduler remains unchanged and may still choose live or any
            // selectable Freeze slot.
            const int fires = sched.tick (rng);
            if (fires > 0)
                fireGrains (fires);
        }

        // wow: shared sine LFO read-position offset (PLAN §3.5, direction 0709_3 §2)
        const float wowOffset = (float) (ageCurrent * 0.008 * sr)
            * (float) std::sin (wowPhase);
        wowPhase += wowPhaseInc;
        if (wowPhase >= juce::MathConstants<double>::twoPi)
            wowPhase -= juce::MathConstants<double>::twoPi;

        // flutter: one-pole-smoothed uniform noise, layered on top of wow (PLAN §3.5,
        // direction 0710_2 §3.2). Summed with wowOffset before renderAdd so the
        // GrainEngine::renderAdd signature (single shared offset) is unchanged.
        const float flutterNoise = rng.nextFloat() * 2.0f - 1.0f;
        flutterState = flutterNoise + flutterCoeff * (flutterState - flutterNoise);
        const float flutterOffset = (float) (ageCurrent * 0.0006 * sr)
            * flutterState * flutterNorm;

        float wetL = 0.0f;
        float wetR = 0.0f;
        grains.renderAdd (wowOffset + flutterOffset,
                          freezeLevelGainCurrent.data(), wetL, wetR);

        // NaN/Inf guard: silently drop all voices (PLAN §0 rule 11)
        if (! std::isfinite (wetL) || ! std::isfinite (wetR))
        {
            grains.killAll();
            wetL = wetR = 0.0f;
        }

        // Haze diffuser: wet-bus smear, between grain synthesis and AgeChain
        // (PLAN §3.10, direction 0709_2's revised signal order). Skips itself entirely
        // (no buffer access) when haze == 0.
        diffuser.processSample (wetL, wetR);

        // Age chain: LPF -> saturation -> hiss (PLAN §3.5)
        ageChain.processSample (wetL, wetR, rng);

        // Guard after stateful wet processing too, before the feedback return.
        if (! std::isfinite (wetL) || ! std::isfinite (wetR))
        {
            wetL = wetR = 0.0f;
            ageChain.reset();
            diffuser.reset();
            feedPath.reset();
            feedReturn = dcPrevIn = dcPrevOut = 0.0f;
        }

        // Feed path (PLAN §3.6): derived from the post-age wet, computed before the
        // panic fade touches the audible signal below. Also forced to 0 while Held
        // (PLAN §3.12 §2: "feedReturn = 0"), matching the fact that ring.write() above
        // was skipped for this sample too.
        if (panicFadeRemaining > 0 || clearStage != ClearStage::done || ! writeAllowed)
            feedReturn = 0.0f;
        else
            feedReturn = processFeedPath (0.5f * (wetL + wetR),
                                          feedGainCurrent);

        // panic: fade wet to zero over 20 ms, then kill grains and start the clear
        if (panicFadeRemaining > 0)
        {
            const float fade = (float) panicFadeRemaining / (float) panicFadeLength;
            wetL *= fade;
            wetR *= fade;
            if (--panicFadeRemaining == 0)
            {
                grains.killAll();
                diffuser.reset();   // delay-line/LFO/cross-fb state cleared with AgeChain (PLAN §3.10,
                                     // direction 0709_2's revision note: same timing as ageChain.reset())
                ageChain.reset();   // LPF memory cleared once the fade completes (direction 0709_3 §2)
                feedPath.reset();

                // Freeze slots (PLAN §3.8 amendment, direction 0711_3): all slots stop
                // being offered as grain sources right away; their buffer *content* is
                // zeroed by the same split-clear cascade as the live ring, starting here.
                freezeSlots.deactivateAll();
                clearStage = ClearStage::ring;
                clearRemaining = ring.length();
                clearCursor = 0;
            }
        }

        const float mix = mixSm.getNextValue();
        const float dryAmp = std::cos (mix * juce::MathConstants<float>::halfPi);
        const float wetAmp = std::sin (mix * juce::MathConstants<float>::halfPi);

        float outL = dryL * dryAmp + wetL * wetAmp;
        float outR = dryR * dryAmp + wetR * wetAmp;

        const float mono = monoSm.getNextValue();
        if (mono > 0.0f)
        {
            const float m = 0.5f * (outL + outR);
            outL += (m - outL) * mono;
            outR += (m - outR) * mono;
        }

        const float og = outputGainSm.getNextValue();
        outL = softClip (outL * og);
        outR = softClip (outR * og);

        left[i] = outL;
        if (right != nullptr)
            right[i] = outR;
    }
}

} // namespace spora
