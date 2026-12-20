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
#include "CaptureHold.h"
#include "SporaParams.h"

namespace spora
{

// Spora の DSP 本体。juce_core と juce_audio_basics だけに依存する
class SporaEngine
{
public:
    SporaEngine();

    void prepare (double sampleRate, int maxBlockSize);
    void process (juce::AudioBuffer<float>& io, const juce::MidiBuffer& midi);
    void reset();
    void panic();
    void recoverAfterPause() noexcept;

    // 0..1 に正規化したパラメータ値を渡す。平滑化は内部で行う
    void setParameter (int index, float normalized);

    // ホストのテンポを渡す。0 以下なら取得不可とみなし、Sync 時は BPM パラメータを使う
    void setHostTempo (double bpmOrZero) noexcept;

    static const ParamDesc* getParamDescs (int& count);

    // 診断・オフラインテスト用。プラグイン本体からは使わない
    int getActiveGrainCount() const noexcept            { return grains.activeCount(); }
    juce::int64 getTotalGrainsSpawned() const noexcept  { return grains.totalSpawned(); }
    juce::int64 getTotalGrainsRejected() const noexcept { return grains.totalRejected(); }
    juce::int64 getTotalGrainsReversed() const noexcept { return grains.totalReversed(); }
    juce::int64 getFireEventCount() const noexcept      { return sched.fireEventCount(); }
    juce::int64 getGrainsFromSlots() const noexcept     { return grainsFromSlots; }
    double getFireIntervalCV() const noexcept           { return sched.fireIntervalCV(); }
    float getWatchdogGainMin() const noexcept           { return feedPath.watchdogGainMin(); }
    int getCaptureStateDebug() const noexcept           { return static_cast<int> (captureHold.state()); }
    int getRingWriteIndexDebug() const noexcept         { return ring.writeIndex(); }
    int getLastLoudIdxDebug() const noexcept            { return captureHold.lastLoudIndex(); }
    int getFreezeHeadDebug (int slot) const noexcept    { return freezeSlots.headIndex (slot); }

private:
    static float softClip (float x) noexcept;

    int fireGrains (int count, int forcedFreezeSlot = -1,
                    int forcedLengthSamples = 0,
                    bool fastAttackWindow = false) noexcept;
    void updateSyncPeriod() noexcept;
    void computeDecayCoeffs (float decayAmount) noexcept;
    bool isFreezeOn (int slot) const noexcept;

    double sr = 48000.0;
    bool   prepared = false;

    std::array<float, numParams> plainValue {};   // 実際の単位に戻したパラメータ値

    juce::SmoothedValue<float> inputGainSm, outputGainSm, mixSm, monoSm;
    juce::SmoothedValue<float> ageSm, feedGainSm;
    std::array<juce::SmoothedValue<float>, FreezeSlots::numSlots> freezeLevelSm;
    std::array<float, FreezeSlots::numSlots> freezeLevelGainCurrent {};

    RingBuffer     ring;
    FreezeSlots    freezeSlots;
    GrainEngine    grains;
    GrainScheduler sched;
    HazeDiffuser   diffuser;
    AgeChain       ageChain;
    FeedPath       feedPath;
    CaptureHold    captureHold;
    juce::Random   rng { 0x51023a };   // オーディオスレッド専用の乱数

    // ワウとフラッター。全グレイン共通の読み出し位置オフセットとしてエンジンが持つ
    double wowPhase = 0.0;
    double wowPhaseInc = 0.0;      // 0.7 Hz サイン波 LFO の位相増分
    float  flutterState = 0.0f;
    float  flutterCoeff = 0.0f;    // 約 6 Hz の 1 次ローパス係数
    float  flutterNorm = 1.0f;     // ローパスによる振幅の減衰を補う正規化係数

    float feedReturn = 0.0f;       // 1 サンプル遅れでリング書込に足す帰還信号

    // BPM 同期。値が変わったときだけ周期を再計算するための前回値
    double hostBpm = 0.0;
    bool   lastSyncOn = false;
    int    lastSyncDivIdx = 4;
    double lastBpmParam = 120.0;
    double lastHostBpmUsed = 0.0;

    // Decay。読み出し素材の経過時間減衰とグレインごとの寿命エンベロープ
    float decayTau = 8.0f;
    float grainDecayMul = 1.0f;
    int   decayToMinus60Samples = 1;
    float lastDecayForTau = -1.0f;

    // Freeze 維持レイヤー。ON のスロットごとに 250 ms グレインを 125 ms 間隔で最大 2 ボイス維持する
    std::array<int, FreezeSlots::numSlots> freezeMaintenanceCountdown {};
    int freezeMaintenanceLengthSamples = 1;

    // 診断: Freeze スロットから発火したグレインの累計
    juce::int64 grainsFromSlots = 0;

    // Panic の状態機械。20 ms フェードのあと、リングと 3 スロットを 16384 サンプル/ブロックで順に消す
    std::atomic<bool> panicPending { false };
    int panicFadeRemaining = 0;
    int panicFadeLength = 1;
    enum class ClearStage { ring, slot0, slot1, slot2, done };
    ClearStage clearStage = ClearStage::done;
    int clearRemaining = 0;
    int clearCursor = 0;

    JUCE_DECLARE_NON_COPYABLE (SporaEngine)
};

} // namespace spora
