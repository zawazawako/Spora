#pragma once

#include "../Theme/UiColours.h"

namespace spora::ui
{
// Spora 固有のカラーパレット。暖色寄りの淡いグレーと落ち着いたモスグリーンをアクセントに使う
inline electronica::Palette sporaPalette()
{
    electronica::Palette p;
    p.background    = juce::Colour (0xfff1f0ea);
    p.panel         = juce::Colour (0xfff5f4ef);
    p.panelTint     = juce::Colour (0xffeeede7);
    p.border        = juce::Colour (0xffc8c9bf);
    p.borderStrong  = juce::Colour (0xff96978f);

    p.textPrimary   = juce::Colour (0xff252922);
    p.textSecondary = juce::Colour (0xff72776a);
    p.textDisabled  = juce::Colour (0xffa7aa9f);

    p.accent        = juce::Colour (0xff90986b);
    p.accentStrong  = juce::Colour (0xff788158);
    p.accentSoft    = juce::Colour (0xffd8dbc9);

    p.controlTrack  = juce::Colour (0xffd7d8d1);
    p.knobBody      = juce::Colour (0xffeeede8);
    p.valueBox      = juce::Colour (0xffeae9e1);

    // 鍵盤表示は持たないが、共通パレット構造体の項目として定義する
    p.keyWhite      = juce::Colour (0xffefeee8);
    p.keyBlack      = juce::Colour (0xff3c4038);

    p.warning       = juce::Colour (0xffbf9a5e);
    p.danger        = juce::Colour (0xff8a4b42);
    p.dangerSoft    = juce::Colour (0xffe3d2cb);
    return p;
}

// LookAndFeel や共有コンポーネントの生成前に呼び、Spora のパレットを有効にする
inline void installSporaPalette() { electronica::setPalette (sporaPalette()); }

} // namespace spora::ui
