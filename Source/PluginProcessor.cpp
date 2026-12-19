#include "PluginProcessor.h"
#include "HostParameterState.h"
#if ! defined (SPORA_HEADLESS_PROCESSOR_TEST)
 #include "PluginEditor.h"
 #include "UI/Spora/SporaPalette.h"
#endif

//==============================================================================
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
        paramValues[(size_t) i] = apvts.getRawParameterValue (descs[i].id);
}

//==============================================================================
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

SporaAudioProcessor::InputSource SporaAudioProcessor::getInputSource() const noexcept
{
    const int index = juce::jlimit (
        0, 3, juce::roundToInt (paramValues[(size_t) spora::pInputSource]->load (
                   std::memory_order_relaxed)));
    return static_cast<InputSource> (index);
}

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

    if (standaloneAuto)
    {
        if (autoHoldRemaining > 0)
            autoHoldRemaining = juce::jmax ((juce::int64) 0,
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

void SporaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numIn      = getTotalNumInputChannels();
    const int numOut     = getTotalNumOutputChannels();

    for (int i = numIn; i < numOut; ++i)
        buffer.clear (i, 0, numSamples);

    // mono in -> stereo out: duplicate so the engine sees a symmetric buffer
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    routeInput (buffer, numIn, numOut, numSamples);

    const float inputPeakL = buffer.getMagnitude (0, 0, numSamples);
    const float inputPeakR = numOut > 1
                               ? buffer.getMagnitude (1, 0, numSamples)
                               : inputPeakL;
    meters.updatePeak (meters.inPeak, juce::jmax (inputPeakL, inputPeakR));

    if (panicRequested.exchange (false, std::memory_order_acquire))
        engine.panic();

    // Host tempo (PLAN §2.0 / §3.2, direction 0710_3 §2): PlayHead access must stay in
    // the wrapper since SporaEngine may not depend on juce_audio_processors. Only the
    // plain BPM double crosses the boundary; 0 means "not available", in which case
    // the engine falls back to the `bpm` parameter when clockSync = Sync.
    double hostBpm = 0.0;
    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto bpm = position->getBpm())
                hostBpm = *bpm;
        }
    }
    engine.setHostTempo (hostBpm);

    int count = 0;
    const auto* descs = spora::SporaEngine::getParamDescs (count);
    for (int i = 0; i < count; ++i)
        engine.setParameter (i, spora::normalizeForEngine (descs[i], paramValues[(size_t) i]->load (std::memory_order_relaxed)));

    // 不具合修正:freeze on -> トラックミュート -> freeze off -> ミュート解除で
    // 意図しない音が鳴る問題
    // ホストからの呼び出しが止まったかどうかをOSのカウンタと照らして判定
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

        if (paused)
        {
            // engine.notifyResumedAfterPause();
        }
    }

    engine.process (buffer, midiMessages);

    const float peakL = buffer.getMagnitude (0, 0, numSamples);
    const float peakR = numOut > 1 ? buffer.getMagnitude (1, 0, numSamples) : peakL;
    meters.updatePeak (meters.outPeakL, peakL);
    meters.updatePeak (meters.outPeakR, peakR);
    if (peakL > 0.999f || peakR > 0.999f)
        meters.clip.store (true, std::memory_order_relaxed);
}

void SporaAudioProcessor::reset()
{
    hostResetSeen.store (true);
}

//==============================================================================
juce::AudioProcessorEditor* SporaAudioProcessor::createEditor()
{
   #if defined (SPORA_HEADLESS_PROCESSOR_TEST)
    return nullptr;
   #else
    // The shared LookAndFeel and components read the palette in their
    // constructors, so Spora's has to be installed before the editor exists.
    spora::ui::installSporaPalette();
    return new SporaAudioProcessorEditor (*this);
   #endif
}

//==============================================================================
void SporaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = spora::copyHostParameterState (apvts);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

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

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SporaAudioProcessor();
}
