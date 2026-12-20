#include "PluginProcessor.h"
#if ! defined (SPORA_HEADLESS_PROCESSOR_TEST)
 #include "PluginEditor.h"
 #include "UI/Spora/SporaPalette.h"
#endif

// パラメータ値のポインタをキャッシュする
SporaAudioProcessor::SporaAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", spora::createParameterLayout()),
      presetManager (apvts)
{
    int count = 0;
    const auto* descs = spora::SporaEngine::getParamDescs (count);
    for (int i = 0; i < count; ++i)
        paramValues[static_cast<size_t> (i)] = apvts.getRawParameterValue (descs[i].id);
}

// ホストへ Freeze OFF を通知し、エンジンへ Panic フラグを立てる
void SporaAudioProcessor::requestPanic()
{
    jassert (juce::MessageManager::getInstance()->isThisTheMessageThread());
    for (const auto* id : { "freeze1", "freeze2", "freeze3" })
    {
        auto* parameter = apvts.getParameter (id);
        if (parameter->getValue() == 0.0f) continue;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (0.0f);
        parameter->endChangeGesture();
    }
    panicRequested.store (true, std::memory_order_release);
}

// 再生開始前にエンジンと入力ルーティングのスムーザーを初期化する
void SporaAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (0);

    constexpr double routeRampSeconds = 0.020;
    routeLL.reset (sampleRate, routeRampSeconds);
    routeLR.reset (sampleRate, routeRampSeconds);
    routeRL.reset (sampleRate, routeRampSeconds);
    routeRR.reset (sampleRate, routeRampSeconds);

    autoInputIndex = 0;
    autoHoldRemaining = 0;
    autoHoldSamples = static_cast<juce::int64> (sampleRate * 0.250 + 0.5);

    setInputRouteTarget (getInputSource(), getTotalNumInputChannels());
    routeLL.setCurrentAndTargetValue (routeLL.getTargetValue());
    routeLR.setCurrentAndTargetValue (routeLR.getTargetValue());
    routeRL.setCurrentAndTargetValue (routeRL.getTargetValue());
    routeRR.setCurrentAndTargetValue (routeRR.getTargetValue());

    lastProcessMs = 0.0;
}

void SporaAudioProcessor::releaseResources()
{
}

// モノラル・ステレオの入出力レイアウトを受け入れる
bool SporaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())
        return false;

    return true;
}

// 現在の入力ソース設定を読み取る
SporaAudioProcessor::InputSource SporaAudioProcessor::getInputSource() const noexcept
{
    const int index = juce::jlimit (
        0, 3, juce::roundToInt (paramValues[static_cast<size_t> (spora::pInputSource)]->load (
                   std::memory_order_relaxed)));
    return static_cast<InputSource> (index);
}

// 入力ソース設定に応じて 2×2 ルーティング行列の目標値を決める
void SporaAudioProcessor::setInputRouteTarget (InputSource source,
                                                int numInputChannels) noexcept
{
    if (numInputChannels < 2)
        source = InputSource::input1;

    if (source == InputSource::autoSelect)
    {
        const bool standalone = juce::PluginHostType::getPluginLoadedAs()
                              == wrapperType_Standalone;
        source = standalone && autoInputIndex == 1
                   ? InputSource::input2 : InputSource::input1;
    }

    float ll = 1.0f, lr = 0.0f, rl = 1.0f, rr = 0.0f;
    if (source == InputSource::input2)
    {
        ll = 0.0f; lr = 1.0f; rl = 0.0f; rr = 1.0f;
    }
    else if (source == InputSource::stereo)
    {
        ll = 1.0f; lr = 0.0f; rl = 0.0f; rr = 1.0f;
    }

    routeLL.setTargetValue (ll);
    routeLR.setTargetValue (lr);
    routeRL.setTargetValue (rl);
    routeRR.setTargetValue (rr);
}

// 入力チャンネルを選択し、20 ms の平滑化つきで L/R へ振り分ける
void SporaAudioProcessor::routeInput (juce::AudioBuffer<float>& buffer,
                                      int numInputChannels,
                                      int numOutputChannels,
                                      int numSamples) noexcept
{
    const auto source = getInputSource();
    const bool standaloneAuto = source == InputSource::autoSelect
                             && numInputChannels > 1
                             && juce::PluginHostType::getPluginLoadedAs()
                                  == wrapperType_Standalone;

    // Standalone の Auto モード: もう一方の入力が +6 dB 以上大きければ切り替える
    if (standaloneAuto)
    {
        if (autoHoldRemaining > 0)
            autoHoldRemaining = juce::jmax (static_cast<juce::int64> (0),
                                            autoHoldRemaining - numSamples);

        if (autoHoldRemaining == 0)
        {
            constexpr float switchRatio = 1.9952623f; // +6 dB
            const float peak0 = buffer.getMagnitude (0, 0, numSamples);
            const float peak1 = buffer.getMagnitude (1, 0, numSamples);
            const float currentPeak = autoInputIndex == 0 ? peak0 : peak1;
            const float otherPeak   = autoInputIndex == 0 ? peak1 : peak0;

            if (otherPeak > 1.0e-6f && otherPeak > currentPeak * switchRatio)
            {
                autoInputIndex = 1 - autoInputIndex;
                autoHoldRemaining = autoHoldSamples;
            }
        }
    }

    setInputRouteTarget (source, numInputChannels);

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (juce::jmin (1, buffer.getNumChannels() - 1));
    const bool writeRight = numOutputChannels > 1;

    for (int i = 0; i < numSamples; ++i)
    {
        const float input0 = std::isfinite (left[i]) ? left[i] : 0.0f;
        const float raw1 = numInputChannels > 1 ? right[i] : input0;
        const float input1 = std::isfinite (raw1) ? raw1 : 0.0f;
        const float outL = input0 * routeLL.getNextValue()
                         + input1 * routeLR.getNextValue();
        const float outR = input0 * routeRL.getNextValue()
                         + input1 * routeRR.getNextValue();
        left[i] = outL;
        if (writeRight)
            right[i] = outR;
    }
}

// 1 ブロック分の入出力とパラメータ更新を行い、SporaEngine を呼ぶ
void SporaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numIn      = getTotalNumInputChannels();
    const int numOut     = getTotalNumOutputChannels();

    for (int i = numIn; i < numOut; ++i)
        buffer.clear (i, 0, numSamples);

    // モノラル入力・ステレオ出力のときは、エンジンが左右対称に受け取れるよう複製する
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    routeInput (buffer, numIn, numOut, numSamples);

    // 入力メーターの更新
    const float inputPeakL = buffer.getMagnitude (0, 0, numSamples);
    const float inputPeakR = numOut > 1
                               ? buffer.getMagnitude (1, 0, numSamples)
                               : inputPeakL;
    meters.updatePeak (meters.inPeak, juce::jmax (inputPeakL, inputPeakR));

    if (panicRequested.exchange (false, std::memory_order_acquire))
        engine.panic();

    // ホストのテンポ取得。SporaEngine は PlayHead を知らないので BPM だけ渡す
    double hostBpm = 0.0;
    if (auto* currentPlayHead = getPlayHead())
    {
        if (const auto position = currentPlayHead->getPosition())
        {
            if (const auto bpm = position->getBpm())
                hostBpm = *bpm;
        }
    }
    engine.setHostTempo (hostBpm);

    // 全パラメータを正規化値でエンジンへ渡す
    int count = 0;
    const auto* descs = spora::SporaEngine::getParamDescs (count);
    for (int i = 0; i < count; ++i)
        engine.setParameter (i, spora::normalizeForEngine (descs[i], paramValues[static_cast<size_t> (i)]->load (std::memory_order_relaxed)));

    // ホストの呼び出しが止まっていたかを判定する
    if (numSamples > 0)
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        bool paused = hostResetSeen.exchange (false);

        if (! isNonRealtime() && lastProcessMs > 0.0)
        {
            const auto blockMs = 1000.0 * numSamples / getSampleRate();
            const auto thresholdMs = juce::jmax (pauseThresholdMs, 4.0 * blockMs);
            if (now - lastProcessMs > thresholdMs)
                paused = true;
        }

        lastProcessMs = now;

        // 止まっていたら、その間に残っていた音をエンジンに消させる
        if (paused)
        {
            engine.recoverAfterPause();
        }
    }

    engine.process (buffer, midiMessages);

    // 出力メーターとクリップ検出の更新
    const float peakL = buffer.getMagnitude (0, 0, numSamples);
    const float peakR = numOut > 1 ? buffer.getMagnitude (1, 0, numSamples) : peakL;
    meters.updatePeak (meters.outPeakL, peakL);
    meters.updatePeak (meters.outPeakR, peakR);
    if (peakL > 0.999f || peakR > 0.999f)
        meters.clip.store (true, std::memory_order_relaxed);
}

// ホストからのリセット通知を記録し、次の processBlock で残留音を消す
void SporaAudioProcessor::reset()
{
    hostResetSeen.store (true);
}

// エディタを生成する。共有コンポーネントがコンストラクタでパレットを読むので先に適用する
juce::AudioProcessorEditor* SporaAudioProcessor::createEditor()
{
   #if defined (SPORA_HEADLESS_PROCESSOR_TEST)
    return nullptr;
   #else
    spora::ui::installSporaPalette();
    return new SporaAudioProcessorEditor (*this);
   #endif
}

// 現在のパラメータ状態を XML バイナリとしてホストへ書き出す
void SporaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = spora::copyHostParameterState (apvts);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

// ホストから受け取った XML バイナリをパラメータ状態へ復元する
void SporaAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            spora::restoreHostParameterState (apvts, state);
            stateRevision.fetch_add (1);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SporaAudioProcessor();
}
