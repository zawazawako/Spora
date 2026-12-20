#pragma once

#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora::ui
{
// Pitch 選択用の 5 ノード UI。オクターブと中心を上段、中間音程を下段に並べて配置する。
//
//        -12         0         +12
//         o          *          o
//              -5          +7
//               o           o
//
// APVTS の Choice 項目を半音順に並べて表示し、与えられた領域に合わせてノード径を自動調整する
class PitchIntervalSelector final : public juce::Component
{
public:
    PitchIntervalSelector (juce::AudioProcessorValueTreeState& state,
                           const juce::String& parameterId,
                           const juce::String& caption);

    // エディタのタイマーから呼び、ホストのオートメーションやプリセット読み込みに追従する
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
    float nodeFontHeight = 13.0f;   // ノード径に合わせて resized() で更新する
    int selected = -1;
    int hovered = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchIntervalSelector)
};
} // namespace spora::ui
