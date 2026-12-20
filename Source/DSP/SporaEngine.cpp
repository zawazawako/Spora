#include "SporaEngine.h"
#include <cmath>

namespace spora
{

static const char* const pitchChoices[] = { "+12", "+7", "0", "-5", "-12" };

// Pitch の中心音程と Chance のランダム変位を合成したピッチ比の表。
// 発火時の pow を避けるためコンパイル時に 5×5 通りをすべて計算する
static constexpr double kCenterRatio[5] = { 2.0, 1.4983, 1.0, 0.749153538, 0.5 };
static constexpr double kDeltaRatio[5]  = { 0.5, 0.749153538, 1.0, 1.4983, 2.0 };

// 変位テーブルの添字。昇順の -12, -5, 0, +7, +12 に対応する
static constexpr int kDeltaCenterIdx = 2;
static constexpr int kDeltaLowerPair[2] = { 0, 1 };   // -12, -5
static constexpr int kDeltaUpperPair[2] = { 3, 4 };   // +7, +12

static constexpr std::array<std::array<double, 5>, 5> buildChanceRatioTable() noexcept
{
    std::array<std::array<double, 5>, 5> t {};
    for (int c = 0; c < 5; ++c)
        for (int d = 0; d < 5; ++d)
            t[static_cast<size_t> (c)][static_cast<size_t> (d)] = kCenterRatio[static_cast<size_t> (c)] * kDeltaRatio[static_cast<size_t> (d)];
    return t;
}

// 中心音程 × 変位の 25 通り。範囲は 0.25〜4.0 で ±24 半音に対応する
static constexpr std::array<std::array<double, 5>, 5> kChanceRatioTable = buildChanceRatioTable();

// Chance の値からグレイン 1 個分の変位インデックス 0..4 を抽選する
static int chooseChanceDeltaIndex (float chance, juce::Random& rng) noexcept
{
    constexpr float tau = 0.7f;
    const float a = std::abs (chance);

    if (a <= 0.0f)
        return kDeltaCenterIdx;

    const int* pair = chance > 0.0f ? kDeltaUpperPair : kDeltaLowerPair;

    if (a <= tau)
    {
        // |chance| <= 0.7: 確率 |chance|/0.7 で符号方向のペアから選び、それ以外は中心に留まる
        const float p = a / tau;
        if (rng.nextFloat() >= p)
            return kDeltaCenterIdx;
        return pair[rng.nextInt (2)];
    }

    // |chance| > 0.7: 符号方向のペアのみから全 5 音程の一様分布へ線形に広げる
    const float beta = (a - tau) / (1.0f - tau);
    float probs[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    probs[static_cast<size_t> (pair[0])] += (1.0f - beta) * 0.5f;
    probs[static_cast<size_t> (pair[1])] += (1.0f - beta) * 0.5f;
    for (auto& pr : probs)
        pr += beta * 0.2f;

    const float r = rng.nextFloat();
    float cum = 0.0f;
    for (int i = 0; i < 5; ++i)
    {
        cum += probs[static_cast<size_t> (i)];
        if (r < cum)
            return i;
    }
    return 4;   // 浮動小数点の丸め誤差に対するフォールバック
}

static const char* const clockSyncChoices[] = { "Free", "Sync" };

// updateSyncPeriod() 内の beatsTable と同じ並びにする
static const char* const syncDivChoices[] =
{
    "1/1", "1/2.", "1/2", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16"
};

static const char* const inputSourceChoices[] =
{
    "Auto", "Input 1", "Input 2", "Stereo 1+2"
};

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
    { "clockSync",  "Sync",     ParamDesc::Type::Choice, 0, 0, 0, clockSyncChoices, 2, 0 },
    { "syncDiv",    "Div",      ParamDesc::Type::Choice, 0, 0, 0, syncDivChoices, 10, 4 },
    { "bpm",        "BPM",      ParamDesc::Type::Float, 40.0f, 240.0f, 120.0f },
    { "clockRand",  "Rand",     ParamDesc::Type::Float, -1.0f, 1.0f, 0.0f },
    { "decay",      "Decay",    ParamDesc::Type::Float, 0.0f, 1.0f, 0.0f },
    { "release",    "Release",  ParamDesc::Type::Float, 0.0f, 1.0f, 0.0f },
    { "freeze1Level", "Freeze 1 Level", ParamDesc::Type::Float, -24.0f, 0.0f, -6.0f },
    { "freeze2Level", "Freeze 2 Level", ParamDesc::Type::Float, -24.0f, 0.0f, -6.0f },
    { "freeze3Level", "Freeze 3 Level", ParamDesc::Type::Float, -24.0f, 0.0f, -6.0f },
    { "inputSource", "Input Source", ParamDesc::Type::Choice, 0, 0, 0,
      inputSourceChoices, 4, 3 },
};

// 全パラメータの定義配列と個数を返す
const ParamDesc* SporaEngine::getParamDescs (int& count)
{
    count = numParams;
    return paramDescs;
}

// 各パラメータの既定値を plainValue に詰める
SporaEngine::SporaEngine()
{
    for (int i = 0; i < numParams; ++i)
    {
        const auto& d = paramDescs[i];
        switch (d.type)
        {
            case ParamDesc::Type::Float:  plainValue[static_cast<size_t> (i)] = d.def; break;
            case ParamDesc::Type::Choice: plainValue[static_cast<size_t> (i)] = static_cast<float> (d.defaultIndex); break;
            case ParamDesc::Type::Bool:   plainValue[static_cast<size_t> (i)] = d.defaultOn ? 1.0f : 0.0f; break;
        }
    }
}

// サンプルレートに合わせて全バッファを確保し、係数とスムーザーを初期化する
void SporaEngine::prepare (double sampleRate, int)
{
    sr = sampleRate;

    // スムーザーの初期化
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
        freezeLevelSm[static_cast<size_t> (slot)].setCurrentAndTargetValue (gain);
        freezeLevelGainCurrent[static_cast<size_t> (slot)] = gain;
    }

    // 各 DSP モジュールの初期化。読み込み直後にフェードインしないよう Haze と Age は即時反映する
    ring.prepare (static_cast<int> (4.0 * sr));
    freezeSlots.prepare (ring.length(), sr);
    grains.prepare();
    sched.prepare (sr);
    sched.setClock (plainValue[pClock]);
    sched.setBlur (plainValue[pBlur]);
    diffuser.prepare (sr);
    diffuser.primeHaze (plainValue[pHaze]);
    ageChain.prepare (sr);
    ageChain.primeAge (plainValue[pAge]);
    feedPath.prepare (sr, plainValue[pAge]);

    // ワウとフラッターの係数。強いローパスで縮んだノイズ分散を flutterNorm で概ね ±1 に戻す
    wowPhase = 0.0;
    wowPhaseInc = juce::MathConstants<double>::twoPi * 0.7 / sr;

    flutterState = 0.0f;
    flutterCoeff = static_cast<float> (std::exp (-2.0 * juce::MathConstants<double>::pi * 6.0 / sr));
    flutterNorm = std::sqrt ((1.0f + flutterCoeff) / juce::jmax (1.0e-6f, 1.0f - flutterCoeff));

    feedReturn = 0.0f;

    panicFadeLength = static_cast<int> (0.020 * sr);
    panicFadeRemaining = 0;
    clearStage = ClearStage::done;
    clearRemaining = 0;
    clearCursor = 0;

    captureHold.prepare (sr);

    computeDecayCoeffs (plainValue[pDecay]);

    freezeMaintenanceCountdown.fill (-1);
    freezeMaintenanceLengthSamples = juce::jmax (16, static_cast<int> (0.250 * sr));
    captureHold.reset (ring.writeIndex());

    updateSyncPeriod();

    prepared = true;
}

// 再生停止やリセット時に全バッファと DSP の内部状態を即座に初期化する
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
        auto& sm = freezeLevelSm[static_cast<size_t> (slot)];
        sm.setCurrentAndTargetValue (sm.getTargetValue());
        freezeLevelGainCurrent[static_cast<size_t> (slot)] = sm.getCurrentValue();
    }

    ring.clear();
    freezeSlots.reset();
    grains.killAll();
    sched.reset();
    diffuser.reset();
    ageChain.reset();
    feedPath.reset();

    wowPhase = 0.0;
    flutterState = 0.0f;
    feedReturn = 0.0f;
    feedPath.clearDcBlocker();
    feedPath.resetWatchdog();

    captureHold.reset (ring.writeIndex());
    freezeMaintenanceCountdown.fill (-1);

    panicFadeRemaining = 0;
    clearStage = ClearStage::done;
    clearRemaining = 0;
    clearCursor = 0;
}

// 次の process() で Panic のフェードと分割クリアを開始させる
void SporaEngine::panic()
{
    panicPending.store (true, std::memory_order_release);
}

// Freeze スロットの ON/OFF を返す
bool SporaEngine::isFreezeOn (int slot) const noexcept
{
    return plainValue[static_cast<size_t> (pFreeze1 + slot)] >= 0.5f;
}

// ホストの呼び出しが止まった後に、鳴らすべきでない音を消す。
// process() と同じスレッドで、process() の直前に呼ぶ
void SporaEngine::recoverAfterPause() noexcept
{
    if (! prepared)
        return;

    // 止まる前から ON のままのスロットだけ残す
    for (int slot = 0; slot < FreezeSlots::numSlots; ++slot)
    {
        const bool onNow = isFreezeOn (slot);
        if (freezeSlots.wasOn (slot) && onNow)
        {
            // コピー途中なら最後までコピーし、リングを読んでいたグレインをスロットへ移す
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

    // 停止前の入力を読むグレインを止めてからリングを消す
    grains.killSource (&ring);
    ring.clear();

    // Haze、Age、Feed に残った音を消す
    diffuser.reset();
    ageChain.reset();
    feedPath.reset();
    feedReturn = 0.0f;
    feedPath.clearDcBlocker();

    captureHold.reset (ring.writeIndex());
}

// 正規化値 0..1 を実際の単位に戻して保存し、スムーザーや各モジュールへ反映する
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
            plain = static_cast<float> (juce::roundToInt (juce::jlimit (0.0f, 1.0f, normalized) * static_cast<float> (d.numChoices - 1)));
            break;
        case ParamDesc::Type::Bool:
            plain = normalized >= 0.5f ? 1.0f : 0.0f;
            break;
    }

    plainValue[static_cast<size_t> (index)] = plain;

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
            freezeLevelSm[static_cast<size_t> (slot)].setTargetValue (
                juce::Decibels::decibelsToGain (plain));
            break;
        }
        case pClock:      sched.setClock (plain); break;
        case pBlur:       sched.setBlur (plain); break;

        case pClockSync:
        case pSyncDiv:
        case pBpm:        updateSyncPeriod(); break;

        case pClockRand:  sched.setClockRand (plain); break;

        case pDecay:
            if (plain != lastDecayForTau)
                computeDecayCoeffs (plain);
            break;

        case pRelease:
            captureHold.setRelease (plain);
            break;

        default: break;   // Pitch、Spread、Chance などは次のグレイン発火時に読む
    }
}

// ホストのテンポを受け取り、値が変わったときだけ同期周期を更新する
void SporaEngine::setHostTempo (double bpmOrZero) noexcept
{
    if (hostBpm == bpmOrZero)
        return;
    hostBpm = bpmOrZero;
    updateSyncPeriod();
}

// 同期設定かテンポが変わったときだけ、スケジューラの同期周期を再計算する
void SporaEngine::updateSyncPeriod() noexcept
{
    // syncDivChoices に対応する 1 発火あたりの拍数
    static constexpr double beatsTable[10] =
    {
        4.0, 3.0, 2.0, 1.5, 1.0, 2.0 / 3.0, 0.75, 0.5, 1.0 / 3.0, 0.25
    };

    const bool   syncOn   = plainValue[pClockSync] >= 0.5f;
    const int    divIdx   = juce::jlimit (0, 9, static_cast<int> (plainValue[pSyncDiv]));
    const double bpmParam = static_cast<double> (plainValue[pBpm]);

    if (syncOn == lastSyncOn && divIdx == lastSyncDivIdx
        && bpmParam == lastBpmParam && hostBpm == lastHostBpmUsed)
        return;

    lastSyncOn = syncOn;
    lastSyncDivIdx = divIdx;
    lastBpmParam = bpmParam;
    lastHostBpmUsed = hostBpm;

    if (! syncOn)
    {
        sched.setSyncPeriodMs (0.0);
        return;
    }

    // ホストのテンポを優先し、取得できないときは BPM パラメータを使う。
    // クリックを避けるため拍の位相合わせはせず、周期だけを変える
    const double effectiveBpm = hostBpm > 0.0 ? hostBpm : bpmParam;
    const double periodMs = effectiveBpm > 0.0
        ? juce::jlimit (40.0, 6000.0, (60000.0 / effectiveBpm) * beatsTable[static_cast<size_t> (divIdx)])
        : 500.0;
    sched.setSyncPeriodMs (periodMs);
}

// Decay の係数を求める。0 でバイパス、1 で寿命がいちばん短い
void SporaEngine::computeDecayCoeffs (float decayAmount) noexcept
{
    lastDecayForTau = decayAmount;
    const float retention = 1.0f - decayAmount;
    decayTau = 0.25f * std::pow (32.0f, retention);
    const float decayToMinus60Sec = 0.06f * std::pow (128.0f, retention);
    decayToMinus60Samples = juce::jmax (1, static_cast<int> (decayToMinus60Sec * static_cast<float> (sr)));
    grainDecayMul = decayAmount <= 0.0001f
        ? 1.0f
        : std::exp (-6.907755f / (decayToMinus60Sec * static_cast<float> (sr)));
}

// 最終段のソフトクリップ。0.5 以下は線形に通し、0.5 超は tanh で ±1 未満に抑える
float SporaEngine::softClip (float x) noexcept
{
    if (! std::isfinite (x)) return 0.0f;
    constexpr float knee = 0.5f;
    const float ax = std::abs (x);
    if (ax <= knee)
        return x;
    const float sign = x > 0.0f ? 1.0f : -1.0f;
    return sign * (knee + (1.0f - knee) * std::tanh ((ax - knee) / (1.0f - knee)));
}

// グレインを count 個発火する。Freeze 維持用グレインが発火できたときはその長さを返す
int SporaEngine::fireGrains (int count, int forcedFreezeSlot,
                             int forcedLengthSamples,
                             bool fastAttackWindow) noexcept
{
    int lastMaintenanceLength = 0;
    const double bufferLen   = static_cast<double> (ring.length());
    const double grainLenAvg = sched.grainLengthSamples();
    const double spray       = sched.spraySamples();
    const float  spread      = plainValue[pSpread];
    const float  haze        = plainValue[pHaze];

    const int centerIdx = juce::jlimit (0, 4, static_cast<int> (plainValue[pPitch]));
    const float chance = plainValue[pChance];

    // 重なり数 D に対して sqrt(D) で音量を補正し、Blur や Clock による音量差を抑える
    const float ampBase = juce::jmin (1.5f, 1.3f / std::sqrt (sched.sustainedDensity()));

    const double safety = 0.010 * sr;
    const float reverseProb = 0.4f * haze;

    // 読み先候補となる Freeze スロットを集める。候補が 0 のときは抽選で乱数を消費しない
    int activeSlotIdx[FreezeSlots::numSlots];
    int numActiveSlots = 0;
    for (int s = 0; s < FreezeSlots::numSlots; ++s)
        if (freezeSlots.isSelectable (s))
            activeSlotIdx[numActiveSlots++] = s;

    // 有限の Release が期限切れのときはライブのリングを選ばない。Freeze は独立して鳴り続ける
    const bool liveSourceAllowed = ! (plainValue[pRelease] > 0.0f
                                      && captureHold.state() == CaptureHold::State::expired);
    if (! liveSourceAllowed && numActiveSlots == 0)
        return 0;

    for (int k = 0; k < count; ++k)
    {
        // ピッチ比、長さ、逆再生の決定
        const int deltaIdx = chooseChanceDeltaIndex (chance, rng);
        const double ratio = kChanceRatioTable[static_cast<size_t> (centerIdx)][static_cast<size_t> (deltaIdx)];

        // 長さを ±20 % 揺らして機械的な繰り返しを避ける
        const double lu = rng.nextDouble() * 2.0 - 1.0;
        int lengthSamples = forcedLengthSamples > 0
            ? juce::jmax (16, forcedLengthSamples)
            : juce::jmax (16, static_cast<int> (grainLenAvg * (1.0 + 0.2 * lu)));
        if (forcedFreezeSlot >= 0 && forcedLengthSamples <= 0)
            lengthSamples = juce::jmin (lengthSamples, juce::jmax (16, static_cast<int> (0.10 * sr)));
        double L = static_cast<double> (lengthSamples);

        bool reverse = rng.nextFloat() < reverseProb;

        // 読み先の選択。ライブと有効な Freeze スロットから一様に選ぶ。
        // 読み先ごとにヘッド速度とバッファ長が違うため、遅延範囲の計算より先に決める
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
                ++grainsFromSlots;

                // フェード中のスロットは発火時点で -60 dB 曲線のゲインを掛ける
                if (freezeSlots.isFading (slotIdx))
                {
                    const float t = static_cast<float> (freezeSlots.fadeElapsedSamples (slotIdx));
                    const float T = static_cast<float> (juce::jmax (1, freezeSlots.fadeLengthSamplesTotal()));
                    freezeFadeAmp = std::exp (-6.907755f * t / T);
                }
            }
        }

        // 安全な読み出し遅延範囲の計算。
        // 保持中のライブ書き込みヘッドは止まっているので速度 0、それ以外は 1 サンプル/サンプル
        const double headVel = (selectedSlotIdx < 0
                                && captureHold.state() == CaptureHold::State::held) ? 0.0 : 1.0;
        const double len = selectedSlotIdx >= 0
            ? static_cast<double> (freezeSlots.loopLengthSamplesTotal())
            : bufferLen;

        // 短い Decay のときにライブグレインが長すぎないよう、-60 dB 時間に収める
        if (selectedSlotIdx < 0 && plainValue[pDecay] > 0.0001f
            && lengthSamples > decayToMinus60Samples)
        {
            lengthSamples = juce::jmax (16, decayToMinus60Samples);
            L = static_cast<double> (lengthSamples);
        }

        // 再生中に書き込みヘッドを追い越さず、有効な過去データ内に収まる遅延範囲を求める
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
                // 逆再生で範囲を満たせないときは、捨てずに正再生へ切り替える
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
            // 極端なピッチ比で範囲が取れないときは、グレイン長を縮めて再計算する
            const double Leff = juce::jmin (L, 0.25 * len / juce::jmax (1.0, ratio));
            lengthSamples = juce::jmax (16, static_cast<int> (Leff));
            L = static_cast<double> (lengthSamples);
            if (reverse)
                computeReverse();
            else
                computeForward();
        }

        if (minDelay > maxDelay)
            continue;

        maxDelay = juce::jmax (minDelay, maxDelay);

        const double delay = juce::jmin (maxDelay, minDelay + rng.nextDouble() * spray);

        // グレインの組み立て
        Grain g;
        double start = static_cast<double> (headIdx) - delay;
        while (start < 0.0)
            start += len;
        g.readPos   = start;
        g.source    = sourceBuf;
        g.sourceStart = sourceStart;
        g.sourceLength = static_cast<int> (len);
        g.increment = reverse ? -ratio : ratio;
        g.remaining = lengthSamples;
        g.winPhase  = 0.0f;
        g.winInc    = 1.0f / static_cast<float> (lengthSamples);
        g.fastAttackWindow = fastAttackWindow
            || (selectedSlotIdx < 0 && plainValue[pDecay] > 0.0001f);
        g.maintenanceSlot = forcedFreezeSlot >= 0 && fastAttackWindow
            ? forcedFreezeSlot : -1;
        g.sourceSlot = selectedSlotIdx;
        g.decayGain = 1.0f;
        g.decayMul  = selectedSlotIdx < 0 ? grainDecayMul : 1.0f;

        // 音量とパンの計算。±1.5 dB の揺らぎに Decay・Release・Freeze 補正を掛ける
        const float ampVar = juce::Decibels::decibelsToGain ((rng.nextFloat() * 2.0f - 1.0f) * 1.5f);
        float amp = ampBase * ampVar;

        if (plainValue[pDecay] > 0.0001f)
        {
            const float ageSec = static_cast<float> (delay / sr);
            amp *= std::exp (-ageSec / decayTau);
        }

        if (selectedSlotIdx < 0 && captureHold.state() == CaptureHold::State::held)
            amp *= captureHold.gain();

        amp *= freezeFadeAmp;

        // ライブが抽選に混ざることで Freeze の発火確率が下がる分を音量で補う
        if (selectedSlotIdx >= 0 && liveSourceAllowed && numActiveSlots > 0)
            amp *= std::sqrt (static_cast<float> (numActiveSlots + 1) / static_cast<float> (numActiveSlots));

        const float pan = (rng.nextFloat() * 2.0f - 1.0f) * spread;
        const float angle = (pan + 1.0f) * 0.5f * juce::MathConstants<float>::halfPi;
        g.ampL = std::cos (angle) * amp;
        g.ampR = std::sin (angle) * amp;

        if (grains.spawn (g) && g.maintenanceSlot >= 0)
            lastMaintenanceLength = lengthSamples;
    }
    return lastMaintenanceLength;
}

// 1 ブロック分の音声を処理する。
// 信号順: 入力 → キャプチャ保持・リング書込 → グレイン発火・合成 → Haze → Age → Feed → Panic → Mix → ソフトクリップ
void SporaEngine::process (juce::AudioBuffer<float>& io, const juce::MidiBuffer& midi)
{
    // テストなどラッパーを通らない呼び出しでも非正規化数による負荷増を防ぐ
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midi);

    if (! prepared)
        return;

    const int numSamples  = io.getNumSamples();
    const int numChannels = io.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    // Panic の受付。Feed と DC ブロッカーは即座に消し、ウェットは 20 ms フェードする
    if (panicPending.exchange (false, std::memory_order_acquire))
    {
        panicFadeRemaining = panicFadeLength;
        feedReturn = 0.0f;
        feedPath.clearDcBlocker();

        captureHold.reset (ring.writeIndex());
        freezeMaintenanceCountdown.fill (-1);
    }

    // Panic 後の分割クリア。1 ブロックあたり合計 16384 サンプルまでをリングと 3 スロットで順に消す
    if (clearStage != ClearStage::done && panicFadeRemaining == 0)
    {
        int budget = 16384;
        while (budget > 0 && clearStage != ClearStage::done)
        {
            const int n = juce::jmin (budget, clearRemaining);
            if (clearStage == ClearStage::ring)
                ring.clearRange (clearCursor, n);
            else
                freezeSlots.clearRange (static_cast<int> (clearStage) - static_cast<int> (ClearStage::slot0), clearCursor, n);

            clearCursor = ring.wrap (clearCursor + n);
            clearRemaining -= n;
            budget -= n;

            if (clearRemaining <= 0)
            {
                clearStage = static_cast<ClearStage> (static_cast<int> (clearStage) + 1);
                clearCursor = 0;
                clearRemaining = clearStage != ClearStage::done ? ring.length() : 0;
            }
        }
    }

    // ブロック単位の係数更新
    diffuser.setHaze (plainValue[pHaze]);
    ageChain.setAge (plainValue[pAge]);
    feedPath.setAge (plainValue[pAge]);

    // Freeze スロットのブロック単位更新。ON/OFF エッジ検出、分割コピー、フェード進行
    for (int i = 0; i < FreezeSlots::numSlots; ++i)
    {
        const bool justTurnedOn = freezeSlots.setSlotOn (
            i, isFreezeOn (i), ring);
        freezeSlots.tickCopy (i, ring);
        freezeSlots.tickFade (i, numSamples);

        if (justTurnedOn)
            freezeMaintenanceCountdown[static_cast<size_t> (i)] = 0;
    }

    const bool releaseEnabled = plainValue[pRelease] > 0.0f;

    float* left  = io.getWritePointer (0);
    float* right = numChannels > 1 ? io.getWritePointer (1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        // 入力ゲインと非有限値の除去
        const float ageCurrent = ageSm.getNextValue();
        const float feedGainCurrent = feedGainSm.getNextValue();
        const float g = inputGainSm.getNextValue();
        const float gainedL = left[i] * g;
        const float gainedR = (right != nullptr ? right[i] : left[i]) * g;
        const float dryL = std::isfinite (gainedL) ? gainedL : 0.0f;
        const float dryR = std::isfinite (gainedR) ? gainedR : 0.0f;
        const float inputMono = 0.5f * (dryL + dryR);

        // Release: 入力停止を検出して直前の音をリングに残す
        const auto holdEvent = captureHold.process (inputMono, ring.writeIndex(), releaseEnabled);
        if (holdEvent == CaptureHold::Event::enteredHeld)
        {
            ring.setWriteIndex (ring.wrap (captureHold.rewindIndex()));

            // 保持開始直後の音の途切れを防ぐため、重なり数に応じたグレインを即座に発火する
            fireGrains (juce::jlimit (1, 8,
                static_cast<int> (std::ceil (sched.sustainedDensity()))));
        }
        else if (holdEvent == CaptureHold::Event::expired)
        {
            grains.killSource (&ring);
        }
        const bool writeAllowed = captureHold.state() != CaptureHold::State::held;

        // リング書込。保持中は書き込みヘッドを動かさない
        if (writeAllowed)
        {
            const float writeVal = inputMono + feedReturn;
            feedPath.updateWatchdog (writeVal);
            ring.write (writeVal);
        }

        // Freeze の再生ヘッドとレベル更新。発火より先に進めてライブの書き込みヘッドと歩調を合わせる
        freezeSlots.advancePlaybackHeads();

        for (int slot = 0; slot < FreezeSlots::numSlots; ++slot)
            freezeLevelGainCurrent[static_cast<size_t> (slot)]
                = freezeLevelSm[static_cast<size_t> (slot)].getNextValue();

        // グレイン発火。Freeze 維持レイヤーと全体のスケジューラ
        if (panicFadeRemaining == 0 && clearStage == ClearStage::done)
        {
            for (int slot = 0; slot < FreezeSlots::numSlots; ++slot)
            {
                auto& countdown = freezeMaintenanceCountdown[static_cast<size_t> (slot)];
                if (freezeSlots.isHolding (slot))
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

            const int fires = sched.tick (rng);
            if (fires > 0)
                fireGrains (fires);
        }

        // ワウとフラッターの読み出しオフセット
        const float wowOffset = static_cast<float> (ageCurrent * 0.008 * sr)
            * static_cast<float> (std::sin (wowPhase));
        wowPhase += wowPhaseInc;
        if (wowPhase >= juce::MathConstants<double>::twoPi)
            wowPhase -= juce::MathConstants<double>::twoPi;

        const float flutterNoise = rng.nextFloat() * 2.0f - 1.0f;
        flutterState = flutterNoise + flutterCoeff * (flutterState - flutterNoise);
        const float flutterOffset = static_cast<float> (ageCurrent * 0.0006 * sr)
            * flutterState * flutterNorm;

        // グレイン合成
        float wetL = 0.0f;
        float wetR = 0.0f;
        grains.renderAdd (wowOffset + flutterOffset,
                          freezeLevelGainCurrent.data(), wetL, wetR);

        if (! std::isfinite (wetL) || ! std::isfinite (wetR))
        {
            grains.killAll();
            wetL = wetR = 0.0f;
        }

        // ウェット処理: Haze → Age
        diffuser.processSample (wetL, wetR);
        ageChain.processSample (wetL, wetR, rng);

        if (! std::isfinite (wetL) || ! std::isfinite (wetR))
        {
            wetL = wetR = 0.0f;
            ageChain.reset();
            diffuser.reset();
            feedPath.reset();
            feedReturn = 0.0f;
            feedPath.clearDcBlocker();
        }

        // Feed の帰還信号。Panic 中と保持中は帰還を止める
        if (panicFadeRemaining > 0 || clearStage != ClearStage::done || ! writeAllowed)
            feedReturn = 0.0f;
        else
            feedReturn = feedPath.process (0.5f * (wetL + wetR),
                                           feedGainCurrent);

        // Panic のウェットフェード。終了時に全ボイスとエフェクトを消して分割クリアを始める
        if (panicFadeRemaining > 0)
        {
            const float fade = static_cast<float> (panicFadeRemaining) / static_cast<float> (panicFadeLength);
            wetL *= fade;
            wetR *= fade;
            if (--panicFadeRemaining == 0)
            {
                grains.killAll();
                diffuser.reset();
                ageChain.reset();
                feedPath.reset();

                freezeSlots.deactivateAll();
                clearStage = ClearStage::ring;
                clearRemaining = ring.length();
                clearCursor = 0;
            }
        }

        // Dry/Wet ミックス、Mono Out、出力ゲインとソフトクリップ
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
