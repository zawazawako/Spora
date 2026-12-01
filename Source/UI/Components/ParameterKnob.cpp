#include "ParameterKnob.h"

namespace electronica
{
void ParameterKnob::buildCaptionAndDial (const juce::String& caption)
{
    const auto& c = palette();

    captionLabel.setText (caption, juce::dontSendNotification);
    captionLabel.setJustificationType (juce::Justification::centred);
    captionLabel.setFont (type::caption());
    captionLabel.setColour (juce::Label::textColourId, c.textSecondary);
    addAndMakeVisible (captionLabel);

    dial.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    dial.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible (dial);
}

ParameterKnob::ParameterKnob (const juce::String& caption, juce::Range<double> range, double initialValue)
{
    buildCaptionAndDial (caption);

    dial.setRange (range.getStart(), range.getEnd(), 0.001);
    dial.setValue (initialValue, juce::dontSendNotification);
    addAndMakeVisible (value);
}

ParameterKnob::ParameterKnob (juce::AudioProcessorValueTreeState& state,
                              const juce::String& parameterId,
                              const juce::String& caption,
                              ValueFormat format)
{
    buildCaptionAndDial (caption);

    value.attachTo (state, parameterId, format);
    addAndMakeVisible (value);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterId, dial);

    if (auto* parameter = state.getParameter (parameterId))
        dial.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
}

void ParameterKnob::setKnobInset (int inset)
{
    knobInset = juce::jmax (0, inset);
    resized();
}

void ParameterKnob::resized()
{
    auto area = getLocalBounds();
    captionLabel.setBounds (area.removeFromTop (Metrics::captionHeight));
    value.setBounds (area.removeFromBottom (Metrics::valueHeight).withSizeKeepingCentre (74, Metrics::valueHeight));

    area = area.reduced (0, 4);
    const auto size = juce::jmax (24, juce::jmin (area.getWidth(), area.getHeight()) - knobInset * 2);
    dial.setBounds (area.withSizeKeepingCentre (size, size));
}

} // namespace electronica
