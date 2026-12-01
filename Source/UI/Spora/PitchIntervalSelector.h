#pragma once

#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora::ui
{
// Easy-mode pitch: five discrete musical points instead of a dropdown, laid out
// staggered so the octaves and the centre read as one row and the intermediate
// intervals as another (design spec sections 11, 26 and 27).
//
//        -12         0         +12
//         o          *          o
//              -5          +7
//               o           o
//
// It owns no state of its own: the nodes are the choices of the bound APVTS
// choice parameter, ordered by the semitone value their labels spell, so the
// component keeps working if that list is ever reordered.
//
// The nodes size themselves to the bounds they are given, so the same component
// serves Easy's roomy column and Advanced's short, narrow one.
class PitchIntervalSelector final : public juce::Component
{
public:
    PitchIntervalSelector (juce::AudioProcessorValueTreeState& state,
                           const juce::String& parameterId,
                           const juce::String& caption);

    // Called from the editor timer: follows host automation and preset recall.
    void refresh();

    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    struct Node
    {
        juce::String label;
        int choiceIndex = 0;
        int semitones = 0;
        juce::Rectangle<float> bounds;
    };

    int currentChoiceIndex() const;
    int nodeAt (juce::Point<float>) const;
    void setHovered (int index);

    juce::AudioProcessorValueTreeState& apvts;
    juce::String parameter;
    juce::Label captionLabel;
    std::vector<Node> nodes;
    float nodeFontHeight = 13.0f;   // follows the node size, see resized()
    int selected = -1;
    int hovered = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchIntervalSelector)
};
} // namespace spora::ui
