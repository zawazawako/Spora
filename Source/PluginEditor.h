#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "PluginProcessor.h"
#include "UI/Components/LevelMeter.h"
#include "UI/Components/ParameterComboBox.h"
#include "UI/Components/ParameterKnob.h"
#include "UI/Components/ParameterSlider.h"
#include "UI/Components/ParameterToggle.h"
#include "UI/Components/SectionPanel.h"
#include "UI/LookAndFeel/ElectronicaLookAndFeel.h"
#include "UI/Spora/PitchIntervalSelector.h"
#include "UI/Spora/SporaDecoration.h"
#include "UI/Spora/SporaFader.h"
#include "UI/Spora/SporaFreezeButton.h"
#include "UI/Spora/SporaGlyph.h"
#include "UI/Spora/SporaLayout.h"

// プラグインのメイン UI。Easy / Advanced の 2 ページ切り替えと 30 Hz の表示更新を担う
class SporaAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                        private juce::Timer
{
public:
    explicit SporaAudioProcessorEditor (SporaAudioProcessor&);
    ~SporaAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using Metrics = electronica::Metrics;
    using Layout = spora::ui::SporaLayout;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // Pitch 選択と Chance ノブを 1 つの区画に見せる縦の区切り線
    struct VerticalRule final : juce::Component
    {
        void paint (juce::Graphics& g) override { g.fillAll (electronica::palette().border); }
    };

    // Macro ノブは単一パラメータではないため、ダブルクリックをエディタへ中継する
    struct DoubleClickRelay final : juce::MouseListener
    {
        std::function<void()> action;
        void mouseDoubleClick (const juce::MouseEvent&) override { if (action) action(); }
    };

    void timerCallback() override;

    void buildHeader();
    void buildGrain();
    void buildBottom();

    void layoutHeader (juce::Rectangle<int>);
    void layoutEasyGrain (juce::Rectangle<int>);
    void layoutAdvancedTime (juce::Rectangle<int>);
    void layoutAdvancedPitch (juce::Rectangle<int>);
    void layoutAdvancedTexture (juce::Rectangle<int>);
    void layoutFreeze (juce::Rectangle<int>);
    void layoutBlend (juce::Rectangle<int>);
    void layoutLevel (juce::Rectangle<int>);

    void configureFootnote (juce::Label&, const juce::String& text);
    void installCustomFormats();
    void refreshReadouts();

    float rawValue (const char*) const;
    void setAdvancedPage (bool);
    void updatePageVisibility();
    void beginMacroGesture (bool cloud);
    void updateMacroGesture (bool cloud);
    void endMacroGesture (bool cloud);
    void setMacroDefaults (bool cloud);
    void refreshPresetList (const juce::String& selectName = {});
    void loadSelectedPreset();
    void saveTypedPreset();
    void deleteSelectedPreset();
    void setPresetStatus (const juce::String&, bool error = false);

    SporaAudioProcessor& processorRef;
    electronica::ElectronicaLookAndFeel lookAndFeel;

    electronica::SectionPanel headerPanel;
    electronica::SectionPanel grainPanel { "GRAIN" };                 // Easy 専用
    electronica::SectionPanel pitchChancePanel { "PITCH + CHANCE" };  // Easy 内の入れ子区画
    electronica::SectionPanel timePanel { "TIME" };                   // Advanced 専用
    electronica::SectionPanel pitchPanel { "PITCH" };                 // Advanced 専用
    electronica::SectionPanel texturePanel { "TEXTURE" };             // Advanced 専用
    electronica::SectionPanel freezePanel { "FREEZE" };
    electronica::SectionPanel blendPanel { "BLEND" };
    electronica::SectionPanel levelPanel { "LEVEL" };

    spora::ui::SporaDecoration decoration;

    juce::Label productName, versionLabel;
    spora::ui::SporaGlyph glyph;
    electronica::ParameterSlider inputGain, outputGain;
    electronica::ParameterComboBox inputSource;
    electronica::ParameterToggle monoOut { "MONO" };
    juce::TextButton panicButton { "PANIC" };

    juce::TextButton easyButton { "EASY" }, advancedButton { "ADVANCED" };
    juce::ComboBox presetBox;
    juce::TextButton savePresetButton { "SAVE" }, deletePresetButton { "DEL" };
    juce::Label presetStatus;
    std::vector<spora::PresetEntry> presetEntries;
    bool rebuildingPresetList = false;
    bool advancedPage = false;

    juce::TextButton freeButton { "FREE" }, syncButton { "SYNC" };
    juce::ComboBox clockSyncProxy;
    electronica::ParameterKnob clock, bpm, clockRand;
    electronica::ParameterComboBox syncDiv;
    juce::Label easyClockMode;

    electronica::ParameterKnob cloudMacro, characterMacro;
    juce::Label cloudFootnote, characterFootnote;
    DoubleClickRelay cloudDoubleClick, characterDoubleClick;
    bool cloudGesture = false, characterGesture = false;
    float cloudStartA = 0.0f, cloudStartB = 0.0f, cloudStartMacro = 0.0f;
    float characterStartA = 0.0f, characterStartB = 0.0f, characterStartMacro = 0.0f;

    electronica::ParameterKnob blur, haze, age, feed, decay, release;

    // Easy と Advanced で 1 つのコンポーネントを共有し、ページ切替時に親パネルを付け替える
    spora::ui::PitchIntervalSelector pitchSelector;
    VerticalRule pitchChanceDivider;
    electronica::ParameterKnob chance;

    std::array<spora::ui::SporaFreezeButton, 3> freezeButtons {
        spora::ui::SporaFreezeButton { "FREEZE 1" },
        spora::ui::SporaFreezeButton { "FREEZE 2" },
        spora::ui::SporaFreezeButton { "FREEZE 3" }
    };
    std::array<std::unique_ptr<spora::ui::SporaFader>, 3> freezeLevels;
    juce::Label freezeLayerStatus;

    electronica::ParameterKnob spread, mix;

    electronica::LevelMeter inputMeter, outputMeterL, outputMeterR;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> clockSyncAttachment;
    std::array<std::unique_ptr<ButtonAttachment>, 3> freezeAttachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SporaAudioProcessorEditor)
};
