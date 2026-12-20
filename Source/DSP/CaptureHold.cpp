#include "CaptureHold.h"

#include <cmath>

namespace spora
{

// 閉じるしきい値と開くしきい値は、最近のピークとノイズフロアから 1 サンプルごとに求める。
// 固定のしきい値では、ノイズフロアが高い入力で閉じず、静かな演奏で開かなかった。
// 次の定数は、ピークとフロアを組み合わせるときの倍率と上下限
static constexpr float kCaptureFloorMult  = 3.16f;    // 閉じる: フロア + 10 dB
static constexpr float kCapturePeakMult   = 0.02f;    // 閉じる: ピーク - 34 dB
static constexpr float kCaptureHystMult   = 3.16f;    // 開く: 閉じるしきい値 + 10 dB
static constexpr float kCaptureThreshMin  = 0.0001259f; // 下限 -78 dBFS
static constexpr float kCaptureThreshMaxAbs      = 0.05f;   // 上限 -26 dBFS
static constexpr float kCaptureThreshMaxPeakMult = 0.25f;   // 上限 ピーク - 12 dB。-26 dBFS と小さいほうを使う

// 係数と、今の Release での保持時間を求める
void CaptureHold::prepare (double sampleRate) noexcept
{
    sr = sampleRate;

    // 入力が止まってからの検出を、グレインが鳴り終わるより速くする。
    // 止まった瞬間に出たグレインは、Blur が小さいときで約 130 ms 鳴る。それより遅く保持に入ると、
    // 一瞬音が途切れる。リリース 30 ms と確認 50 ms で、書き込み位置を戻すのが約 80〜90 ms 後になる
    envAttackCoeff  = static_cast<float> (1.0 - std::exp (-1.0 / (0.002 * sr)));   // 2 ms
    envReleaseCoeff = static_cast<float> (1.0 - std::exp (-1.0 / (0.030 * sr)));   // 30 ms
    closeStreakSamples = static_cast<int> (0.050 * sr);                            // 50 ms
    rewindSamples      = static_cast<int> (0.030 * sr);                            // 30 ms

    // ピークは 3 秒で減衰する。フロアは下がるときは 50 ms で速く、上がるときは 2 秒で遅く追う。
    // 遅く上げるのは、一瞬の大きな音でフロアが上がらないようにするため。
    // 演奏の途中で閉じないようにするのは、ピークからの上限の役目
    peakDecayCoeff = static_cast<float> (std::exp (-1.0 / (3.0 * sr)));
    floorFastCoeff = static_cast<float> (1.0 - std::exp (-1.0 / (0.050 * sr)));
    floorSlowCoeff = static_cast<float> (1.0 - std::exp (-1.0 / (2.0 * sr)));

    lastLoudAgeGateSamples = static_cast<juce::int64> (4.0 * sr);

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

// Release が変わったときだけ、保持時間を求め直す。std::pow を毎ブロック呼ばないため
void CaptureHold::setRelease (float release) noexcept
{
    if (release != lastReleaseForHold)
    {
        lastReleaseForHold = release;
        computeHoldTime();
    }
}

// lastReleaseForHold と sr から、保持時間と減衰の係数を求める。
// 保持時間は 0.25 × 240^Release 秒。Release が 0.99 以上なら無限に保持する
void CaptureHold::computeHoldTime() noexcept
{
    holdInfinite = lastReleaseForHold >= 0.99f;
    holdTimeSamples = holdInfinite
        ? static_cast<juce::int64> (0)
        : static_cast<juce::int64> (0.25 * std::pow (240.0, static_cast<double> (lastReleaseForHold)) * sr);
    holdDecayMul = holdInfinite
        ? 1.0f
        : std::exp (-6.907755f / static_cast<float> (juce::jmax (static_cast<juce::int64> (1),
                                                                 holdTimeSamples)));
}

// 1 サンプル分の判定。保持に入ったときと期限が切れたときに、それを返す。
//
// 見るのは Feed を足す前の入力。Feed の音で保持が続かないようにするため。
// 保持に入るとき、エンジンは書き込み位置を 1 回だけ戻し、消えかけた音ではなく鳴っていた音を残す。
// 保持中はリングに書かない。期限が切れたら書き込みを再開し、無音が入って音が自然に消える
CaptureHold::Event CaptureHold::process (float inputMono, int ringWriteIndex, bool releaseEnabled) noexcept
{
    // エンベロープと、最後に大きな音があった位置は、Release が 0 でも追う。
    // つまみを上げた瞬間に、正しい値になっている必要があるため
    const float absIn = std::abs (inputMono);
    const float envCoeff = absIn > captureEnv ? envAttackCoeff : envReleaseCoeff;
    captureEnv += envCoeff * (absIn - captureEnv);

    // しきい値のためのピークとフロア。これも Release によらず追う
    capturePeak = juce::jmax (absIn, capturePeak * peakDecayCoeff);
    // フロアは |x| ではなくエンベロープから追う。振動する信号は毎周期 0 の近くを通るので、
    // |x| の最小を追うとフロアがほぼ 0 になり、効かなくなる
    const float floorCoeff = captureEnv < captureFloor ? floorFastCoeff : floorSlowCoeff;
    captureFloor += floorCoeff * (captureEnv - captureFloor);

    // 閉じるしきい値 = max (フロア + 10 dB, ピーク - 34 dB)。
    // 演奏の途中で閉じないよう、上限 min (-26 dBFS, ピーク - 12 dB) で抑える。
    // 下限 -78 dBFS は最後にかけるので、まだ何も弾いていないときも下限が勝つ
    float closeThr = juce::jmax (captureFloor * kCaptureFloorMult, capturePeak * kCapturePeakMult);
    const float closeThrUpperBound = juce::jmin (kCaptureThreshMaxAbs, capturePeak * kCaptureThreshMaxPeakMult);
    closeThr = juce::jmin (closeThr, closeThrUpperBound);
    closeThr = juce::jmax (closeThr, kCaptureThreshMin);
    const float openThr = closeThr * kCaptureHystMult;

    // 最後に大きな音があった位置と、そこからの経過は、エンベロープではなく |x| で決める。
    // エンベロープはリリースの分だけ音の終わりより遅れる。それで位置を決めると、
    // 戻した書き込み位置が無音の中になり、Blur が小さいグレインは音まで届かない
    if (absIn > openThr && (captureState == State::active || ! releaseEnabled))
        lastLoudIdx = ringWriteIndex;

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
                        // 最後に大きな音があってから 4 秒以内のときだけ、保持に入る。
                        // 長い無音のあとで Release を上げても、古い音には戻らない。
                        // 入らないときは書き込みを続け、毎サンプル試し直さないよう closeStreak を戻す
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
        // Release が 0 のときはふつうに書き込むが、状態は新しい入力に合わせて動かす。
        // 無音の間につまみを上げても古い音は戻らず、新しい入力が来たときだけ開く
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
