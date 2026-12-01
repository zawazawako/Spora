#pragma once

#include "../Theme/UiMetrics.h"

namespace spora::ui
{
// Spora-specific geometry. Everything resized() positions derives from these,
// so the window can be retuned in one place instead of across the editor
// (ui_ref/SPORA_UI_DESIGN_SPEC.md section 21). Spacing, radii and the generic
// control heights come from electronica::Metrics.
struct SporaLayout
{
    // Unchanged from the previous editor: this pass restyles, it does not
    // resize (direction 0908_1).
    static constexpr int windowWidth  = 920;
    static constexpr int windowHeight = 650;

    // Vertical bands, top to bottom. The middle band takes what is left.
    static constexpr int headerHeight = 130;
    static constexpr int bottomHeight = 172;

    // Header: identity, the two gain rows, the source/mono column, PANIC, then
    // a full-width row for the page switch and the preset controls.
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

    // Easy: three macro knobs and the Pitch + Chance group.
    static constexpr int easyPitchWidth  = 320;
    static constexpr int easyKnobInset   = 0;
    static constexpr int easyKnobUnitHeight = 206;
    static constexpr int easyIntervalWidth = 148;
    static constexpr int easySelectorHeight = 118;  // caption + two node rows
    static constexpr int footnoteHeight  = 15;

    // Advanced: Time and Pitch share the upper row, Texture holds the lower one.
    // Two rows of knobs plus their section titles is what 288px of middle band
    // allows once panel padding is taken out, so Advanced does not nest its
    // groups inside an outer Grain panel the way Easy does.
    static constexpr int advancedRowHeight   = 138;
    static constexpr int advancedTimeWidth   = 550;
    static constexpr int advancedKnobInset   = 0;
    static constexpr int advancedModeButtonWidth = 56;
    static constexpr int advancedDivWidth    = 92;
    static constexpr int advancedIntervalWidth = 132;

    // Bottom band columns.
    static constexpr int freezeWidth = 396;
    static constexpr int blendWidth  = 214;
    static constexpr int levelWidth  = 250;
    static constexpr int freezeButtonHeight = 32;
    static constexpr int easyFreezeButtonWidth = 152;

    // Reserved for the product glyph and particle decoration (direction 0908_2).
    static constexpr int glyphWidth  = 48;
    static constexpr int glyphHeight = 30;
};
} // namespace spora::ui
