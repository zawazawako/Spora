# Building Spora

Spora is a JUCE / C++ / CMake project for Windows x64. It builds a VST3 plugin and a Standalone app.

## Dependencies

Clone JUCE next to the project folder:

```text
C:\dev\VST_Dev\Spora   # this repository
C:\dev\VST_Dev\JUCE    # framework (JUCE 8)
```

Its licence, and those of the other technologies in the binaries, are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Build

Use Visual Studio 2022 or newer:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
cmake --build build --config Debug
```

Without `-G`, CMake uses the newest Visual Studio installed.

Outputs (in `build/Spora_artefacts/<Config>/`):

- `VST3/Spora.vst3`
- `Standalone/Spora.exe`

Notes:

- The MSVC runtime is linked statically, so the binaries need no Visual C++ Redistributable.
- JUCE writes the Windows file information (company name, version) into `build/Spora_artefacts/JuceLibraryCode/Spora_resources.rc` once and does not regenerate it. After changing the version or `COMPANY_NAME`, delete that file before building; `scripts/package-beta.ps1` refuses binaries whose information does not match.
- Debug and Release builds both identify as `Spora` with the same plugin ID, so a host cannot tell them apart. Install only one of them. (A separate `Spora_dbg` name is not possible: JUCE 8 does not accept a generator expression in `PRODUCT_NAME`.)
- The UI files under `Source/UI/Theme`, `Source/UI/LookAndFeel` and `Source/UI/Components` are copied from Stolon (VoxChord). The two repositories do not depend on each other at build time.

## Tests

The tests are console apps built alongside the plugin. Each prints `N check(s) failed` and returns the number of failures.

```powershell
.\build\SporaSelfTest_artefacts\Release\SporaSelfTest.exe
.\build\SporaValidationTest_artefacts\Release\SporaValidationTest.exe
.\build\SporaProcessorTest_artefacts\Release\SporaProcessorTest.exe
.\build\SporaMidiMappingTest_artefacts\Release\SporaMidiMappingTest.exe
```

- `SporaSelfTest` drives the engine offline: pass-through, gains, pitch accuracy, sample rates and block sizes, Release, Decay and Freeze scenarios, Feed stability and CPU load.
- `SporaValidationTest` checks the engine for heap allocations in the audio callback, prepare/reset/Panic lifecycles across 28 sample-rate and block-size pairs, MIDI boundaries, per-block CPU distributions and a long fixed-seed automation fuzz (`--endurance-seconds <s>` sets its length).
- `SporaProcessorTest` drives the real processor without its editor: state save and restore, bus layouts, input routing, lifecycle, allocations, and the Standalone MIDI mapping.
- `SporaMidiMappingTest` covers the MIDI mapping core.

The CPU checks in `SporaSelfTest` and `SporaValidationTest` are only meaningful on an otherwise idle machine, and in a Release build. On a CPU with performance and efficiency cores, Windows may run a console test on the efficiency cores, which roughly triples the figures. To compare with the budget, pin the test to the performance cores; on an i7-1355U these are logical processors 0-3:

```powershell
$p = Start-Process .\build\SporaValidationTest_artefacts\Release\SporaValidationTest.exe -NoNewWindow -PassThru
$p.ProcessorAffinity = 0xF
$p.WaitForExit()
```

Before a release, the VST3 is also checked with pluginval (strictness 10) and the Steinberg VST3 SDK validator.

## Packaging

```powershell
.\scripts\package-beta.ps1                      # test hand-off
.\scripts\package-beta.ps1 -Stage beta -Force   # beta
```

The script checks that the Release binaries carry the expected product name and version, stages them with the documents under `release/v<version>/`, and writes one ZIP per format and `SHA256SUMS.txt`.

## Documents

| File | Contents |
|---|---|
| `README.md` | What users need to install and play Spora. |
| `TESTLOG.md` | Changes, test results and user checks per change. |
| `docs/MIDI-MAPPING.md` | The Standalone MIDI mapping in detail. |

The planning documents and the implementation instructions that `TESTLOG.md` and the source comments refer to (`PLAN.md`, `directions/`) are internal and not published.
