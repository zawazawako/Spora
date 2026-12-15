#pragma once

#include <functional>

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
enum class ValueFormat
{
    decibels,
    percent,
    integer
};

// Makes a double-click on the slider return it to the parameter's default value.
// Used by the parameter-bound ParameterKnob and ParameterSlider.
void resetToDefaultOnDoubleClick (juce::Slider& slider,
                                  juce::AudioProcessorValueTreeState& state,
                                  const juce::String& parameterId);

// Editable readout for one APVTS parameter. Owns the formatting, the parsing
// and the gesture, so a product editor never repeats that logic per control.
// Refreshed from the editor timer; skips itself while the user is typing.
class ParameterValueLabel final : public juce::Label
{
public:
    ParameterValueLabel();

    void attachTo (juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId,
                   ValueFormat format);

    // Spora addition (direction 0908_1 A1). A product whose readout unit is not
    // one of the shared formats installs its own pair; while both are set they
    // take precedence over the ValueFormat given to attachTo(). `parse` returns
    // false for text it cannot read, exactly like the built-in formats.
    void setCustomFormat (std::function<juce::String (float)> format,
                          std::function<bool (const juce::String&, float&)> parse);

    // Spora addition (direction 0908_1 A2). Manual mode, for a readout that is
    // not one APVTS parameter - a macro spanning two, for instance. `read`
    // supplies the text and `write` receives an edited value in the format's
    // plain units. The product owns the gesture and any clamping.
    void attachToManual (std::function<juce::String()> read,
                         std::function<void (float)> write);

    void refresh();

private:
    void commit();
    juce::String formatted() const;
    bool parse (const juce::String& text, float& value) const;

    juce::AudioProcessorValueTreeState* apvts = nullptr;
    juce::String parameter;
    ValueFormat valueFormat = ValueFormat::percent;
    bool updating = false;

    // Spora additions A1 / A2. Empty by default, so a product that installs
    // neither behaves exactly as it did before.
    std::function<juce::String (float)> customFormat;
    std::function<bool (const juce::String&, float&)> customParse;
    std::function<juce::String()> manualRead;
    std::function<void (float)> manualWrite;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterValueLabel)
};
} // namespace electronica
