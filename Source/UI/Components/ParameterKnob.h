#pragma once

#include "ParameterValueLabel.h"

namespace electronica
{
// Caption, rotary dial and editable readout as one unit, bound to an APVTS
// parameter. Size hierarchy is expressed by the bounds the parent gives it plus
// an optional inset, so a supporting control can read as smaller without any
// change to its drawing code (design spec section 8.1).
class ParameterKnob final : public juce::Component
{
public:
    ParameterKnob (juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId,
                   const juce::String& caption,
                   ValueFormat format);

    // Spora addition (direction 0908_1 A3). Unbound knob: no attachment, no
    // double-click default, for a macro that drives several parameters instead
    // of being one. The product connects the dial's own callbacks and gives the
    // readout its behaviour through getValueLabel().
    ParameterKnob (const juce::String& caption, juce::Range<double> range, double initialValue);

    void setKnobInset (int inset);
    void refresh() { value.refresh(); }

    juce::Slider& getSlider() noexcept { return dial; }

    // Spora addition (direction 0908_1 A4). Lets a product install a custom or
    // manual readout format on a knob it did not have to reimplement.
    ParameterValueLabel& getValueLabel() noexcept { return value; }

    void resized() override;

private:
    // Caption and dial are identical in both constructors; only the binding
    // differs (Spora addition A3).
    void buildCaptionAndDial (const juce::String& caption);

    juce::Label captionLabel;
    juce::Slider dial;
    ParameterValueLabel value;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    int knobInset = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterKnob)
};
} // namespace electronica
