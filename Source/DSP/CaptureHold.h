#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace spora
{

// Release の保持。入力が止まったことを検出して、直前に鳴っていた音をリングに残す。
// 判定だけを行い、リングの書き込み位置を戻すことやグレインの操作は SporaEngine が行う
class CaptureHold
{
public:
    enum class State { active, held, expired };
    enum class Event { none, enteredHeld, expired };

    void prepare (double sampleRate) noexcept;
    void reset (int ringWriteIndex) noexcept;
    void setRelease (float release) noexcept;
    Event process (float inputMono, int ringWriteIndex, bool releaseEnabled) noexcept;

    State state() const noexcept                { return captureState; }
    float gain() const noexcept                 { return holdGain; }
    int lastLoudIndex() const noexcept          { return lastLoudIdx; }
    int rewindIndex() const noexcept            { return lastLoudIdx + rewindSamples; }

private:
    void computeHoldTime() noexcept;

    double sr = 48000.0;

    State captureState = State::active;
    float captureEnv = 0.0f;          // |inputMono| のエンベロープ
    float envAttackCoeff = 0.0f;      // 2 ms
    float envReleaseCoeff = 0.0f;     // 30 ms

    // 開閉のしきい値を、最近のピークとノイズフロアから決める
    float capturePeak = 0.0f;         // 約 3 秒で減衰するピーク
    float peakDecayCoeff = 0.0f;
    float captureFloor = 0.0f;        // ノイズフロア。下がるときは速く、上がるときは遅く追う
    float floorFastCoeff = 0.0f;      // 50 ms
    float floorSlowCoeff = 0.0f;      // 2 s

    int closeStreak = 0;              // エンベロープが閉じるしきい値を下回り続けたサンプル数
    int closeStreakSamples = 0;       // 50 ms
    int lastLoudIdx = 0;              // 最後に大きな音があったときのリングの書き込み位置
    int rewindSamples = 0;            // 30 ms

    // 保持に入るのは、最後に大きな音があってから 4 秒以内のときだけ
    juce::int64 lastLoudAge = 0;
    juce::int64 lastLoudAgeGateSamples = 0;

    juce::int64 holdElapsed = 0;
    juce::int64 holdTimeSamples = 0;  // holdInfinite のときは使わない
    bool holdInfinite = false;        // Release >= 0.99
    float holdGain = 1.0f;            // 保持中のゲイン。下がるだけで上がらない
    float holdDecayMul = 1.0f;        // holdTimeSamples で -60 dB になる
    float lastReleaseForHold = 0.0f;  // Release の既定値 0 と同じ。値が変わったときだけ計算する
};

} // namespace spora
