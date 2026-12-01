#pragma once

#include "../Theme/UiColours.h"

namespace spora::ui
{
// Spora's identity inside the shared Electronica design system: a warm pale-gray
// ground and a muted moss accent, where Stolon is cool blue-gray and teal
// (ui_ref/SPORA_UI_DESIGN_SPEC.md section 4). The accent must read as "gray
// containing green", never as a bright yellow-green.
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

    // Spora has no keyboard display; the fields exist for the shared struct.
    p.keyWhite      = juce::Colour (0xffefeee8);
    p.keyBlack      = juce::Colour (0xff3c4038);

    p.warning       = juce::Colour (0xffbf9a5e);
    p.danger        = juce::Colour (0xff8a4b42);
    p.dangerSoft    = juce::Colour (0xffe3d2cb);
    return p;
}

// Idempotent. Must run before any LookAndFeel or shared component is built:
// both read palette() in their constructors. Called from createEditor() and
// from the standalone app's initialise().
inline void installSporaPalette() { electronica::setPalette (sporaPalette()); }

} // namespace spora::ui
