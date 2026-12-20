#pragma once

#include "../Theme/UiMetrics.h"

namespace spora::ui
{
// Spora 固有のレイアウト寸法。共通の余白や高さは electronica::Metrics を使う
struct SporaLayout
{
    static constexpr int windowWidth  = 920;
    static constexpr int windowHeight = 650;

    // 上段・下段の高さ。中段は残りの高さをすべて使う
    static constexpr int headerHeight = 130;
    static constexpr int bottomHeight = 172;

    // ヘッダー内の各列幅と間隔
    static constexpr int identityWidth    = 196;
    static constexpr int gainColumnWidth  = 300;
    static constexpr int sourceColumnWidth = 188;
    static constexpr int panicWidth       = 92;
    static constexpr int headerRowGap     = 8;
    static constexpr int gainCaptionWidth = 62;
    static constexpr int sourceCaptionWidth = 62;
    static constexpr int gainValueWidth   = 74;

    static constexpr int easyButtonWidth     = 72;
    static constexpr int advancedButtonWidth = 98;
    static constexpr int presetActionWidth   = 56;
    static constexpr int presetStatusWidth   = 112;

    // Easy ページの寸法
    static constexpr int easyPitchWidth  = 320;
    static constexpr int easyKnobInset   = 0;
    static constexpr int easyKnobUnitHeight = 206;
    static constexpr int easyIntervalWidth = 148;
    static constexpr int easySelectorHeight = 118;  // キャプション + ノード 2 段
    static constexpr int footnoteHeight  = 15;

    // Advanced ページの寸法。上段に Time と Pitch、下段に Texture を並べる
    static constexpr int advancedRowHeight   = 138;
    static constexpr int advancedTimeWidth   = 550;
    static constexpr int advancedKnobInset   = 0;
    static constexpr int advancedModeButtonWidth = 56;
    static constexpr int advancedDivWidth    = 92;
    static constexpr int advancedIntervalWidth = 132;

    // 下段の列幅と Freeze ボタン寸法
    static constexpr int freezeWidth = 396;
    static constexpr int blendWidth  = 214;
    static constexpr int levelWidth  = 250;
    static constexpr int freezeButtonHeight = 32;
    static constexpr int easyFreezeButtonWidth = 152;

    // 製品マークの寸法
    static constexpr int glyphWidth  = 48;
    static constexpr int glyphHeight = 30;
};
} // namespace spora::ui
