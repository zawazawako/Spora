#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "UI/Spora/SporaPalette.h"
#include <cmath>

namespace
{
using electronica::ValueFormat;

double parseNumber (juce::String text)
{
    return text.retainCharacters ("-+0123456789.").getDoubleValue();
}

bool hasDigit (const juce::String& text)
{
    return text.containsAnyOf ("0123456789");
}

// Clock の 0..1 値をスケジューラと同じ 2.000 s〜0.0625 s の対数周期として表示する
juce::String clockSecondsText (float value)
{
    const double seconds = 2.0 * std::pow (0.0625 / 2.0, static_cast<double> (value));
    return juce::String (seconds, seconds >= 1.0 ? 2 : 3) + " s";
}

bool parseClockSeconds (const juce::String& text, float& value)
{
    if (! hasDigit (text))
        return false;

    const double seconds = juce::jlimit (0.0625, 2.0, parseNumber (text));
    value = static_cast<float> (std::log (seconds / 2.0) / std::log (0.0625 / 2.0));
    return true;
}

juce::String secondsText (float value)
{
    return juce::String (value, 2) + " s";
}

bool parseSeconds (const juce::String& text, float& value)
{
    if (! hasDigit (text))
        return false;

    value = static_cast<float> (parseNumber (text));
    return true;
}

juce::String percentText (float value)
{
    return juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, value) * 100.0f)) + "%";
}

bool parsePercent (const juce::String& text, float& value)
{
    if (! hasDigit (text))
        return false;

    value = static_cast<float> (parseNumber (text) / 100.0);
    return true;
}
} // namespace

// 全パネルとコントロールを組み立て、30 Hz の更新タイマーを開始する
SporaAudioProcessorEditor::SporaAudioProcessorEditor (SporaAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      inputGain (p.apvts, "inputGain", "INPUT", ValueFormat::decibels),
      outputGain (p.apvts, "outputGain", "OUTPUT", ValueFormat::decibels),
      inputSource ("SOURCE", electronica::ParameterComboBox::CaptionPlacement::left),
      clock (p.apvts, "clock", "CLOCK", ValueFormat::percent),
      bpm (p.apvts, "bpm", "BPM", ValueFormat::integer),
      clockRand (p.apvts, "clockRand", "RAND", ValueFormat::percent),
      syncDiv ("DIV"),
      cloudMacro ("CLOUD", { 0.0, 1.0 }, 0.0),
      characterMacro ("CHARACTER", { 0.0, 1.0 }, 0.0),
      blur (p.apvts, "blur", "BLUR", ValueFormat::percent),
      haze (p.apvts, "haze", "HAZE", ValueFormat::percent),
      age (p.apvts, "age", "AGE", ValueFormat::percent),
      feed (p.apvts, "feed", "FEED", ValueFormat::percent),
      decay (p.apvts, "decay", "DECAY", ValueFormat::percent),
      release (p.apvts, "release", "RELEASE", ValueFormat::percent),
      pitchSelector (p.apvts, "pitch", "INTERVAL"),
      chance (p.apvts, "chance", "CHANCE", ValueFormat::percent),
      spread (p.apvts, "spread", "SPREAD", ValueFormat::percent),
      mix (p.apvts, "mix", "MIX", ValueFormat::percent)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);

    addAndMakeVisible (headerPanel);
    addAndMakeVisible (grainPanel);
    addAndMakeVisible (timePanel);
    addAndMakeVisible (pitchPanel);
    addAndMakeVisible (texturePanel);
    addAndMakeVisible (freezePanel);
    addAndMakeVisible (blendPanel);
    addAndMakeVisible (levelPanel);
    grainPanel.addAndMakeVisible (pitchChancePanel);
    pitchChancePanel.setUsesTintedFill (true);

    buildHeader();
    buildGrain();
    buildBottom();
    installCustomFormats();

    setSize (Layout::windowWidth, Layout::windowHeight);
    refreshPresetList ("Init");
    setAdvancedPage (false);
    startTimerHz (30);
    timerCallback();
}

// タイマーとリスナーを外し、進行中の Macro ジェスチャがあれば終了する
SporaAudioProcessorEditor::~SporaAudioProcessorEditor()
{
    stopTimer();

    // 中継リスナーがノブより先に破棄されないよう明示的に外す
    cloudMacro.getSlider().removeMouseListener (&cloudDoubleClick);
    characterMacro.getSlider().removeMouseListener (&characterDoubleClick);

    if (cloudGesture)
        endMacroGesture (true);
    if (characterGesture)
        endMacroGesture (false);
    setLookAndFeel (nullptr);
}

// ヘッダー内のタイトル、ゲイン、入力選択、Panic、ページ切替、プリセット欄を初期化する
void SporaAudioProcessorEditor::buildHeader()
{
    const auto& c = electronica::palette();

    productName.setText ("Spora", juce::dontSendNotification);
    productName.setFont (electronica::type::productName (30.0f));
    productName.setColour (juce::Label::textColourId, c.textPrimary);
    headerPanel.addAndMakeVisible (productName);

    versionLabel.setText ("v" + juce::String (JucePlugin_VersionString), juce::dontSendNotification);
    versionLabel.setFont (electronica::type::value());
    versionLabel.setColour (juce::Label::textColourId, c.textSecondary);
    headerPanel.addAndMakeVisible (versionLabel);

    headerPanel.addAndMakeVisible (glyph);

    inputGain.setCaptionWidth (Layout::gainCaptionWidth);
    inputGain.setValueWidth (Layout::gainValueWidth);
    outputGain.setCaptionWidth (Layout::gainCaptionWidth);
    outputGain.setValueWidth (Layout::gainValueWidth);
    headerPanel.addAndMakeVisible (inputGain);
    headerPanel.addAndMakeVisible (outputGain);

    inputSource.box().addItemList ({ "AUTO", "INPUT 1", "INPUT 2", "STEREO 1+2" }, 1);
    inputSource.box().setJustificationType (juce::Justification::centredLeft);
    inputSource.setCaptionWidth (Layout::sourceCaptionWidth);
    inputSource.attachTo (processorRef.apvts, "inputSource");
    headerPanel.addAndMakeVisible (inputSource);

    monoOut.attachTo (processorRef.apvts, "monoOut");
    headerPanel.addAndMakeVisible (monoOut);

    panicButton.setColour (juce::TextButton::buttonColourId, c.dangerSoft);
    panicButton.setColour (juce::TextButton::textColourOffId, c.danger);
    panicButton.onClick = [this]
    {
        processorRef.requestPanic();
        processorRef.meters.clip.store (false, std::memory_order_relaxed);
    };
    headerPanel.addAndMakeVisible (panicButton);

    for (auto* button : { &easyButton, &advancedButton })
    {
        button->setClickingTogglesState (false);
        headerPanel.addAndMakeVisible (*button);
    }
    easyButton.setComponentID ("sporaEasyPage");
    advancedButton.setComponentID ("sporaAdvancedPage");
    easyButton.onClick = [this] { setAdvancedPage (false); };
    advancedButton.onClick = [this] { setAdvancedPage (true); };

    presetBox.setEditableText (true);
    presetBox.setJustificationType (juce::Justification::centredLeft);
    presetBox.setTextWhenNothingSelected ("TYPE PRESET NAME");
    presetBox.onChange = [this]
    {
        if (! rebuildingPresetList && presetBox.getSelectedId() > 0)
            loadSelectedPreset();
        else if (! rebuildingPresetList)
            deletePresetButton.setEnabled (false);
    };
    headerPanel.addAndMakeVisible (presetBox);

    savePresetButton.onClick = [this] { saveTypedPreset(); };
    deletePresetButton.onClick = [this] { deleteSelectedPreset(); };
    headerPanel.addAndMakeVisible (savePresetButton);
    headerPanel.addAndMakeVisible (deletePresetButton);

    presetStatus.setJustificationType (juce::Justification::centredRight);
    presetStatus.setFont (electronica::type::groupTitle());
    headerPanel.addAndMakeVisible (presetStatus);
}

// 中段の Clock、Texture、Pitch/Chance、Macro コントロールを初期化する
void SporaAudioProcessorEditor::buildGrain()
{
    // Free / Sync は Choice パラメータなので、非表示の ComboBox 経由で 2 ボタンと結ぶ
    for (auto* button : { &freeButton, &syncButton })
    {
        button->setClickingTogglesState (false);
        timePanel.addAndMakeVisible (*button);
    }
    freeButton.onClick = [this] { clockSyncProxy.setSelectedId (1, juce::sendNotificationSync); };
    syncButton.onClick = [this] { clockSyncProxy.setSelectedId (2, juce::sendNotificationSync); };

    clockSyncProxy.addItemList ({ "Free", "Sync" }, 1);
    clockSyncProxy.setVisible (false);
    addChildComponent (clockSyncProxy);
    clockSyncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processorRef.apvts, "clockSync", clockSyncProxy);

    timePanel.addAndMakeVisible (bpm);
    timePanel.addAndMakeVisible (clockRand);

    syncDiv.box().addItemList ({ "1/1", "1/2.", "1/2", "1/4.", "1/4", "1/4T",
                                "1/8.", "1/8", "1/8T", "1/16" }, 1);
    syncDiv.box().setJustificationType (juce::Justification::centred);
    syncDiv.attachTo (processorRef.apvts, "syncDiv");
    timePanel.addAndMakeVisible (syncDiv);

    for (auto* knob : { &blur, &haze, &age, &feed, &decay, &release })
        texturePanel.addAndMakeVisible (*knob);

    pitchChancePanel.addAndMakeVisible (pitchChanceDivider);

    grainPanel.addAndMakeVisible (cloudMacro);
    grainPanel.addAndMakeVisible (characterMacro);

    cloudMacro.getSlider().onDragStart = [this] { beginMacroGesture (true); };
    cloudMacro.getSlider().onValueChange = [this] { updateMacroGesture (true); };
    cloudMacro.getSlider().onDragEnd = [this] { endMacroGesture (true); };
    characterMacro.getSlider().onDragStart = [this] { beginMacroGesture (false); };
    characterMacro.getSlider().onValueChange = [this] { updateMacroGesture (false); };
    characterMacro.getSlider().onDragEnd = [this] { endMacroGesture (false); };

    cloudDoubleClick.action = [this] { setMacroDefaults (true); };
    characterDoubleClick.action = [this] { setMacroDefaults (false); };
    cloudMacro.getSlider().addMouseListener (&cloudDoubleClick, false);
    characterMacro.getSlider().addMouseListener (&characterDoubleClick, false);

    configureFootnote (easyClockMode, "FREE CLOCK");
    configureFootnote (cloudFootnote, "BLUR + HAZE");
    configureFootnote (characterFootnote, "AGE + FEED");
    grainPanel.addAndMakeVisible (easyClockMode);
    grainPanel.addAndMakeVisible (cloudFootnote);
    grainPanel.addAndMakeVisible (characterFootnote);

    // Easy ページでは Clock を触った瞬間に Free モードへ戻す
    clock.getSlider().onDragStart = [this]
    {
        if (advancedPage || rawValue ("clockSync") < 0.5f)
            return;

        if (auto* parameter = processorRef.apvts.getParameter ("clockSync"))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (0.0f);
            parameter->endChangeGesture();
        }
    };
}

// 下段の Freeze、Blend、レベルメーターを初期化する
void SporaAudioProcessorEditor::buildBottom()
{
    constexpr const char* freezeIds[] { "freeze1", "freeze2", "freeze3" };
    constexpr const char* levelIds[] { "freeze1Level", "freeze2Level", "freeze3Level" };

    for (size_t i = 0; i < freezeButtons.size(); ++i)
    {
        freezeButtons[i].setClickingTogglesState (true);
        freezePanel.addAndMakeVisible (freezeButtons[i]);
        freezeAttachments[i] = std::make_unique<ButtonAttachment> (processorRef.apvts, freezeIds[i], freezeButtons[i]);

        freezeLevels[i] = std::make_unique<spora::ui::SporaFader> (processorRef.apvts, levelIds[i], "GAIN");
        freezePanel.addAndMakeVisible (*freezeLevels[i]);
    }

    freezeLayerStatus.setJustificationType (juce::Justification::centred);
    freezeLayerStatus.setFont (electronica::type::groupTitle());
    freezeLayerStatus.setColour (juce::Label::textColourId, electronica::palette().textSecondary);
    freezePanel.addAndMakeVisible (freezeLayerStatus);

    blendPanel.addAndMakeVisible (spread);
    blendPanel.addAndMakeVisible (mix);

    inputMeter.setTitle ("IN");
    outputMeterL.setTitle ("L");
    outputMeterR.setTitle ("R");

    for (auto* meter : { &inputMeter, &outputMeterL, &outputMeterR })
    {
        meter->onClick = [this] { processorRef.meters.clip.store (false, std::memory_order_relaxed); };
        levelPanel.addAndMakeVisible (*meter);
    }
}

// ノブ下部の補足ラベルに共通の書式を当てる
void SporaAudioProcessorEditor::configureFootnote (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (electronica::type::groupTitle());
    label.setColour (juce::Label::textColourId, electronica::palette().textSecondary);
}

// Clock、Release、Macro の表示フォーマットと手入力パースを設定する
void SporaAudioProcessorEditor::installCustomFormats()
{
    clock.getValueLabel().setCustomFormat (clockSecondsText, parseClockSeconds);
    release.getValueLabel().setCustomFormat (secondsText, parseSeconds);

    cloudMacro.getValueLabel().attachToManual (
        [this] { return percentText (static_cast<float> (cloudMacro.getSlider().getValue())); },
        [this] (float value)
        {
            beginMacroGesture (true);
            cloudMacro.getSlider().setValue (juce::jlimit (0.0f, 1.0f, value), juce::dontSendNotification);
            updateMacroGesture (true);
            endMacroGesture (true);
        });

    characterMacro.getValueLabel().attachToManual (
        [this] { return percentText (static_cast<float> (characterMacro.getSlider().getValue())); },
        [this] (float value)
        {
            beginMacroGesture (false);
            characterMacro.getSlider().setValue (juce::jlimit (0.0f, 1.0f, value), juce::dontSendNotification);
            updateMacroGesture (false);
            endMacroGesture (false);
        });

    // 手動表示の Macro 値も共通のパーセント入力と同じ形式で解釈する
    cloudMacro.getValueLabel().setCustomFormat ({}, parsePercent);
    characterMacro.getValueLabel().setCustomFormat ({}, parsePercent);
}

// 背景色と粒子装飾を描画する。各パネルの描画はパネル自身が行う
void SporaAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (electronica::palette().background);
    decoration.paint (g);
}

// ウィンドウ全体を上・中・下の 3 段に分け、現在のページに応じて各パネルを配置する
void SporaAudioProcessorEditor::resized()
{
    decoration.rebuild (getLocalBounds().toFloat());

    auto area = getLocalBounds().reduced (Metrics::outerMargin);

    headerPanel.setBounds (area.removeFromTop (Layout::headerHeight));
    area.removeFromTop (Metrics::panelGap);
    auto bottom = area.removeFromBottom (Layout::bottomHeight);
    area.removeFromBottom (Metrics::panelGap);
    auto middle = area;

    layoutHeader (headerPanel.contentArea());

    if (advancedPage)
    {
        auto top = middle.removeFromTop (Layout::advancedRowHeight);
        middle.removeFromTop (Metrics::panelGap);

        timePanel.setBounds (top.removeFromLeft (Layout::advancedTimeWidth));
        top.removeFromLeft (Metrics::panelGap);
        pitchPanel.setBounds (top);
        texturePanel.setBounds (middle);

        layoutAdvancedTime (timePanel.contentArea());
        layoutAdvancedPitch (pitchPanel.contentArea());
        layoutAdvancedTexture (texturePanel.contentArea());
    }
    else
    {
        grainPanel.setBounds (middle);
        layoutEasyGrain (grainPanel.contentArea());
    }

    freezePanel.setBounds (bottom.removeFromLeft (Layout::freezeWidth));
    bottom.removeFromLeft (Metrics::panelGap);
    blendPanel.setBounds (bottom.removeFromLeft (Layout::blendWidth));
    bottom.removeFromLeft (Metrics::panelGap);
    levelPanel.setBounds (bottom);

    layoutFreeze (freezePanel.contentArea());
    layoutBlend (blendPanel.contentArea());
    layoutLevel (levelPanel.contentArea());
}

// ヘッダー内の 2 行を配置する
void SporaAudioProcessorEditor::layoutHeader (juce::Rectangle<int> area)
{
    auto upper = area.removeFromTop (Metrics::controlHeight * 2 + Layout::headerRowGap);
    area.removeFromTop (Layout::headerRowGap);

    auto identity = upper.removeFromLeft (Layout::identityWidth);
    auto nameRow = identity.removeFromTop (38);
    const auto nameWidth = electronica::type::widthOf (electronica::type::productName (30.0f), "Spora");
    productName.setBounds (nameRow.removeFromLeft (nameWidth + 8));
    nameRow.removeFromLeft (6);
    glyph.setBounds (nameRow.removeFromLeft (Layout::glyphWidth)
                         .withSizeKeepingCentre (Layout::glyphWidth, Layout::glyphHeight));
    versionLabel.setBounds (identity.removeFromTop (Metrics::captionHeight));
    upper.removeFromLeft (Metrics::panelGap);

    auto gains = upper.removeFromLeft (Layout::gainColumnWidth);
    inputGain.setBounds (gains.removeFromTop (Metrics::controlHeight));
    gains.removeFromTop (Layout::headerRowGap);
    outputGain.setBounds (gains.removeFromTop (Metrics::controlHeight));

    auto panic = upper.removeFromRight (Layout::panicWidth);
    panicButton.setBounds (panic.withSizeKeepingCentre (Layout::panicWidth, 34));
    upper.removeFromRight (Metrics::panelGap);

    auto source = upper.removeFromRight (Layout::sourceColumnWidth);
    inputSource.setBounds (source.removeFromTop (Metrics::controlHeight));
    source.removeFromTop (Layout::headerRowGap);
    // Source のキャプションではなくコンボボックスの左端に揃える
    monoOut.setBounds (source.removeFromTop (Metrics::controlHeight)
                           .withTrimmedLeft (Layout::sourceCaptionWidth)
                           .withWidth (monoOut.intrinsicWidth (Metrics::controlHeight)));

    auto row = area.withSizeKeepingCentre (area.getWidth(), Metrics::controlHeight);
    easyButton.setBounds (row.removeFromLeft (Layout::easyButtonWidth));
    row.removeFromLeft (6);
    advancedButton.setBounds (row.removeFromLeft (Layout::advancedButtonWidth));
    row.removeFromLeft (Metrics::panelGap);
    presetStatus.setBounds (row.removeFromLeft (Layout::presetStatusWidth));
    row.removeFromLeft (Metrics::panelGap);
    deletePresetButton.setBounds (row.removeFromRight (Layout::presetActionWidth));
    row.removeFromRight (6);
    savePresetButton.setBounds (row.removeFromRight (Layout::presetActionWidth));
    row.removeFromRight (Metrics::panelGap);
    presetBox.setBounds (row);
}

// Easy ページの中段を配置する
void SporaAudioProcessorEditor::layoutEasyGrain (juce::Rectangle<int> area)
{
    auto pitchArea = area.removeFromRight (Layout::easyPitchWidth);
    area.removeFromRight (Metrics::panelGap);
    pitchChancePanel.setBounds (pitchArea);

    auto inner = pitchChancePanel.contentArea();
    auto intervalColumn = inner.removeFromLeft (Layout::easyIntervalWidth);
    inner.removeFromLeft (Metrics::panelGap);

    pitchChanceDivider.setBounds (inner.removeFromLeft (1)
                                      .withSizeKeepingCentre (1, inner.getHeight() - Metrics::panelGap * 2));
    inner.removeFromLeft (Metrics::panelGap);

    // Interval と Chance のキャプション高さを揃えるため上揃えにする
    pitchSelector.setBounds (intervalColumn.removeFromTop (Layout::easySelectorHeight));
    chance.setBounds (inner.withSizeKeepingCentre (
        inner.getWidth(), juce::jmin (inner.getHeight(), Layout::easyKnobUnitHeight)));
    chance.setKnobInset (0);

    electronica::ParameterKnob* knobs[] { &clock, &cloudMacro, &characterMacro };
    juce::Label* footnotes[] { &easyClockMode, &cloudFootnote, &characterFootnote };
    const auto columnWidth = (area.getWidth() - 2 * Metrics::panelGap) / 3;

    for (int i = 0; i < 3; ++i)
    {
        auto column = area.removeFromLeft (columnWidth);
        area.removeFromLeft (Metrics::panelGap);

        // ノブと補足ラベルを 1 塊として縦方向の中央に収める
        const auto unitHeight = juce::jmin (column.getHeight() - Layout::footnoteHeight,
                                            Layout::easyKnobUnitHeight);
        auto unit = column.withSizeKeepingCentre (column.getWidth(),
                                                  unitHeight + Layout::footnoteHeight);
        knobs[i]->setBounds (unit.removeFromTop (unitHeight));
        knobs[i]->setKnobInset (Layout::easyKnobInset);
        footnotes[i]->setBounds (unit);
    }
}

// Advanced ページの TIME パネルを配置する
void SporaAudioProcessorEditor::layoutAdvancedTime (juce::Rectangle<int> area)
{
    // モードボタンと Div をノブのキャプション・操作行の高さに揃える
    auto modeColumn = area.removeFromLeft (Layout::advancedModeButtonWidth * 2 + 4);
    modeColumn.removeFromTop (Metrics::captionHeight);
    auto modeRow = modeColumn.removeFromTop (Metrics::controlHeight);
    freeButton.setBounds (modeRow.removeFromLeft (Layout::advancedModeButtonWidth));
    modeRow.removeFromLeft (4);
    syncButton.setBounds (modeRow.removeFromLeft (Layout::advancedModeButtonWidth));
    area.removeFromLeft (Metrics::panelGap);

    const auto knobWidth = 88;
    clock.setBounds (area.removeFromLeft (knobWidth));
    clock.setKnobInset (Layout::advancedKnobInset);
    area.removeFromLeft (8);
    bpm.setBounds (area.removeFromLeft (knobWidth));
    bpm.setKnobInset (Layout::advancedKnobInset);
    area.removeFromLeft (8);

    auto divColumn = area.removeFromLeft (Layout::advancedDivWidth);
    syncDiv.setBounds (divColumn.removeFromTop (Metrics::captionHeight + Metrics::controlHeight));
    area.removeFromLeft (8);

    clockRand.setBounds (area.removeFromLeft (knobWidth));
    clockRand.setKnobInset (Layout::advancedKnobInset);
}

// Advanced ページの PITCH パネルを配置する
void SporaAudioProcessorEditor::layoutAdvancedPitch (juce::Rectangle<int> area)
{
    pitchSelector.setBounds (area.removeFromLeft (Layout::advancedIntervalWidth));
    area.removeFromLeft (Metrics::panelGap);
    chance.setBounds (area.removeFromLeft (juce::jmin (area.getWidth(), 140)));
    chance.setKnobInset (Layout::advancedKnobInset);
}

// Advanced ページの TEXTURE パネルに 6 ノブを均等配置する
void SporaAudioProcessorEditor::layoutAdvancedTexture (juce::Rectangle<int> area)
{
    electronica::ParameterKnob* knobs[] { &blur, &haze, &age, &feed, &decay, &release };
    const auto columnWidth = (area.getWidth() - 5 * 8) / 6;

    for (auto* knob : knobs)
    {
        knob->setBounds (area.removeFromLeft (columnWidth));
        knob->setKnobInset (Layout::advancedKnobInset);
        area.removeFromLeft (8);
    }
}

// 下段左の FREEZE パネルをページに応じて配置する
void SporaAudioProcessorEditor::layoutFreeze (juce::Rectangle<int> area)
{
    if (advancedPage)
    {
        const auto columnWidth = (area.getWidth() - 2 * Metrics::panelGap) / 3;

        for (size_t i = 0; i < freezeButtons.size(); ++i)
        {
            auto column = area.removeFromLeft (columnWidth);
            area.removeFromLeft (Metrics::panelGap);
            freezeButtons[i].setBounds (column.removeFromTop (Layout::freezeButtonHeight));
            column.removeFromTop (Layout::headerRowGap);
            freezeLevels[i]->setBounds (column.removeFromTop (Metrics::captionHeight + 24 + Metrics::valueHeight));
        }

        return;
    }

    auto status = area.removeFromBottom (Metrics::valueHeight);
    freezeLayerStatus.setBounds (status);

    auto row = area.withSizeKeepingCentre (area.getWidth(), Metrics::captionHeight + 24 + Metrics::valueHeight);
    auto buttonColumn = row.removeFromLeft (Layout::easyFreezeButtonWidth);
    freezeButtons[0].setBounds (buttonColumn.withSizeKeepingCentre (
        Layout::easyFreezeButtonWidth, Layout::freezeButtonHeight + 6));
    row.removeFromLeft (Metrics::panelGap * 2);
    freezeLevels[0]->setBounds (row);
}

// 下段中央の BLEND パネルを配置する
void SporaAudioProcessorEditor::layoutBlend (juce::Rectangle<int> area)
{
    const auto columnWidth = (area.getWidth() - Metrics::panelGap) / 2;
    spread.setBounds (area.removeFromLeft (columnWidth));
    area.removeFromLeft (Metrics::panelGap);
    mix.setBounds (area.removeFromLeft (columnWidth));
}

// 下段右の LEVEL パネルに 3 本のメーターを配置する
void SporaAudioProcessorEditor::layoutLevel (juce::Rectangle<int> area)
{
    electronica::LevelMeter* meters[] { &inputMeter, &outputMeterL, &outputMeterR };
    const auto columnWidth = (area.getWidth() - 2 * 8) / 3;

    for (auto* meter : meters)
    {
        meter->setBounds (area.removeFromLeft (columnWidth));
        area.removeFromLeft (8);
    }
}

// APVTS から現在のパラメータ実値を読み取る
float SporaAudioProcessorEditor::rawValue (const char* id) const
{
    if (auto* value = processorRef.apvts.getRawParameterValue (id))
        return value->load (std::memory_order_relaxed);

    return 0.0f;
}

// Easy / Advanced ページを切り替えてレイアウトを作り直す
void SporaAudioProcessorEditor::setAdvancedPage (bool shouldShowAdvanced)
{
    advancedPage = shouldShowAdvanced;
    easyButton.setToggleState (! advancedPage, juce::dontSendNotification);
    advancedButton.setToggleState (advancedPage, juce::dontSendNotification);
    updatePageVisibility();
    resized();
    repaint();
}

// 現在のページに合わせて共有コントロールの親パネルと表示状態を切り替える
void SporaAudioProcessorEditor::updatePageVisibility()
{
    // Clock、Pitch 選択、Chance は複製せず、表示中ページのパネルへ親を付け替える
    (advancedPage ? timePanel : grainPanel).addAndMakeVisible (clock);
    (advancedPage ? pitchPanel : pitchChancePanel).addAndMakeVisible (pitchSelector);
    (advancedPage ? pitchPanel : pitchChancePanel).addAndMakeVisible (chance);
    pitchChanceDivider.setVisible (! advancedPage);

    grainPanel.setVisible (! advancedPage);
    timePanel.setVisible (advancedPage);
    pitchPanel.setVisible (advancedPage);
    texturePanel.setVisible (advancedPage);

    freezeLayerStatus.setVisible (! advancedPage);

    for (size_t i = 1; i < freezeButtons.size(); ++i)
    {
        freezeButtons[i].setVisible (advancedPage);
        freezeLevels[i]->setVisible (advancedPage);
    }
}

// Macro のドラッグ開始時に基準値を記録し、対象 2 パラメータのジェスチャを始める
void SporaAudioProcessorEditor::beginMacroGesture (bool cloud)
{
    const char* idA = cloud ? "blur" : "age";
    const char* idB = cloud ? "haze" : "feed";
    auto& active = cloud ? cloudGesture : characterGesture;
    auto& startA = cloud ? cloudStartA : characterStartA;
    auto& startB = cloud ? cloudStartB : characterStartB;
    auto& startMacro = cloud ? cloudStartMacro : characterStartMacro;

    startA = rawValue (idA);
    startB = rawValue (idB);
    startMacro = 0.5f * (startA + startB);
    active = true;

    if (auto* parameter = processorRef.apvts.getParameter (idA)) parameter->beginChangeGesture();
    if (auto* parameter = processorRef.apvts.getParameter (idB)) parameter->beginChangeGesture();
}

// Macro の変化分を対象 2 パラメータへ反映する
void SporaAudioProcessorEditor::updateMacroGesture (bool cloud)
{
    const bool active = cloud ? cloudGesture : characterGesture;
    if (! active)
        return;

    const char* idA = cloud ? "blur" : "age";
    const char* idB = cloud ? "haze" : "feed";
    const float startA = cloud ? cloudStartA : characterStartA;
    const float startB = cloud ? cloudStartB : characterStartB;
    const float startMacro = cloud ? cloudStartMacro : characterStartMacro;
    const float currentMacro = static_cast<float> (cloud ? cloudMacro.getSlider().getValue()
                                                         : characterMacro.getSlider().getValue());

    if (auto* parameter = processorRef.apvts.getParameter (idA))
        parameter->setValueNotifyingHost (spora::macroParameterValue (startA, startMacro, currentMacro));
    if (auto* parameter = processorRef.apvts.getParameter (idB))
        parameter->setValueNotifyingHost (spora::macroParameterValue (startB, startMacro, currentMacro));
}

// 対象 2 パラメータのジェスチャを終了する
void SporaAudioProcessorEditor::endMacroGesture (bool cloud)
{
    const char* idA = cloud ? "blur" : "age";
    const char* idB = cloud ? "haze" : "feed";

    if (auto* parameter = processorRef.apvts.getParameter (idA)) parameter->endChangeGesture();
    if (auto* parameter = processorRef.apvts.getParameter (idB)) parameter->endChangeGesture();

    (cloud ? cloudGesture : characterGesture) = false;
}

// Macro ダブルクリック時に対象 2 パラメータを既定値へ戻す
void SporaAudioProcessorEditor::setMacroDefaults (bool cloud)
{
    const char* idA = cloud ? "blur" : "age";
    const char* idB = cloud ? "haze" : "feed";

    // 4 つとも 0..1 の Float なので、既定値の 0..1 の値がそのまま実際の値になる
    float sum = 0.0f;
    for (const auto* id : { idA, idB })
    {
        if (auto* parameter = processorRef.apvts.getParameter (id))
        {
            const auto value = parameter->getDefaultValue();
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (value);
            parameter->endChangeGesture();
            sum += value;
        }
    }

    (cloud ? cloudMacro : characterMacro).getSlider().setValue (0.5 * sum, juce::dontSendNotification);
}

// PresetManager から一覧を取り直し、プリセット選択欄を再構築する
void SporaAudioProcessorEditor::refreshPresetList (const juce::String& selectName)
{
    rebuildingPresetList = true;
    presetEntries = processorRef.presetManager.getPresets();
    presetBox.clear (juce::dontSendNotification);

    bool factoryHeadingAdded = false;
    bool userHeadingAdded = false;
    int selectedId = 0;

    for (size_t i = 0; i < presetEntries.size(); ++i)
    {
        const auto& entry = presetEntries[i];

        if (entry.factory && ! factoryHeadingAdded)
        {
            presetBox.addSectionHeading ("FACTORY");
            factoryHeadingAdded = true;
        }

        if (! entry.factory && ! userHeadingAdded)
        {
            presetBox.addSeparator();
            presetBox.addSectionHeading ("USER");
            userHeadingAdded = true;
        }

        presetBox.addItem (entry.name, static_cast<int> (i) + 1);

        if (entry.name.equalsIgnoreCase (selectName))
            selectedId = static_cast<int> (i) + 1;
    }

    if (selectedId > 0)
        presetBox.setSelectedId (selectedId, juce::dontSendNotification);
    else if (selectName.isNotEmpty())
        presetBox.setText (selectName, juce::dontSendNotification);
    else
        presetBox.setSelectedId (0, juce::dontSendNotification);

    deletePresetButton.setEnabled (selectedId > 0
        && ! presetEntries[static_cast<size_t> (selectedId) - 1].factory);
    rebuildingPresetList = false;
}

// 選択中のプリセットを読み込む
void SporaAudioProcessorEditor::loadSelectedPreset()
{
    const int index = presetBox.getSelectedId() - 1;
    if (! juce::isPositiveAndBelow (index, static_cast<int> (presetEntries.size())))
        return;

    const auto status = processorRef.presetManager.loadPreset (presetEntries[static_cast<size_t> (index)]);
    deletePresetButton.setEnabled (! presetEntries[static_cast<size_t> (index)].factory);
    setPresetStatus (status.wasOk() ? "LOADED" : status.getErrorMessage(), status.failed());
}

// 入力欄の名前でユーザープリセットを保存する
void SporaAudioProcessorEditor::saveTypedPreset()
{
    const auto name = presetBox.getText().trim();
    const auto status = processorRef.presetManager.saveUserPreset (name);

    if (status.wasOk())
        refreshPresetList (name);

    setPresetStatus (status.wasOk() ? "SAVED" : status.getErrorMessage(), status.failed());
}

// 選択中のユーザープリセットを削除する
void SporaAudioProcessorEditor::deleteSelectedPreset()
{
    const int index = presetBox.getSelectedId() - 1;
    if (! juce::isPositiveAndBelow (index, static_cast<int> (presetEntries.size())))
        return;

    const auto status = processorRef.presetManager.deleteUserPreset (presetEntries[static_cast<size_t> (index)]);

    if (status.wasOk())
        refreshPresetList();

    setPresetStatus (status.wasOk() ? "DELETED" : status.getErrorMessage(), status.failed());
}

// プリセット操作の結果メッセージを色つきで表示する
void SporaAudioProcessorEditor::setPresetStatus (const juce::String& text, bool error)
{
    const auto& c = electronica::palette();
    presetStatus.setColour (juce::Label::textColourId, error ? c.danger : c.accentStrong);
    presetStatus.setText (text.toUpperCase(), juce::dontSendNotification);
}

// 全ノブ、ゲインスライダー、Freeze フェーダーの数値表示を更新する
void SporaAudioProcessorEditor::refreshReadouts()
{
    electronica::ParameterKnob* knobs[] { &clock, &bpm, &clockRand, &cloudMacro, &characterMacro,
                                          &blur, &haze, &age, &feed, &decay, &release,
                                          &chance, &spread, &mix };
    for (auto* knob : knobs)
        knob->refresh();

    inputGain.refresh();
    outputGain.refresh();

    for (auto& fader : freezeLevels)
        fader->refresh();
}

// 30 Hz でメーター、Sync 有効状態、Macro 表示、Freeze 稼働数、数値表示を更新する
void SporaAudioProcessorEditor::timerCallback()
{
    const auto clipped = processorRef.meters.clip.load (std::memory_order_relaxed);
    inputMeter.setLevel (processorRef.meters.inPeak.exchange (0.0f, std::memory_order_relaxed), clipped);
    outputMeterL.setLevel (processorRef.meters.outPeakL.exchange (0.0f, std::memory_order_relaxed), clipped);
    outputMeterR.setLevel (processorRef.meters.outPeakR.exchange (0.0f, std::memory_order_relaxed), clipped);

    const auto isSync = rawValue ("clockSync") >= 0.5f;
    freeButton.setToggleState (! isSync, juce::dontSendNotification);
    syncButton.setToggleState (isSync, juce::dontSendNotification);
    clock.getSlider().setEnabled (! advancedPage || ! isSync);
    bpm.getSlider().setEnabled (isSync);
    syncDiv.box().setEnabled (isSync);

    easyClockMode.setText (isSync ? juce::String::fromUTF8 ("SYNC \xc2\xb7 MOVE FOR FREE")
                                  : juce::String ("FREE CLOCK"),
                           juce::dontSendNotification);

    if (! cloudGesture)
        cloudMacro.getSlider().setValue (0.5 * (rawValue ("blur") + rawValue ("haze")),
                                         juce::dontSendNotification);
    if (! characterGesture)
        characterMacro.getSlider().setValue (0.5 * (rawValue ("age") + rawValue ("feed")),
                                             juce::dontSendNotification);

    pitchSelector.refresh();

    const int activeLayers = (rawValue ("freeze1") >= 0.5f ? 1 : 0)
                           + (rawValue ("freeze2") >= 0.5f ? 1 : 0)
                           + (rawValue ("freeze3") >= 0.5f ? 1 : 0);
    freezeLayerStatus.setText (juce::String (activeLayers) + (activeLayers == 1 ? " LAYER ACTIVE"
                                                                                : " LAYERS ACTIVE"),
                               juce::dontSendNotification);

    refreshReadouts();
}
