#include "PitchIntervalSelector.h"

#include <algorithm>
#include <array>

namespace spora::ui
{
namespace
{
    // Easy gets the full-size nodes; Advanced hands the component a much
    // shorter, narrower column, so the nodes shrink to fit rather than being
    // clipped or overlapping. Both pages keep the same arrangement and the same
    // one-click behaviour.
    constexpr float maxNodeDiameter = 38.0f;
    constexpr float minNodeDiameter = 22.0f;
    constexpr float rowGap = 8.0f;
}

PitchIntervalSelector::PitchIntervalSelector (juce::AudioProcessorValueTreeState& state,
                                              const juce::String& parameterId,
                                              const juce::String& caption)
    : apvts (state), parameter (parameterId)
{
    captionLabel.setText (caption, juce::dontSendNotification);
    captionLabel.setJustificationType (juce::Justification::centred);
    captionLabel.setFont (electronica::type::caption());
    captionLabel.setColour (juce::Label::textColourId, electronica::palette().textSecondary);
    addAndMakeVisible (captionLabel);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (parameter)))
    {
        const auto& labels = choice->getAllValueStrings();

        for (int i = 0; i < labels.size(); ++i)
            nodes.push_back ({ labels[i], i, labels[i].getIntValue(), {} });

        // Screen order follows pitch, not the parameter's own order.
        std::sort (nodes.begin(), nodes.end(),
                   [] (const Node& a, const Node& b) { return a.semitones < b.semitones; });
    }

    selected = currentChoiceIndex();
}

int PitchIntervalSelector::currentChoiceIndex() const
{
    if (auto* raw = apvts.getRawParameterValue (parameter))
        return juce::roundToInt (raw->load (std::memory_order_relaxed));

    return -1;
}

void PitchIntervalSelector::refresh()
{
    const auto index = currentChoiceIndex();

    if (index == selected)
        return;

    selected = index;
    repaint();
}

void PitchIntervalSelector::resized()
{
    auto area = getLocalBounds();
    captionLabel.setBounds (area.removeFromTop (electronica::Metrics::captionHeight));

    if (nodes.empty())
        return;

    // Bounded by the height of two rows and by three nodes across, so a narrow
    // or short column scales the whole arrangement instead of breaking it.
    const auto rowCount = nodes.size() == 5 ? 2.0f : 1.0f;
    const auto byHeight = (static_cast<float> (area.getHeight()) - rowGap * (rowCount - 1.0f)) / rowCount;
    const auto byWidth = static_cast<float> (area.getWidth()) / 3.0f - 4.0f;
    const auto diameter = juce::jmax (minNodeDiameter,
                                      juce::jmin (maxNodeDiameter, byHeight, byWidth));

    nodeFontHeight = juce::jlimit (10.0f, 13.5f, diameter * 0.36f);

    // The block is centred in whatever room it was given, so the caption, the
    // nodes and a neighbouring knob stay visually balanced on both pages.
    area = area.withSizeKeepingCentre (
        area.getWidth(),
        juce::roundToInt (diameter * rowCount + rowGap * (rowCount - 1.0f)));

    // Five points fall into the staggered arrangement the design asks for: the
    // extremes and the centre above, the two intermediates below. Any other
    // count degrades to a single row rather than guessing.
    if (nodes.size() == 5)
    {
        auto upper = area.removeFromTop (juce::roundToInt (diameter));
        area.removeFromTop (juce::roundToInt (rowGap));
        auto lower = area.removeFromTop (juce::roundToInt (diameter));

        const auto upperStep = static_cast<float> (upper.getWidth()) / 3.0f;
        const std::array<size_t, 3> upperNodes { 0, 2, 4 };

        for (size_t column = 0; column < upperNodes.size(); ++column)
            nodes[upperNodes[column]].bounds =
                juce::Rectangle<float> { diameter, diameter }.withCentre (
                    { static_cast<float> (upper.getX()) + upperStep * (static_cast<float> (column) + 0.5f),
                      static_cast<float> (upper.getCentreY()) });

        const auto lowerStep = static_cast<float> (lower.getWidth()) / 3.0f;
        const std::array<size_t, 2> lowerNodes { 1, 3 };

        for (size_t column = 0; column < lowerNodes.size(); ++column)
            nodes[lowerNodes[column]].bounds =
                juce::Rectangle<float> { diameter, diameter }.withCentre (
                    { static_cast<float> (lower.getX()) + lowerStep * (static_cast<float> (column) + 1.0f),
                      static_cast<float> (lower.getCentreY()) });

        return;
    }

    const auto step = static_cast<float> (area.getWidth()) / static_cast<float> (nodes.size());

    for (size_t i = 0; i < nodes.size(); ++i)
        nodes[i].bounds = juce::Rectangle<float> { diameter, diameter }.withCentre (
            { static_cast<float> (area.getX()) + step * (static_cast<float> (i) + 0.5f), static_cast<float> (area.getCentreY()) });
}

void PitchIntervalSelector::paint (juce::Graphics& g)
{
    const auto& c = electronica::palette();
    const juce::Font font { juce::FontOptions { nodeFontHeight } };

    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const auto& node = nodes[i];

        if (node.bounds.isEmpty())
            continue;

        const auto isSelected = node.choiceIndex == selected;
        const auto isHovered = static_cast<int> (i) == hovered;

        if (isSelected)
        {
            g.setColour (c.accent);
            g.fillEllipse (node.bounds);
            g.setColour (c.accentStrong);
            g.drawEllipse (node.bounds.reduced (0.5f), 1.5f);
        }
        else
        {
            g.setColour (isHovered ? c.panelTint : c.knobBody);
            g.fillEllipse (node.bounds);
            g.setColour (isHovered ? c.borderStrong : c.border);
            g.drawEllipse (node.bounds.reduced (0.5f), electronica::Metrics::borderWidth);
        }

        g.setColour (isSelected ? c.background : c.textPrimary);
        g.setFont (font);
        g.drawText (node.label, node.bounds, juce::Justification::centred, false);
    }
}

int PitchIntervalSelector::nodeAt (juce::Point<float> position) const
{
    for (size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].bounds.contains (position))
            return static_cast<int> (i);

    return -1;
}

void PitchIntervalSelector::mouseDown (const juce::MouseEvent& event)
{
    const auto index = nodeAt (event.position);

    if (index < 0 || nodes[static_cast<size_t> (index)].choiceIndex == selected)
        return;

    auto* target = apvts.getParameter (parameter);

    if (target == nullptr)
        return;

    target->beginChangeGesture();
    target->setValueNotifyingHost (
        target->convertTo0to1 (static_cast<float> (nodes[static_cast<size_t> (index)].choiceIndex)));
    target->endChangeGesture();

    refresh();
}

void PitchIntervalSelector::mouseMove (const juce::MouseEvent& event)
{
    setHovered (nodeAt (event.position));
}

void PitchIntervalSelector::mouseExit (const juce::MouseEvent&)
{
    setHovered (-1);
}

void PitchIntervalSelector::setHovered (int index)
{
    if (index == hovered)
        return;

    hovered = index;
    repaint();
}

} // namespace spora::ui
