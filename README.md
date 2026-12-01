# Spora

Spora is a granular effect built for live performance. It keeps recording the last few seconds of what you play and turns them into a pitched, worn, slowly changing cloud of grains: the instrument you are playing is the sample. It runs on Windows as a Standalone app or a VST3 plugin.

## Status and requirements

- Public beta, version `0.1.0`.
- Windows 10 or 11, 64-bit.
- Using an audio interface is recommended.

## Install

- **Standalone:** extract the ZIP and run `Spora.exe`. The app is not code-signed, so Windows may show "Windows protected your PC" the first time. Choose **More info**, then **Run anyway**.
- **VST3:** copy the whole `Spora.vst3` folder to `C:\Program Files\Common Files\VST3`, then rescan plugins in your DAW.

Your own presets are saved in `%APPDATA%\Spora\Presets` and stay there if you remove Spora.

## Getting started

### Standalone

- In **Options -> Audio/MIDI Settings**, choose your audio device.
- Choose the input with `SOURCE`. `Auto` follows whichever of inputs 1 and 2 is louder.

### VST3

- Insert Spora as an effect on an audio track: an instrument, a voice, anything you play live.
- In the VST3, `SOURCE` set to `Auto` always listens to input 1.

## Controls

Spora has two pages. `EASY` shows the controls you need on stage; `ADVANCED` shows every control. Switching pages does not change the sound, and the controls that `EASY` hides keep working.

Double-click a knob or slider to reset it.

### On both pages

| Control | What it does |
|---|---|
| EASY / ADVANCED | Switches the page |
| Presets, SAVE, DEL | Five factory presets; save and delete your own |
| INPUT / OUTPUT | Input and output level |
| SOURCE | Which input Spora listens to: Auto, Input 1, Input 2 or Stereo 1+2 |
| MONO | Sums the output to mono |
| PANIC | Clears the buffer, the grains and the Freeze slots at once, and turns Freeze off |
| CLOCK | How often grains are fired, from once every 2 s to every 62.5 ms. While the clock is synced (see `FREE / SYNC`), `EASY` shows `SYNC · MOVE FOR FREE`, and moving `CLOCK` there returns it to free running |
| INTERVAL | Grain pitch: -12, -5, 0, +7 or +12 semitones |
| CHANCE | Gives each grain a random interval from the same set. Right: upward, left: downward; toward either end, any of the five |
| FREEZE 1, GAIN | Holds the last second as a loop you can play over, at its own level. Turning it off fades it out over a second |
| SPREAD | Stereo width of the grains |
| MIX | Balance between your sound and the cloud |
| LEVEL | Input (IN) and output (L, R) meters |

### EASY only

| Control | What it does |
|---|---|
| CLOUD | Moves `BLUR` and `HAZE` together, keeping the difference between them |
| CHARACTER | Moves `AGE` and `FEED` together, keeping the difference between them |
| LAYERS ACTIVE | How many Freeze slots are on, including `FREEZE 2` and `FREEZE 3` |

### ADVANCED only

| Control | What it does |
|---|---|
| FREE / SYNC, BPM, DIV | In `SYNC`, the clock follows a note value (`DIV`) of the host tempo, or of `BPM` when there is no host tempo |
| RAND | Varies the time between grains. Right: jumps to double or half (stays on the grid in `SYNC`). Left: drifts freely |
| BLUR | From separate grains to a continuous cloud |
| HAZE | Smears the cloud: more reversed grains and a soft diffusion |
| AGE | Tape-like wear: hiss, a darker tone, a lower sample rate, saturation, wow and flutter |
| FEED | Sends the cloud back into the buffer, so it wears further with each pass. Limited internally; it cannot run away |
| DECAY | How quickly each grain fades. Fully left: off |
| RELEASE | How long Spora keeps your last phrase after you stop playing. Fully left: off. Fully right: it holds indefinitely |
| FREEZE 2 / 3, GAIN | Two more Freeze slots, each like `FREEZE 1` |

## MIDI mapping (Standalone)

1. Enable the controller in **Options -> Audio/MIDI Settings**. If its keys and knobs use separate ports, enable both.
2. Open **Options -> MIDI Mapping** and select the controller's port.
3. Choose **Absolute** for a normal knob or **Relative** for an endless encoder, press **Learn** beside a control, and move the knob.
4. **Clear** removes an assignment.

Every control can be mapped, as well as `CLOUD`, `CHARACTER` and `PANIC`. Freeze and Mono can be switched by a CC or a note, as Toggle or Hold. With Absolute, a mapped control takes over only once the knob reaches its current value. In the VST3, use your DAW's MIDI mapping.

## Limitations

- `RELEASE` notices that you stopped playing by level, so your playing needs to be about 10 dB louder than the background noise.
- Up to 32 grains sound at once; at extreme settings the cloud stops getting denser.
- Spora tells the host its tail never ends, because Freeze and `RELEASE` can sound indefinitely. Some hosts therefore keep processing it while it is silent.
- This is a beta: expect rough edges.

## Tested environments

| OS | Host | Audio interface | Settings |
|---|---|---|---|
| Windows 10 (64-bit) | Ableton Live 12 (VST3) | Steinberg UR22C (ASIO) | 44.1 kHz, 128 samples |
| Windows 11 (64-bit) | Standalone; Tracktion Waveform (VST3) | Steinberg UR22C (ASIO) | 44.1 kHz, 128 samples |

## License

Spora is released under the GNU Affero General Public License v3.0 and comes with no warranty. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Building from source

See [BUILDING.md](BUILDING.md) in the source repository: https://github.com/zawazawako/Spora
