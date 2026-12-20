# Unreleased

Fixed:

- After a bypass or mute during which the host stops running Spora, sound from
  before the pause no longer comes back. A Freeze that was on before the pause
  and is still on keeps playing; everything else from before the pause is
  silent, including a Freeze switched off or on during the pause. Settings are
  kept.
- The Release hold time no longer halves or doubles when the host changes the
  sample rate while Release is above 0. Before, it stayed at the length worked
  out for the old rate until Release was moved.

Known limitations:

- In a host that stops running Spora without telling it (for example Waveform),
  a pause shorter than half a second is not noticed, and a Freeze switched off
  during it fades out after the pause, as before.
- In a host that keeps running Spora during a mute (for example a track mute in
  Ableton Live), a Freeze switched on during the mute records what comes in,
  and `RELEASE` at maximum keeps holding.

# Spora 0.1.0 beta

First public beta of Spora: a live granular effect that keeps the last few seconds of what you play and turns them into a pitched, worn cloud of grains.

- Formats: VST3 plugin and Standalone app for Windows 10 / 11 (64-bit).
- Installation and use: see `README.md`.
- The binaries are not code-signed; Windows may ask for confirmation the first time the Standalone app runs.

Known limitations:

- `RELEASE` needs your playing to be about 10 dB louder than the background noise.
- Spora reports a tail that never ends, so some hosts keep processing it while it is silent.
