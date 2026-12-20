#include "MidiMappingPanel.h"

namespace spora
{

// デバイス選択欄と全対象分の割り当て行を組み立て、10 Hz の監視タイマーを開始する
MidiMappingPanel::MidiMappingPanel (StandaloneMidi& m) : midi (m)
{
    addAndMakeVisible (device);
    addAndMakeVisible (refresh);
    addAndMakeVisible (status);
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&rowArea, false);
    viewport.setScrollBarsShown (true, false);
    setLookAndFeel (&lookAndFeel);
    status.setColour (juce::Label::textColourId, electronica::palette().textPrimary);
    status.setFont (juce::FontOptions (13.0f));
    device.onChange = [this]
    {
        const auto i = device.getSelectedId() - 2;
        midi.selectDevice (i >= 0 && i < deviceList.size() ? deviceList[i].identifier : juce::String {});
        refreshDevices();
        update();
    };
    refresh.onClick = [this]
    {
        refreshDevices();
        midi.pollDevices();
        update();
    };
    for (int i = 0; i < mapping::targetCount; ++i)
    {
        auto& r = rows[i];
        r.name.setText (mapping::names[i], juce::dontSendNotification);
        if (mapping::isSwitch (i))
        {
            r.mode.addItem ("Hold", 3);
            r.mode.addItem ("Toggle", 4);
        }
        else if (i == mapping::panic)
            r.mode.addItem ("Press", 5);
        else
        {
            r.mode.addItem ("Absolute", 1);
            r.mode.addItem ("Relative", 2);
        }
        for (auto* label : { &r.name, &r.channel, &r.cc })
            label->setColour (juce::Label::textColourId, electronica::palette().textPrimary);
        if (! mapping::isSwitch (i) && i != mapping::panic)
            r.mode.setTooltip ("Absolute: position values from knobs/faders.\n"
                               "Relative: increments from encoders.\n"
                               "Match your controller's mode. A mismatch may cause incorrect operation.");
        r.mode.onChange = [this, i]
        {
            midi.setMode (i, static_cast<mapping::Mode> (rows[i].mode.getSelectedId() - 1));
            update();
        };
        r.learn.setButtonText ("Learn");
        r.clear.setButtonText ("Clear");
        for (auto* c : std::array<juce::Component*, 6> { &r.name, &r.channel, &r.cc, &r.mode, &r.learn, &r.clear })
            rowArea.addAndMakeVisible (c);
        r.learn.onClick = [this, i]
        {
            if (midi.learningTarget() == i)
                midi.cancelLearn();
            else
                midi.learn (i);
            update();
        };
        r.clear.onClick = [this, i]
        {
            midi.clear (i);
            update();
        };
    }
    refreshDevices();
    update();
    setSize (780, 640);
    startTimerHz (10);
}

// パネル背景とタイトル、表の列見出しを描画する
void MidiMappingPanel::paint (juce::Graphics& g)
{
    g.fillAll (electronica::palette().background);
    g.setColour (electronica::palette().textPrimary);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("MIDI Mapping", 20, 12, 340, 28, juce::Justification::centredLeft);
    g.setColour (electronica::palette().textSecondary);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("PARAMETER", 24, 110, 205, 20, juce::Justification::centredLeft);
    g.drawText ("CHANNEL", 232, 110, 75, 20, juce::Justification::centredLeft);
    g.drawText ("CC", 318, 110, 45, 20, juce::Justification::centredLeft);
    g.drawText ("MODE", 380, 110, 170, 20, juce::Justification::centredLeft);
}

// 上部バーとスクロール領域、各パラメータ行を配置する
void MidiMappingPanel::resized()
{
    device.setBounds (20, 49, getWidth() - 135, 28);
    refresh.setBounds (getWidth() - 105, 49, 85, 28);
    status.setBounds (20, 80, getWidth() - 40, 22);
    viewport.setBounds (0, 134, getWidth(), getHeight() - 144);
    rowArea.setSize (getWidth(), 46 * mapping::targetCount);
    for (int i = 0; i < mapping::targetCount; ++i)
    {
        auto& r = rows[i];
        const int y = 4 + i * 46;
        r.name.setBounds (24, y, 205, 32);
        r.channel.setBounds (232, y, 75, 32);
        r.cc.setBounds (318, y, 45, 32);
        r.mode.setBounds (380, y + 2, 170, 28);
        r.learn.setBounds (getWidth() - 205, y + 2, 92, 28);
        r.clear.setBounds (getWidth() - 103, y + 2, 75, 28);
    }
}

// デバイス一覧コンボボックスを最新の接続状態で作り直す
void MidiMappingPanel::refreshDevices()
{
    deviceList = midi.devices();
    device.clear (juce::dontSendNotification);
    device.addItem ("Select port", 1);
    int selected = 1;
    for (int i = 0; i < deviceList.size(); ++i)
    {
        device.addItem (deviceList[i].name, i + 2);
        if (deviceList[i].identifier == midi.selectedDevice())
            selected = i + 2;
    }
    if (selected == 1 && midi.selectedDevice().isNotEmpty())
    {
        device.addItem ("Saved device (disconnected)", deviceList.size() + 2);
        selected = deviceList.size() + 2;
    }
    device.setSelectedId (selected, juce::dontSendNotification);
}

// ステータス表示と各行の割り当て内容・ボタン有効状態を現在の状態に合わせる
void MidiMappingPanel::update()
{
    const auto notice = midi.status();
    status.setText (notice.isEmpty() ? "Enable inputs in Audio/MIDI Settings, then select a port and press Learn." : notice,
                    juce::dontSendNotification);
    for (int i = 0; i < mapping::targetCount; ++i)
    {
        auto& r = rows[i];
        const auto b = midi.binding (i);
        const bool assigned = mapping::valid (b);
        r.channel.setText (assigned ? juce::String (b.channel) : "-", juce::dontSendNotification);
        r.cc.setText (assigned ? (b.note ? "N" + juce::String (b.cc) : juce::String (b.cc)) : "-", juce::dontSendNotification);
        r.mode.setSelectedId (static_cast<int> (b.mode) + 1, juce::dontSendNotification);
        r.mode.setEnabled (midi.selectedDevice().isNotEmpty());

        r.learn.setButtonText (midi.learningTarget() == i ? "Cancel Learn" : "Learn");
        r.learn.setEnabled (midi.isConnected());
        r.clear.setEnabled (assigned);
    }
}

// 表示中に状態を更新し、Learn 候補が来たら確定または上書き確認ダイアログを出す
void MidiMappingPanel::timerCallback()
{
    if (! isShowing())
        return;
    update();
    if (midi.candidate() == 0 || midi.learningTarget() < 0 || confirming)
        return;
    const int other = midi.conflict();
    if (other < 0)
    {
        midi.acceptLearn (false);
        update();
        return;
    }
    confirming = true;
    const auto revision = midi.learnRevision();
    juce::Component::SafePointer<MidiMappingPanel> safe (this);
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Replace MIDI assignment?",
        juce::String (mapping::names[other]) + " already uses this channel and CC. Replace its assignment?",
        "Replace", "Cancel", this, juce::ModalCallbackFunction::create ([safe, revision] (int result)
        {
            if (! safe)
                return;
            safe->confirming = false;
            if (safe->midi.learnRevision() != revision)
                return;
            if (result != 0)
                safe->midi.acceptLearn (true);
            else
                safe->midi.cancelLearn();
            safe->update();
        }));
}

} // namespace spora
