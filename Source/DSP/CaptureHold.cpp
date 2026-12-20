#include "CaptureHold.h"

namespace spora
{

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

// 係数と、今の Release での保持時間を求める
void CaptureHold::prepare (double sampleRate) noexcept
{
    sr = sampleRate;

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

    lastLoudAgeGateSamples = (juce::int64) (4.0 * sr);

    // 保持時間はサンプル数で持つので、サンプルレートが変わったら求め直す。
    // ホストは同じ Release を渡し続けるので、setRelease() では求め直されない
    computeHoldTime();
}

// 入力が止まったとき、直前の音を保持する機能の状態を全て初期状態に戻す。
// prepare、reset、Panic、処理の再開から呼ぶ。Freeze の状態には触らない
void CaptureHold::reset (int ringWriteIndex) noexcept
{
    captureState = State::active;
    captureEnv = 0.0f;
    capturePeak = 0.0f;
    captureFloor = 0.0f;
    closeStreak = 0;
    lastLoudIdx = ringWriteIndex;
    holdElapsed = 0;
    holdGain = 1.0f;
    // 弾く前に保持が始まらないよう、最後に弾いてから 10 秒たったことにする
    lastLoudAge = static_cast<juce::int64> (10.0 * sr);
}

// Release (PLAN §3.12, direction 0711_1 §1): hold time = 0.25 * 240^r seconds,
// r >= 0.99 means infinite hold. Recomputed only when the parameter actually
// changes (mirrors the pDecay case above: std::pow must not run every block).
void CaptureHold::setRelease (float release) noexcept
{
    if (release != lastReleaseForHold)
    {
        lastReleaseForHold = release;
        computeHoldTime();
    }
}

// lastReleaseForHold と sr から、保持時間と減衰の係数を求める
void CaptureHold::computeHoldTime() noexcept
{
    holdInfinite = lastReleaseForHold >= 0.99f;
    holdTimeSamples = holdInfinite
        ? (juce::int64) 0
        : (juce::int64) (0.25 * std::pow (240.0, (double) lastReleaseForHold) * sr);
    holdDecayMul = holdInfinite
        ? 1.0f
        : std::exp (-6.907755f / (float) juce::jmax ((juce::int64) 1,
                                                     holdTimeSamples));
}

// 1 サンプル分の判定。保持に入ったときと期限が切れたときに、それを返す
CaptureHold::Event CaptureHold::process (float inputMono, int ringWriteIndex, bool releaseEnabled) noexcept
{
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

    if (absIn > openThr && (captureState == State::active || ! releaseEnabled))
        lastLoudIdx = ringWriteIndex;

    // Revival gate input (PLAN §3.12 amendment, direction 0712_1 §3): tracked
    // unconditionally, same cadence/condition-free as lastLoudIdx's marker is
    // meant to be current at the moment the user raises Release. Instantaneous
    // |input|, not the envelope, for the same reason lastLoudIdx above uses it.
    if (absIn > openThr)
        lastLoudAge = 0;
    else
        ++lastLoudAge;

    Event event = Event::none;
    if (releaseEnabled)
    {
        switch (captureState)
        {
            case State::active:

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
                            captureState = State::held;
                            holdElapsed = 0;
                            holdGain = 1.0f;
                            event = Event::enteredHeld;
                        }
                        closeStreak = 0;
                    }
                }
                else
                {
                    closeStreak = 0;
                }
                break;

            case State::held:
                if (captureEnv > openThr)
                {
                    captureState = State::active;
                    closeStreak = 0;
                }
                else if (! holdInfinite && ++holdElapsed >= holdTimeSamples)
                {
                    captureState = State::expired;
                    holdGain = 0.0f;
                    event = Event::expired;
                }
                else if (! holdInfinite)
                    holdGain *= holdDecayMul;
                break;

            case State::expired:
                if (captureEnv > openThr)
                {
                    captureState = State::active;
                    closeStreak = 0;
                }
                break;
        }
    }
    else
    {
        // Release off writes normally, but the latch still follows genuinely new
        // input. Raising the knob during silence therefore cannot revive an old
        // tail; only a new input crossing opens it again (direction 0730_1).
        if (captureEnv > openThr)
        {
            captureState = State::active;
            closeStreak = 0;
        }
        else
        {
            captureState = State::expired;
        }
    }

    return event;
}

} // namespace spora
