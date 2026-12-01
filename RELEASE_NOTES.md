# Spora 0.1.0 beta

First public beta of Spora: a live granular effect that keeps the last few seconds of what you play and turns them into a pitched, worn cloud of grains.

- Formats: VST3 plugin and Standalone app for Windows 10 / 11 (64-bit).
- Installation and use: see `README.md`.
- The binaries are not code-signed; Windows may ask for confirmation the first time the Standalone app runs.

Known limitations:

- `RELEASE` needs your playing to be about 10 dB louder than the background noise.
- Spora reports a tail that never ends, so some hosts keep processing it while it is silent.
