#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <limits>
#include "PluginParameters.h"
#include "PresetManager.h"
#include "DSP/SporaEngine.h"

namespace spora
{

// オーディオスレッドから画面へ渡すメーターの値。atomic だけで受け渡す
struct Meters
{
    std::atomic<float> inPeak   { 0.0f };
    std::atomic<float> outPeakL { 0.0f };
    std::atomic<float> outPeakR { 0.0f };
    std::atomic<bool>  clip     { false };

    // オーディオ側はピークを上げるだけにする。下げるのは画面側
    void updatePeak (std::atomic<float>& slot, float blockPeak) noexcept
    {
        float current = slot.load (std::memory_order_relaxed);
        if (blockPeak > current)
            slot.store (blockPeak, std::memory_order_relaxed);
    }
};

} // namespace spora

//==============================================================================
// Thin wrapper: APVTS<->Engine bridge, bus layout, state, meters (PLAN §2.0).
// No DSP logic lives here.
class SporaAudioProcessor final : public juce::AudioProcessor
{
public:
    SporaAudioProcessor();
    ~SporaAudioProcessor() override = default;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    void reset() override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
   #if defined (SPORA_HEADLESS_PROCESSOR_TEST)
    bool hasEditor() const override                        { return false; }
   #else
    bool hasEditor() const override                        { return true; }
   #endif

    //==============================================================================
    const juce::String getName() const override            { return JucePlugin_Name; }

    bool acceptsMidi() const override                      { return true; }
    bool producesMidi() const override                     { return false; }
    bool isMidiEffect() const override                     { return false; }

    // Freeze と Release 最大では音が終わらないので、テールは無限と報告する。
    // JUCE の VST3 ラッパーは、これを kInfiniteTail に変える
    double getTailLengthSeconds() const override           { return std::numeric_limits<double>::infinity(); }

    //==============================================================================
    int getNumPrograms() override                          { return 1; }
    int getCurrentProgram() override                       { return 0; }
    void setCurrentProgram (int) override                  {}
    const juce::String getProgramName (int index) override { return index == 0 ? "Default" : juce::String {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Control entry point (GUI/MIDI message thread), never the audio callback.
    // Host parameter notifications happen here; Engine receives only an atomic flag.
    void requestPanic();
    uint64_t getStateRevision() const noexcept { return stateRevision.load() + presetManager.getRevision(); }

    juce::AudioProcessorValueTreeState apvts;
    spora::Meters meters;
    spora::PresetManager presetManager;

private:
    enum class InputSource { autoSelect = 0, input1, input2, stereo };

    InputSource getInputSource() const noexcept;
    void setInputRouteTarget (InputSource source, int numInputChannels) noexcept;
    void routeInput (juce::AudioBuffer<float>& buffer, int numInputChannels,
                     int numOutputChannels, int numSamples) noexcept;

    spora::SporaEngine engine;

    std::array<std::atomic<float>*, spora::numParams> paramValues {};
    std::atomic<bool> panicRequested { false };
    std::atomic<uint64_t> stateRevision { 0 };

    juce::SmoothedValue<float> routeLL { 1.0f };
    juce::SmoothedValue<float> routeLR { 0.0f };
    juce::SmoothedValue<float> routeRL { 0.0f };
    juce::SmoothedValue<float> routeRR { 1.0f };
    int autoInputIndex = 0;
    juce::int64 autoHoldRemaining = 0;
    juce::int64 autoHoldSamples = 0;

    std::atomic<bool> hostResetSeen { false };
    double lastProcessMs = 0.0;
    static constexpr double pauseThresholdMs = 500.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SporaAudioProcessor)
};
