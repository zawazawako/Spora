#pragma once
#include "StandaloneMidi.h"
#include "UI/LookAndFeel/ElectronicaLookAndFeel.h"

namespace spora
{
// Standalone 版の MIDI Mapping 設定画面。デバイス選択と各パラメータの割り当て一覧を表示する
class MidiMappingPanel final : public juce::Component, private juce::Timer
{
public:
    explicit MidiMappingPanel (StandaloneMidi& m);
    ~MidiMappingPanel() override
    {
        midi.cancelLearn();
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override;
    void resized() override;
private:
    void refreshDevices();
    void update();
    void timerCallback() override;
    struct Row
    {
        juce::Label name, channel, cc;
        juce::ComboBox mode;
        juce::TextButton learn, clear;
    };

    struct RowArea final : juce::Component
    {
        void paint (juce::Graphics& g) override
        {
            for (int i = 0; i < mapping::targetCount; ++i)
            {
                g.setColour (i % 2 == 0 ? electronica::palette().panel : electronica::palette().panelTint);
                g.fillRoundedRectangle (20.0f, static_cast<float> (46 * i), static_cast<float> (getWidth() - 40), 42.0f, 5.0f);
            }
        }
    } rowArea;
    juce::Viewport viewport;
    StandaloneMidi& midi;
    juce::ComboBox device;
    juce::TextButton refresh { "Refresh" };
    juce::Label status;
    juce::TooltipWindow tooltip { this, 700 };
    std::array<Row, mapping::targetCount> rows;
    juce::Array<juce::MidiDeviceInfo> deviceList;
    electronica::ElectronicaLookAndFeel lookAndFeel;
    bool confirming = false;
};
}
