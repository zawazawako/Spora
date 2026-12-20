#pragma once

#include "../Components/ParameterValueLabel.h"

namespace spora::ui
{
// キャプション、水平フェーダー、数値入力欄を縦に積んだ Freeze レベル用コントロール
class SporaFader final : public juce::Component
{
public:
    SporaFader (juce::AudioProcessorValueTreeState& state,
                const juce::String& parameterId,
                const juce::String& caption)
    {
        captionLabel.setText (caption, juce::dontSendNotification);
        captionLabel.setJustificationType (juce::Justification::centred);
        captionLabel.setFont (electronica::type::caption());
        captionLabel.setColour (juce::Label::textColourId, electronica::palette().textSecondary);
        addAndMakeVisible (captionLabel);

        bar.setSliderStyle (juce::Slider::LinearHorizontal);
        bar.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible (bar);

        value.attachTo (state, parameterId, electronica::ValueFormat::decibels);
        addAndMakeVisible (value);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterId, bar);
        electronica::resetToDefaultOnDoubleClick (bar, state, parameterId);
    }

    void refresh() { value.refresh(); }

    juce::Slider& getSlider() noexcept { return bar; }

    void resized() override
    {
        auto area = getLocalBounds();
        captionLabel.setBounds (area.removeFromTop (electronica::Metrics::captionHeight));
        value.setBounds (area.removeFromBottom (electronica::Metrics::valueHeight)
                             .withSizeKeepingCentre (74, electronica::Metrics::valueHeight));
        bar.setBounds (area.reduced (0, 2));
    }

private:
    juce::Label captionLabel;
    juce::Slider bar;
    electronica::ParameterValueLabel value;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SporaFader)
};
} // namespace spora::ui
