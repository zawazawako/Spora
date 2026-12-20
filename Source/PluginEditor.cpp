#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Standalone/MidiMapping.h"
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

// CLOCK reads as a period in seconds through the scheduler's existing
// 2.000 s .. 0.0625 s logarithmic mapping. Formula and displayed precision are
// unchanged from the previous editor.
juce::String clockSecondsText (float value)
{
    const double seconds = 2.0 * std::pow (0.0625 / 2.0, (double) value);
    return juce::String (seconds, seconds >= 1.0 ? 2 : 3) + " s";
}

bool parseClockSeconds (const juce::String& text, float& value)
{
    if (! hasDigit (text))
        return false;

    const double seconds = juce::jlimit (0.0625, 2.0, parseNumber (text));
    value = (float) (std::log (seconds / 2.0) / std::log (0.0625 / 2.0));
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

    value = (float) parseNumber (text);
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

    value = (float) (parseNumber (text) / 100.0);
    return true;
}
} // namespace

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

SporaAudioProcessorEditor::~SporaAudioProcessorEditor()
{
    stopTimer();

    // The relays are declared after the knobs and would otherwise be destroyed
    // while their dials still hold a pointer to them.
    cloudMacro.getSlider().removeMouseListener (&cloudDoubleClick);
    characterMacro.getSlider().removeMouseListener (&characterDoubleClick);

    if (cloudGesture)
        endMacroGesture (true);
    if (characterGesture)
        endMacroGesture (false);
    setLookAndFeel (nullptr);
}

//==============================================================================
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

    monoAttachment = std::make_unique<ButtonAttachment> (processorRef.apvts, "monoOut", monoOut);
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

void SporaAudioProcessorEditor::buildGrain()
{
    // Free / Sync is driven through a hidden ComboBox so the pair of buttons
    // stays a plain two-state control while the parameter keeps its choice type.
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

    // Pitch keeps the shipped choice list, order and default (the -5 interval
    // approved on 2026-07-30 is not revisited by the UI work). Both pages select
    // it through the same five direct nodes; Advanced simply has less room, so
    // the nodes come out smaller there.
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

    // Easy switches to Free the moment Clock is touched, rather than on page
    // change (unchanged behaviour).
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

void SporaAudioProcessorEditor::configureFootnote (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (electronica::type::groupTitle());
    label.setColour (juce::Label::textColourId, electronica::palette().textSecondary);
}

void SporaAudioProcessorEditor::installCustomFormats()
{
    clock.getValueLabel().setCustomFormat (clockSecondsText, parseClockSeconds);
    release.getValueLabel().setCustomFormat (secondsText, parseSeconds);

    cloudMacro.getValueLabel().attachToManual (
        [this] { return percentText ((float) cloudMacro.getSlider().getValue()); },
        [this] (float value)
        {
            beginMacroGesture (true);
            cloudMacro.getSlider().setValue (juce::jlimit (0.0f, 1.0f, value), juce::dontSendNotification);
            updateMacroGesture (true);
            endMacroGesture (true);
        });

    characterMacro.getValueLabel().attachToManual (
        [this] { return percentText ((float) characterMacro.getSlider().getValue()); },
        [this] (float value)
        {
            beginMacroGesture (false);
            characterMacro.getSlider().setValue (juce::jlimit (0.0f, 1.0f, value), juce::dontSendNotification);
            updateMacroGesture (false);
            endMacroGesture (false);
        });

    // The manual readouts parse the same way the shared percent format does.
    cloudMacro.getValueLabel().setCustomFormat ({}, parsePercent);
    characterMacro.getValueLabel().setCustomFormat ({}, parsePercent);
}

//==============================================================================
void SporaAudioProcessorEditor::paint (juce::Graphics& g)
{
    // The panels paint themselves; the editor owns the ground and the faint
    // scatter behind it, whose geometry was resolved in resized().
    g.fillAll (electronica::palette().background);
    decoration.paint (g);
}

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
    // Aligned with the Source box rather than its caption.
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

void SporaAudioProcessorEditor::layoutEasyGrain (juce::Rectangle<int> area)
{
    auto pitchArea = area.removeFromRight (Layout::easyPitchWidth);
    area.removeFromRight (Metrics::panelGap);
    pitchChancePanel.setBounds (pitchArea);

    auto inner = pitchChancePanel.contentArea();
    auto intervalColumn = inner.removeFromLeft (Layout::easyIntervalWidth);
    inner.removeFromLeft (Metrics::panelGap);

    // A hairline keeps the two controls reading as one process rather than as
    // unrelated cards (design spec section 13.2).
    pitchChanceDivider.setBounds (inner.removeFromLeft (1)
                                      .withSizeKeepingCentre (1, inner.getHeight() - Metrics::panelGap * 2));
    inner.removeFromLeft (Metrics::panelGap);

    // Top-aligned so the Interval caption sits on the same line as Chance's.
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

        // Caption, dial, readout and the macro's explanation are one block: the
        // column is taller than the knob needs, and centring the block keeps the
        // readout and its explanation under the dial rather than pinned to the
        // panel floor.
        const auto unitHeight = juce::jmin (column.getHeight() - Layout::footnoteHeight,
                                            Layout::easyKnobUnitHeight);
        auto unit = column.withSizeKeepingCentre (column.getWidth(),
                                                  unitHeight + Layout::footnoteHeight);
        knobs[i]->setBounds (unit.removeFromTop (unitHeight));
        knobs[i]->setKnobInset (Layout::easyKnobInset);
        footnotes[i]->setBounds (unit);
    }
}

void SporaAudioProcessorEditor::layoutAdvancedTime (juce::Rectangle<int> area)
{
    // The mode pair and the Div box sit on the caption/control grid the knobs
    // use, so their text lines up with CLOCK / BPM / RAND.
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

void SporaAudioProcessorEditor::layoutAdvancedPitch (juce::Rectangle<int> area)
{
    // The selector fills the column: it sizes its own nodes to the room it gets.
    pitchSelector.setBounds (area.removeFromLeft (Layout::advancedIntervalWidth));
    area.removeFromLeft (Metrics::panelGap);
    chance.setBounds (area.removeFromLeft (juce::jmin (area.getWidth(), 140)));
    chance.setKnobInset (Layout::advancedKnobInset);
}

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

void SporaAudioProcessorEditor::layoutBlend (juce::Rectangle<int> area)
{
    const auto columnWidth = (area.getWidth() - Metrics::panelGap) / 2;
    spread.setBounds (area.removeFromLeft (columnWidth));
    area.removeFromLeft (Metrics::panelGap);
    mix.setBounds (area.removeFromLeft (columnWidth));
}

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

//==============================================================================
float SporaAudioProcessorEditor::rawValue (const char* id) const
{
    if (auto* value = processorRef.apvts.getRawParameterValue (id))
        return value->load (std::memory_order_relaxed);

    return 0.0f;
}

void SporaAudioProcessorEditor::setAdvancedPage (bool shouldShowAdvanced)
{
    advancedPage = shouldShowAdvanced;
    easyButton.setToggleState (! advancedPage, juce::dontSendNotification);
    advancedButton.setToggleState (advancedPage, juce::dontSendNotification);
    updatePageVisibility();
    resized();
    repaint();
}

void SporaAudioProcessorEditor::updatePageVisibility()
{
    // Clock, the pitch selector and Chance appear on both pages, so they move
    // between the panel that owns them rather than being duplicated.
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
    const float currentMacro = (float) (cloud ? cloudMacro.getSlider().getValue()
                                              : characterMacro.getSlider().getValue());

    if (auto* parameter = processorRef.apvts.getParameter (idA))
        parameter->setValueNotifyingHost (spora::macroParameterValue (startA, startMacro, currentMacro));
    if (auto* parameter = processorRef.apvts.getParameter (idB))
        parameter->setValueNotifyingHost (spora::macroParameterValue (startB, startMacro, currentMacro));
}

void SporaAudioProcessorEditor::endMacroGesture (bool cloud)
{
    const char* idA = cloud ? "blur" : "age";
    const char* idB = cloud ? "haze" : "feed";

    if (auto* parameter = processorRef.apvts.getParameter (idA)) parameter->endChangeGesture();
    if (auto* parameter = processorRef.apvts.getParameter (idB)) parameter->endChangeGesture();

    (cloud ? cloudGesture : characterGesture) = false;
}

void SporaAudioProcessorEditor::setMacroDefaults (bool cloud)
{
    const char* idA = cloud ? "blur" : "age";
    const char* idB = cloud ? "haze" : "feed";
    const float valueA = cloud ? 0.4f : 0.25f;
    const float valueB = cloud ? 0.3f : 0.0f;

    for (const auto& target : { std::pair<const char*, float> { idA, valueA },
                                std::pair<const char*, float> { idB, valueB } })
    {
        if (auto* parameter = processorRef.apvts.getParameter (target.first))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (target.second);
            parameter->endChangeGesture();
        }
    }

    (cloud ? cloudMacro : characterMacro).getSlider().setValue (0.5 * (valueA + valueB),
                                                                juce::dontSendNotification);
}

//==============================================================================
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

        presetBox.addItem (entry.name, (int) i + 1);

        if (entry.name.equalsIgnoreCase (selectName))
            selectedId = (int) i + 1;
    }

    if (selectedId > 0)
        presetBox.setSelectedId (selectedId, juce::dontSendNotification);
    else if (selectName.isNotEmpty())
        presetBox.setText (selectName, juce::dontSendNotification);
    else
        presetBox.setSelectedId (0, juce::dontSendNotification);

    deletePresetButton.setEnabled (selectedId > 0
        && ! presetEntries[(size_t) selectedId - 1].factory);
    rebuildingPresetList = false;
}

void SporaAudioProcessorEditor::loadSelectedPreset()
{
    const int index = presetBox.getSelectedId() - 1;
    if (! juce::isPositiveAndBelow (index, (int) presetEntries.size()))
        return;

    const auto status = processorRef.presetManager.loadPreset (presetEntries[(size_t) index]);
    deletePresetButton.setEnabled (! presetEntries[(size_t) index].factory);
    setPresetStatus (status.wasOk() ? "LOADED" : status.getErrorMessage(), status.failed());
}

void SporaAudioProcessorEditor::saveTypedPreset()
{
    const auto name = presetBox.getText().trim();
    const auto status = processorRef.presetManager.saveUserPreset (name);

    if (status.wasOk())
        refreshPresetList (name);

    setPresetStatus (status.wasOk() ? "SAVED" : status.getErrorMessage(), status.failed());
}

void SporaAudioProcessorEditor::deleteSelectedPreset()
{
    const int index = presetBox.getSelectedId() - 1;
    if (! juce::isPositiveAndBelow (index, (int) presetEntries.size()))
        return;

    const auto status = processorRef.presetManager.deleteUserPreset (presetEntries[(size_t) index]);

    if (status.wasOk())
        refreshPresetList();

    setPresetStatus (status.wasOk() ? "DELETED" : status.getErrorMessage(), status.failed());
}

void SporaAudioProcessorEditor::setPresetStatus (const juce::String& text, bool error)
{
    const auto& c = electronica::palette();
    presetStatus.setColour (juce::Label::textColourId, error ? c.danger : c.accentStrong);
    presetStatus.setText (text.toUpperCase(), juce::dontSendNotification);
}

//==============================================================================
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
