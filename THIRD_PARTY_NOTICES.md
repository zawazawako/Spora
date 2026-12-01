# Third-Party Notices

Spora itself is licensed under the GNU Affero General Public License v3.0 (see [LICENSE](LICENSE)).

Spora is built using, links against, or is designed to work with the third-party frameworks, SDKs and technologies listed below. This repository does not include their source code; they are obtained separately (see [BUILDING.md](BUILDING.md)). Their code is, however, linked into the compiled VST3 / Standalone binaries, so these notices apply to any binary distribution of Spora.

---

## JUCE

Spora is built with JUCE, a C++ framework for audio applications and plug-ins. Spora uses the `juce_audio_basics`, `juce_audio_processors`, `juce_audio_utils`, `juce_dsp` and `juce_gui_basics` modules and their dependencies.

- Project: https://github.com/juce-framework/JUCE
- Website: https://juce.com/
- Licence: the JUCE Framework modules are dual-licensed under the GNU Affero General Public License version 3 (AGPLv3) and the commercial JUCE licence. Spora is distributed as open source under the AGPLv3, i.e. under the AGPLv3 option.
- Copyright: JUCE is copyright Raw Material Software Limited and/or its contributors.

---

## VST 3 SDK / VST 3 Technology

Spora can be built as a VST3 audio plug-in.

- Project: https://github.com/steinbergmedia/vst3sdk
- Developer portal: https://steinbergmedia.github.io/vst3_dev_portal/
- Licence: the VST 3 SDK is available under the MIT License.
- Notice: "VST" is a trademark of Steinberg Media Technologies GmbH.

---

## ASIO Technology

The Spora standalone application can use ASIO devices through JUCE audio device support. `JUCE_ASIO` is enabled for the plug-in and standalone targets.

- Website: https://www.steinberg.net/developers/
- Licence: Steinberg ASIO technology is available in open-source form under the GNU General Public License version 3.
- Notice: ASIO is a trademark and software technology of Steinberg Media Technologies GmbH.

---

## Microsoft Visual C++ Runtime

Spora Windows binaries link the Microsoft Visual C++ Runtime statically. The runtime code is part of the VST3 and Standalone binaries, so they import only Windows system DLLs and need no redistributable on the target machine.

- Website: https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist
- Licence: Microsoft Visual C++ Redistributable components are provided by Microsoft under Microsoft's own license terms.
- Notice: Microsoft, Windows, and Visual Studio are trademarks or registered trademarks of Microsoft Corporation.

---

## Shared UI code from Stolon

The files under `Source/UI/Theme`, `Source/UI/LookAndFeel` and `Source/UI/Components` were copied from the sibling product Stolon (VoxChord), which is by the same author and is also distributed under the AGPLv3. They are not third-party code and impose no additional obligation; they are recorded here so the shared origin is traceable.

---

## Other dependencies

No additional third-party DSP libraries, assets, fonts, icons or sample audio files are bundled with Spora. The granular engine, the diffusion stage and the degradation chain are original code in this repository.

If additional libraries, assets, fonts, icons, or sample audio files are added in the future, their licence notices should be added to this file.
