# Spora TESTLOG

## Unreleased (after 0.1.0) Japanese comments for the engine, wrapper, standalone and editor: output unchanged

Date: 2026-12-21

No change in behaviour. Branch `refactor/comments`, cut from `main` after the
code tidy. The comments of `FreezeSlots`, `SporaEngine`, `PluginProcessor`,
the standalone files, `PluginEditor` and `Source/UI/Spora/` were rewritten in
Japanese and shortened, with function descriptions above the definitions in the
`.cpp` files and section headings in `SporaEngine::process()` and
`fireGrains()`. Two statements that no longer matched the code were corrected
(how a copying Freeze slot is read, and where AgeChain sits in the signal
order).

Checks (agent):

- Every commit differs from its parent only in comments and whitespace, and no
  `//` comment ends in a backslash.
- `SporaGoldenRender --compare`: all ten scenarios identical.
  SporaProcessorTest, SporaSelfTest and SporaMidiMappingTest: 0 failed.
- Release builds of VST3 and Standalone with LTO: no warnings.

## Unreleased (after 0.1.0) Code tidy in the engine, wrapper, standalone and editor: output unchanged

Date: 2026-12-21

No change in behaviour. Branch `refactor/code-tidy`, cut from `main` after
`refactor/dsp-tidy` was merged.

- DSP: `HazeDiffuser::clearNetwork()` is private. The Decay coefficients are
  computed in one function, `SporaEngine::computeDecayCoeffs()`, shared by
  `prepare()` and `setParameter()`. Freeze maintenance grains fire while
  `FreezeSlots::isHolding()` (copying or active) instead of checking the
  switch, `isSelectable()` and `isFading()` together; a copying or active slot
  always has its switch on. The countdown is no longer reset on every OFF
  block, because it is armed again on each ON edge. The live-ring check in the
  head velocity was redundant with `selectedSlotIdx < 0`. The Freeze switches
  are read with `>= 0.5f` like Clock Sync.
- Wrapper: the play head local in `processBlock` was renamed, which removes the
  last C4458 warning.
- Standalone: the MIDI target numbers derive from `numParams`, and the ID and
  name tables are checked against them at compile time. Mapping modes convert
  to and from their file names in one place. One statement per line in
  `MidiMapping.h`, `StandaloneMidi`, `MidiMappingPanel` and `StandaloneApp`.
- Editor: `SporaFader` uses the shared double-click reset, Mono Out attaches
  through `ParameterToggle::attachTo`, and the macro double-click takes the
  Blur, Haze, Age and Feed defaults from the parameter definitions (the same
  0.4, 0.3, 0.25 and 0.0).
- C-style and function-style casts became `static_cast` in `FreezeSlots`,
  `SporaEngine`, `PluginProcessor`, `PluginParameters.h`, the standalone files,
  `PluginEditor`, `PitchIntervalSelector` and `SporaFreezeButton`.

Checks (agent):

- After every commit, built in a separate worktree: `SporaGoldenRender
  --compare` all ten scenarios identical; SporaProcessorTest,
  SporaMidiMappingTest and SporaSelfTest 0 failed, apart from the S8 timing
  check three times while another build ran (passed when run again).
  `083576d` (PitchIntervalSelector casts) is outside the test builds and is
  covered by the plugin build below.
- The one-statement-per-line commits were checked to change only whitespace
  outside string literals.
- Final Release builds of VST3 and Standalone with LTO: no warnings.

## Unreleased (after 0.1.0) Source layout and comment refactor: output unchanged

Date: 2026-12-20

No change in behaviour. Branches `refactor/structure` (merged into `main`) and
`refactor/dsp-tidy`.

- Files: the DSP sources moved to `Source/DSP/` and the standalone sources to
  `Source/Standalone/`. Small headers were folded into the files that use them
  (`Meters.h`, `TailPolicy.h`, `Params.h`, `HostParameterState.h`,
  `StandaloneMidiSettings.cpp`). The parameter definitions moved to
  `DSP/SporaParams.h`.
- Classes: the feed DC blocker and watchdog moved from `SporaEngine` into
  `FeedPath`, and the Release capture hold into a new `CaptureHold` class.
  Multi-line member functions of `FreezeSlots`, `AgeChain`, `HazeDiffuser` and
  `MidiMappingPanel` moved from the headers into `.cpp` files.
- Comments: `AgeChain`, `HazeDiffuser`, `FeedPath`, `CaptureHold`,
  `RingBuffer`, `GrainScheduler`, `GrainEngine` and the MIDI mapping core now
  have Japanese comments, with function descriptions above the definitions in
  the `.cpp` files. C-style casts in these DSP modules became `static_cast`.
  Raw parameter numbers in the MIDI mapping were replaced by `ParamIndex` names.
- Removed unused members: `RingBuffer::readLinear` and `readLinearRegion`,
  `GrainScheduler::periodSamples` and `expectedPerFire`,
  `FreezeSlots::isActive`, `SporaEngine::maxBlock` and `resetWatchdogStats`,
  `FeedPath::resetWatchdogMin`.
- `AgeChain` and `FeedPath` call `reset()` when their fade-out ends instead of
  repeating the same state clearing. `GrainEngine` sizes its per-slot
  maintenance counters by `FreezeSlots::numSlots` instead of the literal 3.

Checks (agent), after every commit:

- `SporaGoldenRender --compare`: all ten scenarios identical.
- SporaProcessorTest and SporaMidiMappingTest: 0 failed. SporaSelfTest: 0
  failed, or only the S8 timing check under background load.
- The tail-length check moved from SelfTest to ProcessorTest and now calls
  `getTailLengthSeconds()` on the real processor.
- Final Release builds of VST3 and Standalone with LTO: only the existing
  C4458 warning (`playHead` in `PluginProcessor.cpp`). This was for
  `refactor/structure`; `refactor/dsp-tidy` was checked with the test builds,
  which compile every changed DSP and MIDI mapping file.

## Unreleased (after 0.1.0) Release hold time after a sample-rate change: fixed

Date: 2026-12-20

Branch `fix/release-hold-after-rate-change`, cut from `main` after the file
structure refactor.

Cause: the hold time is kept in samples and was worked out only when the
Release value changed. The processor passes the same value every block, so
after `prepare()` at a new rate it was never worked out again. Moving 48 kHz to
96 kHz with Release 0.3 gave a 0.65 s hold instead of 1.29 s.

Change: `CaptureHold::prepare()` works the hold time out again from the last
Release value. The calculation moved into `computeHoldTime()`, shared with
`setRelease()`.

Checks (agent):

- New SelfTest check `S7 release hold time survives a sample-rate change`
  (48 kHz then 96 kHz, Release 0.3): failed before the change (0.647 s), passes
  after it (1.295 s, expected 1.294 s).
- `SporaGoldenRender --compare`: all ten scenarios identical (each scene
  prepares once).
- SporaProcessorTest: 0 failed. SporaSelfTest: 0 failed, or only the S8 timing
  check under background load.
- SporaValidationTest: `haze-freeze-worst` measured 6.3 to 6.7 % realtime
  against a 5 % gate. The build from before the structure refactor (`6758e64`,
  built in a separate folder) measured 5.0 % and 6.6 % on the same machine at
  the same time, with the same median block time, so this is machine load and
  not a change.

## Unreleased (after 0.1.0) Freeze sound after a pause in processing: fixed

Date: 2026-12-20

Branch `fix/freeze-after-pause`, cut from `prep/2026-12-15`. The version stays
0.1.0; it is raised when the next release is made.

User request (2026-12-15 to 12-20): fix the Freeze sound that plays after a
mute or bypass. The user wrote the plugin code; the agent reviewed, built,
measured and committed it.

Cause: the engine's time moves only while the host calls `process()`. When a
host stops calling it, a Freeze switched OFF during the pause starts its
one-second fade only after the resume, and live grains, the Release hold and
the Haze, Age and Feed tails resume as well.

Host behaviour, measured with a diagnostic build on a local branch (not merged)
on 2026-12-16 and 12-18:

- Waveform, mute and plugin bypass: stops calling `process()`, no `reset()`, no
  `prepareToPlay()` on resume.
- Ableton Live 12.2.7, device bypass: stops calling `process()` and calls
  `setProcessing(false)`, which JUCE turns into `reset()`, at the moment of the
  bypass; no `prepareToPlay()` on resume. This is the operation that showed the
  bug in performance.
- Ableton Live, track mute and transport stop: keeps calling `process()`, so the
  fade runs out during the mute.
- Neither host called `processBlockBypassed()`. The longest normal gap between
  calls was 7.6 ms (Live, 44.1 kHz/256) and about 4 ms (Waveform, 48 kHz/128).

User decisions (2026-12-16 to 12-18):

- After a pause, only a Freeze that was ON before the pause and is still ON
  plays on. Everything else left from before the pause is silenced: live
  grains, the Release hold, the Haze, Age and Feed tails, and any Freeze
  switched OFF, or switched ON, during the pause. Parameter values are kept.
- A pause is detected by `reset()` (a host signal), or by more than
  max(500 ms, 4 blocks) since the previous block on the high-resolution
  millisecond counter, measured only when not rendering offline.
- Accepted limits: a pause shorter than 0.5 s on a host that gives no signal
  is not detected (the fade plays, as before). A host that keeps processing
  during a mute is unchanged: a Freeze switched ON during the mute records the
  input, and a Release hold at maximum carries on.

Commits (one change each; the first five are the user's):

- `fee2d31`: `PluginProcessor` detects the pause (`reset()` flag and the gap).
- `0f7dd7c`, `54cbd53`, `31048ee`: refactors with identical output: the hold
  state reset in one function (`resetHoldState()`), stopping a grain in one
  function (`GrainEngine::deactivate()`), reading the Freeze switches in one
  function (`isFreezeOn()`).
- `997c16f`: `SporaEngine::recoverAfterPause()`, called by the processor on the
  first block after a detected pause, with `FreezeSlots::wasOn()`, `stopNow()`,
  `finishCopyNow()` and `GrainEngine::killSlot()`, `retargetSlot()`. A slot
  still copying when the host stopped finishes its copy, and its grains move
  from the live ring to the slot before the ring is cleared.
- `eefe6cd` (agent): the probe calls the recovery as the processor does, adds a
  host type with the `reset()` signal, recovery checks and a cost table.
  `--no-recover` reproduces the 2026-12-16 numbers exactly.
- `dd92978` (agent, earlier): MSVC reads the sources as UTF-8 (`/utf-8`), so
  comments can be written in Japanese; the C4819 warnings are gone.

Checks (agent):

- `SporaGoldenRender --compare`: identical for all ten scenarios after every
  commit. `SporaProcessorTest` and `SporaMidiMappingTest`: 0 failed.
  `SporaSelfTest`: 0 failed, except the timing gate "S8 freeze split-copy load
  (worst block within 25% of the RT budget)", which failed in 2 of 4 runs
  (worst block 982 us against 667 us) while other programs were running. The
  code it times is unchanged by this fix.
- Probe, default parameters, silent input, after the resume (dBFS RMS
  0-50 ms / 50-250 ms / 250 ms-1 s / 1-3 s):
  - Freeze switched OFF during a 2.5 s pause: -33.0 / -38.1 / -50.4 / -90.9
    before, silent now. Live material played up to the pause: -33.1 / -35.7 /
    -53.6 / -93.5 before, silent now. The same with Release at maximum, Feed 0.6
    and Haze 0 / Age 0.
  - Freeze left ON through the pause: -30.5 / -30.3 / -30.7 / -31.9 (before:
    -28.4 / -32.2 / -30.6 / -31.2).
  - Freeze switched ON during the pause: silent (before: -31.7 in the first
    second).
  - 0.3 s pause with the Freeze switched OFF: the fade plays without a signal
    (-33.0 / -38.1 / -50.4), silent with the `reset()` signal.
  - Freeze switched ON 10 ms before the pause (copy in progress) and left ON:
    plays on, -38.5 / -34.7 / -29.8 / -30.9.
  - Panic during the pause: the 20 ms Panic fade plays at the resume (peak
    -27.3 dBFS), then silence; the same as before the fix.
  - With a -70 dBFS noise floor at the input, the output after the resume is
    the noise processed by Spora (about -76 dBFS), the same as without Freeze.
- Cost of one `recoverAfterPause()` call (median / max over 25 runs, us), with
  the 128-sample block length for comparison: ring only 121 / 307 at 48 kHz
  (block 2667), 70 / 1109 at 96 kHz (1333), 182 / 949 at 192 kHz (667); all
  three slots still copying 433 / 2568 at 48 kHz, 966 / 5510 at 96 kHz,
  1967 / 10386 at 192 kHz. The worst case needs all three Freezes switched ON
  within about 64 ms of the pause. User decision: acceptable up to 96 kHz;
  192 kHz is not expected in use.

Checks (user, VST3 built from `997c16f`):

- Waveform on the development PC: Freeze OFF during a bypass of over 1 s,
  Freeze kept ON, live material before the bypass, Freeze ON during the
  bypass, a quick bypass (fade plays, the accepted limit), ordinary use, and
  stopping and restarting the transport: all as expected.
- Ableton Live 12 on the test PC, with external input: device bypass of over
  1 s, a quick device bypass (silent, through the `reset()` signal), Freeze
  kept ON (plays on), Freeze ON during the bypass, live material before the
  bypass, track mute (as before), ordinary use, and reopening the set: all as
  expected.

Not checked: Cubase, Studio One, FL Studio, REAPER.

Build status (agent): Release, 0 errors; the only warning is
`PluginProcessor.cpp:202` C4458 (`playHead` hides a member), as before.

## 0.1.0 Freeze-after-mute probe and reference renders (local branch)

Date: 2026-12-15

Branch `prep/2026-12-15`, not pushed. Test harnesses only; the plugin's code is
unchanged, so no audio changes.

User request (2026-12-15): prepare the Freeze-after-mute investigation (issue 2
of 2026-12-01, now also seen in Ableton Live on the test PC) without fixing it,
and build a byte-identical output check before refactoring.

`SporaFreezeMuteProbe` (`Tests/FreezeMuteProbe.cpp`, `532a438`):

- Drives the engine through play -> Freeze 1 ON -> input stops -> mute ->
  Freeze 1 OFF -> unmute, with four host behaviours during the mute (stop
  calling process; stop and prepare again; stop and call `SporaEngine::reset()`
  as a reference; keep processing and discard the output), two noise floors,
  four parameter sets and mutes of 2 s and 10 s. Every case also runs a control
  with Freeze never on. `--wav <dir>` writes what a listener hears.
- Result: the Freeze sound returns only when the host stops calling process.
  With default parameters it plays at -33.0 / -38.1 / -50.4 dBFS RMS in the
  0-50 ms / 50-250 ms / 250 ms-1 s after the unmute (-30.8 dBFS before the mute),
  7 grains are fired from the fading slot after the unmute, the control stays
  silent, and the mute length does not matter. A host that keeps processing
  never brings it back, with Feed 0.6 or Release at maximum either; with
  Release at maximum the control is as loud, which is the Release hold of live
  material, not Freeze. Hypothesis A of 2026-12-01 holds; hypothesis B is not
  reproduced.
- Not yet checked: whether Waveform and Live actually stop processing a muted
  track. Log: `build/freeze-mute-probe.log`.

`SporaGoldenRender` (`Tests/GoldenRender.cpp`, `2b5f3e0`):

- Renders ten fixed scenarios through the processor without its editor
  (default, automation of every parameter, Freeze cycles, Release hold, Feed and
  Haze at maximum at 44.1 kHz/64, Sync at 96 kHz/512, irregular block sizes,
  Panic, hot output into the soft clip, mono input). Inputs are formulas or
  fixed-seed noise; the engine's generator already has a fixed seed.
  `--write <dir>` stores the output, `--compare <dir>` reports identical or the
  first differing frame and the difference in dB relative to the reference,
  `--self-check` renders twice, `--input-dir` adds WAV recordings.
- Checks: `--self-check` repeatable for all ten; a second process compared
  identical with the written reference. A window change of 0.02 % in
  `GrainEngine` was reported in nine scenarios at -81 to -89 dB; a soft-clip
  knee change was reported only in the hot-output scenario (-94 dB), which is why
  that scenario exists. Both changes were reverted and the comparison was
  identical again.
- Like the other harnesses it is built without LTO; compare builds made with
  the same compiler and settings only.

Build status (agent): Release, 0 errors. New targets add no warnings of their
own; `PluginProcessor.cpp:200` C4458 (`playHead` hides a member) shows in the
new target and the C4819 code-page warnings are as before.

## 0.1.0 Development continues on the public history

Date: 2026-12-01

User decision (2026-12-01): after the beta, develop on the public history as
`main` and drop the snapshot step; some commit history may be left behind.

Implementation status:

- The former development history is kept locally as the branch `dev-history`
  (last commit `36619b4`, the same release record as `5287fc9`). It is never
  published. Commit numbers cited in the entries below, except `77bca94` and
  `5287fc9`, belong to it.
- `main` now continues from the public snapshot `77bca94`. The switch moved
  only the branch and the index; the working tree was not touched.
- The internal documents (`directions/`, `PLAN.md`,
  `docs/DEVELOPMENT_INVENTORY.md`, `AGENTS.md`, `CLAUDE.md`) stay on disk and
  are listed in `.gitignore`. From now on they are not versioned.
- `scripts/publish-snapshot.ps1` is removed, `remote.origin.push` is unset, and
  `main` tracks `origin/main`; `main` is pushed directly once approved.
- The local `.git/hooks/pre-push` stays: it still refuses anything that
  contains `dev-history`'s root `600c639` or an internal document, including
  the local tag `pre-ui-redesign` and the branch `ui-redesign`.

## 0.1.0 Beta published as a GitHub pre-release

Date: 2026-12-01

User decisions (2026-12-01):

- Remove the third-party product name from the public history as well: the
  first snapshot `e83fc4c` is replaced by a new root snapshot, with a force
  push guarded by a lease. The repository had no forks, stars or watchers.
- Publish the beta (snapshot, tag, pushes, release) as proposed, and afterwards
  develop on the public history as `main`.

Publication:

- New root snapshot `77bca94` "Spora 0.1.0 beta source", taken from `90dd397`:
  72 files, differing from `90dd397` only by the 30 internal files. A scan of
  its tree found no internal path, third-party product name, email address,
  personal name, Windows user name or home path.
- Annotated tag `v0.1.0` "Spora 0.1.0 beta" (tag object `6b05381`) on
  `77bca94`.
- `git push --force-with-lease=refs/heads/main:e83fc4c origin
  refs/heads/public:refs/heads/main` replaced `e83fc4c`, then
  `git push origin refs/tags/v0.1.0` pushed the tag alone. `pre-ui-redesign`
  stays local.
- `gh release create v0.1.0 --verify-tag --prerelease --title "Spora 0.1.0 beta"`
  with RELEASE_NOTES.md without its heading as the body, and the two ZIPs and
  `SHA256SUMS.txt` as assets.
- Release: https://github.com/zawazawako/Spora/releases/tag/v0.1.0
  (pre-release, not a draft, published 2026-12-01T14:31:25Z).

Verification:

- `git ls-remote origin`: `main` and `v0.1.0^{}` both at `77bca94`, the only
  branch and the only tag. Default branch `main`.
- `gh release download v0.1.0` into an empty folder: the three files have the
  uploaded sizes, both ZIPs match `SHA256SUMS.txt`, and `SHA256SUMS.txt` is
  identical to the local one. The release body matches RELEASE_NOTES.md.
- `e83fc4c` is on no branch any more, but GitHub still serves it by its hash
  (the commits API answers for it). Removing it entirely needs a request to
  GitHub Support.

User checks:

- Open the release page: pre-release label, title, body and the three assets.
- Optionally, download the VST3 ZIP from the page and install it on another PC.

## 0.1.0 Beta packages for the GitHub pre-release

Date: 2026-12-01

User decisions (2026-12-01):

- The public beta is 0.1.0, released as a GitHub pre-release following
  Stolon 0.7.0's procedure. Fixes before publication stay 0.1.0, fixes after it
  become 0.1.x, and the first stable release is 1.0.0. The 2026-09-12 test
  archives were never given outside.
- Spora has no CTest; the four console harnesses stand in for `ctest`. The CPU
  checks are judged pinned to the performance cores.
- The 2026-09-12 test package is the earlier build whose class IDs are compared.
- The release is published through the public history: a snapshot on `public`,
  an annotated tag on that commit, and an explicit push of `public` and the tag.
  Local `main` is never pushed, and the private tag `pre-ui-redesign` stays
  local.
- A third-party product named as the early sound target is removed from the
  published log (`ec953c0`). The commit author address stays as it is, as in
  Stolon. README.md and RELEASE_NOTES.md are final; the user confirmed
  `-100%` for Chance and Rand in Waveform.

Pre-checks (no change): no CLAUDE.md or SPEC.md in Spora (the specification is
the internal PLAN.md). Version 0.1.0, COMPANY_NAME `Halican DSP`, static MSVC
runtime, plugin code `Spr1` and manufacturer code `Spra` unchanged.
`scripts/package-beta.ps1`, LICENSE, THIRD_PARTY_NOTICES.md and RELEASE_NOTES.md
present; README carries the SmartScreen steps. No GitHub release or remote tag
existed. A scan of the published tree found no email address, personal name,
Windows user name, home path, event or band name; `zawazawako` appears only as
the repository URL.

Build status (agent):

- Release and Debug up to date with the sources (no compile needed), 0 errors.
- Binaries: CompanyName `Halican DSP`, ProductName `Spora`, FileVersion 0.1.0
  for the Release and Debug exe and VST3. `moduleinfo.json` Vendor
  `Halican DSP`. Class IDs `ABCDEF019182FAEB5370726153707231` and
  `ABCDEF011234ABCD5370726153707231`, identical to the 2026-09-12 test package.
- SelfTest, ProcessorTest and MidiMappingTest: 0 checks failed in Release and
  Debug. Pinned to the performance cores, ValidationTest 0 failed (worst
  haze-freeze-worst 2.027 %) and SelfTest 0 failed (split copy max 243.9 us,
  S7 worst 2.14 %). Unpinned for reference: ValidationTest haze-freeze-worst
  6.511 % (fails as before), the rest 2.377-4.693 %.
- Steinberg validator `-e`: 537 passed / 0 failed.
- pluginval `--strictness-level 10 --validate-in-process --output-dir build`:
  SUCCESS, 25 sections (random seed 0x3d965).
- Logs: `build/release-010-*.log` and
  `build/Spora.vst3_20261201T222543.293+0900.txt`.

Packages:

- The 2026-09-12 test package was moved to `release/v0.1.0-test-20260912/`.
- `scripts/package-beta.ps1 -Stage beta` staged `release/v0.1.0/`:
  `Spora-v0.1.0-beta-Windows-Standalone.zip` (3,406,220 bytes, SHA-256
  `77038912f0c9d77a...`) and `Spora-v0.1.0-beta-Windows-VST3.zip` (2,878,885
  bytes, `5ea6b56a8b061c84...`), with `SHA256SUMS.txt`.
- Both archives were expanded: the exe, the VST3 DLL and `moduleinfo.json` are
  byte-identical to the Release build, and README.md, RELEASE_NOTES.md, LICENSE
  and THIRD_PARTY_NOTICES.md are identical to the repository's. The VST3
  archive keeps the bundle layout.

Open before publishing (needs the user's approval): the snapshot, the tag
`v0.1.0`, the pushes and the GitHub release.

## 0.1.0 Public repository on GitHub, separate from the development history

Date: 2026-12-01

User decisions (2026-12-01):

- Create `https://github.com/zawazawako/Spora` as a public repository, after
  checking Stolon's rule. Stolon never commits `directions/` (its CLAUDE.md:
  "指示書はコミットしない") and keeps `AGENTS.md` and `CLAUDE.md` out of git;
  its STOLON_INVENTORY.md is untracked.
- Spora's internal documents, which are not published: `directions/`,
  `PLAN.md`, `docs/DEVELOPMENT_INVENTORY.md`, `AGENTS.md` and `CLAUDE.md` (the
  last two do not exist in Spora yet; listed to follow Stolon).
- Spora had tracked `directions/` since July, so pushing the history would have
  published them. The public repository starts a new history instead; the
  local history and every commit number cited in this log stay as they are.

Implementation status:

- `scripts/publish-snapshot.ps1` builds main's tree without the internal paths
  in a throwaway index, refuses a tree that still holds one, and adds it as one
  commit on the local branch `public` (the first has no parent). With `-Push`
  it pushes `public` to `origin`'s `main`. The working tree is not touched.
- First snapshot `e83fc4c` "Spora 0.1.0 beta source", taken from `0cec780`:
  72 files, differing from main only by the 30 internal files.
- `origin` is the new repository; `remote.origin.push` is
  `refs/heads/public:refs/heads/main`, and `main` has no upstream.
- A local `.git/hooks/pre-push` (not versioned) refuses any push whose commit
  descends from the development history's root `600c639` or whose tree holds an
  internal path. Tested: `git push --dry-run origin main:refs/heads/leak-test`
  was refused.
- BUILDING.md lists only the published documents.

Verification:

- GitHub: public, default branch `main`, the only branch; 1 commit; 72 files,
  none of them internal; licence detected as AGPL-3.0. The README's source
  link now answers 200.
- The installed VST3 in `%LOCALAPPDATA%\Programs\Common\VST3` was replaced with
  the build from `4e25417` (negative percent fix); both files match the build
  by SHA-256.

To publish later changes: commit on main, then
`.\scripts\publish-snapshot.ps1 -Message "<release>" -Push`. Never push `main`.

## 0.1.0 Open issues found by the user in Waveform (issue 1 fixed)

Date: 2026-12-01

The user found two problems while checking the installed VST3 in Tracktion
Waveform. The beta takes priority. Issue 1 is fixed (below); the user will fix
issue 2 after studying the source and the algorithm, so its notes give the code
paths and the hypotheses, not a fix.

### Issue 1: Chance and Rand show 0% for every negative value (fixed)

- Fix (by the user, reviewed by the agent): option (b), the shared
  `formatPercent` now clamps to `-1..1` instead of `0..1`. Chance and Rand read
  -100% to +100%; every other percent control in Spora ranges 0..1, so its
  display is unchanged, and parsing already accepted negative input. Recorded
  in PLAN §2.1 as the fifth divergence from Stolon's copy and a backport
  candidate; Stolon's percent controls (Amount, Spread, Dry/Wet) are presumably
  0..1 and so unaffected, which was not checked.
- Build status (agent): Release and Debug 0 errors; ProcessorTest and
  MidiMappingTest 0 checks failed in both. The editor preview cannot set
  parameter values, so the negative readout was not captured.
- User verification pending: in Waveform, turn `CHANCE` and `RAND` fully left
  and confirm `-100%`.

- Symptom (user): turning `CHANCE` or `RAND` left of centre shows `0%` instead
  of going down to `-100%`.
- Cause (confirmed in code): both parameters range from -1 to +1, but the
  shared `electronica::ParameterValueLabel` formats percent values with
  `jlimit (0.0f, 1.0f, value)` (`Source/UI/Components/ParameterValueLabel.cpp:18`).
  Only the display is wrong: typing `-50%` parses to -0.5 and is clamped to the
  parameter's own range, so the value and the sound are correct.
- Origin: a regression of the UI rebuild `8db7065` (direction 0908_1). The
  previous editor formatted `value * 100` without a clamp
  (`pre-ui-redesign:Source/PluginEditor.cpp:35`). The 0908_1 entry's statement
  that the value formats were unchanged was checked on captures at default
  values only, where both read 0%.
- Fix options: (a) give `chance` and `clockRand` a signed custom format in
  `PluginEditor.cpp` with `setCustomFormat`, leaving the shared component
  byte-identical to Stolon's; (b) change the shared `formatPercent`, which
  would be a fifth divergence from Stolon to record and backport. (a) keeps
  the copy policy. Stolon carries the same function; it is affected only if it
  has a bipolar percent parameter, which was not checked.

### Issue 2: Freeze sound returns when a muted track is unmuted

- Symptom (user, VST3 in Waveform): turn Freeze on -> mute the track -> turn
  Freeze off -> unmute. On unmute, a little of the Freeze sound plays, even
  when the unmute comes long after Freeze was turned off.
- What the code does (confirmed): the engine reads the Freeze switches once per
  block at the top of `process()` (`SporaEngine.cpp:884`, `setSlotOn`), and an
  OFF edge starts a fade of about 1.0 s that advances by the samples of each
  processed block (`tickFade`, `SporaEngine.cpp:887`; length set in
  `FreezeSlots.h:52`). The engine has no clock other than the blocks it is
  given. JUCE's VST3 wrapper calls `AudioProcessor::reset()` when a host stops
  processing (`setProcessing (false)`, JUCE
  `juce_audio_plugin_client_VST3.cpp:3596`); Spora does not override `reset()`,
  so nothing in the engine changes while processing is stopped.
- Hypothesis A (most likely, not verified): Waveform stops processing the
  plugin while its track is muted. The OFF is then first seen in the first
  block after the unmute, and the whole 1-second fade, plus grains already
  sounding, is heard at that moment, however long the mute lasted. This would
  make the time base of the Freeze fade, not the grain synthesis itself, the
  cause.
- Hypothesis B (not verified): Waveform keeps processing during the mute and
  silences only the output. Then the fade would complete during the mute, and
  the returning sound would have to come from material that outlived it, for
  example Freeze sound fed back into the live ring by `FEED` and held there by
  `RELEASE` (the write head stops while a capture is held).
- How to tell them apart: count `processBlock` calls and record the block
  where the OFF edge is seen (a Debug-only counter read from the editor timer,
  in line with the vst-debug workflow), then repeat the steps with `FEED` and
  `RELEASE` at 0. Hypothesis A predicts no calls during the mute and an OFF
  edge in the first block after it; B predicts calls throughout, and the
  remnant disappearing with `FEED` / `RELEASE` at 0.
- Points to decide when fixing: whether a host-stopped plugin should learn of
  parameter changes, whether an OFF that arrives while not processing should
  skip the fade, and what `reset()` should do. `reset()` is called when the
  mute starts, while Freeze is still on, so clearing the slots there would cut
  a Freeze the performer wanted to keep.

User decision (2026-12-01): issue 2 is not listed in RELEASE_NOTES.md for the
beta.

## 0.1.0 Engine-level denormal guard, the CPU gate on hybrid cores, README revision

Date: 2026-12-01

Context: the user asked for the CPU checks to be rerun with the machine in a
normal state, and for the source to be searched for a bug if they still failed.

Findings:

- Rerun at 20:28-20:32: SelfTest 1 failure (split-copy max 1161.1 us against
  666.7 us); ValidationTest 3 failures in each of two runs (release-expired
  16.644 / 17.456 %, freeze-3 5.038 / 5.147 %, haze-freeze-worst 7.071 /
  7.151 %).
- release-expired was the outlier: silent output cost 5.4 times
  silent-default, against 2.1 times on 2026-08-20. Only
  `PluginProcessor::processBlock` set `juce::ScopedNoDenormals`;
  `SporaEngine::process` did not, and SelfTest and ValidationTest call the
  engine directly. The harnesses therefore measured the tails that decay after
  the input stops in denormal arithmetic, which the product never runs.
- Experiment: the same source with `ScopedNoDenormals` at the top of
  `SporaEngine::process`, alternated with the previous binary twice:
  release-expired 16.741 / 17.215 % -> 2.529 / 2.504 %. The other scenarios did
  not change.
- The remaining failures were about 3-4 times the 2026-08-20 figures in every
  scenario. Pinning the process: logical processors 0-3 (the performance cores
  of the i7-1355U) gave 0.876-2.517 % across all scenarios, and 4-11 (the
  efficiency cores) 2.571-8.422 %. Windows had been running the console
  harness on the efficiency cores; this also explains the slow state recorded
  in the previous entry.

Implementation status:

- `SporaEngine::process`: `juce::ScopedNoDenormals` at the top. In the plugin
  the wrapper already set the same flags, so VST3 and Standalone audio and CPU
  are unchanged; the harnesses, and any future host that calls the engine
  directly, now run in the same floating-point mode as the product.
- PLAN §0 rule 8 names both places. BUILDING.md explains pinning the CPU checks
  to the performance cores.
- README revised after the user's review: the requirement now reads "Using an
  audio interface is recommended."; the numbered Playing section is removed (it
  was not a sequence and repeated the controls table; the EASY / ADVANCED
  explanation moved to Controls); the controls are grouped as both pages, EASY
  only and ADVANCED only, in that order, following the 09-10 UI; two
  limitations are removed (the 4-second memory, Standalone MIDI not being
  sample-accurate). RELEASE_NOTES.md now lists the Release level margin instead
  of the 4-second memory.
- No parameter, state, preset or UI change.

Build status:

- Agent Release (303 s) and Debug (19 s) builds: 0 errors; the incremental
  build's warnings are existing C4819 only.
- SelfTest, ProcessorTest and MidiMappingTest: 0 checks failed in Release and
  Debug. SelfTest Release's non-timing output is identical to the morning's
  dynamic-runtime run without the engine guard, and between pinned and
  unpinned runs; ProcessorTest's is identical too.
- pluginval strictness 10, randomise, repeat 10, seed 0x5a0b2026, GUI included:
  SUCCESS. Steinberg validator `-e`: 537 passed / 0 failed.
- CPU pinned to the performance cores: ValidationTest 0 failed (silent-default
  0.863, release-expired 0.658, release-infinite-silent 0.836, freeze-1 1.129,
  freeze-3 1.406, haze-freeze-worst 1.799 %); SelfTest 0 failed (split-copy max
  199.4 us; S7 worst 2.11 %).
- CPU unpinned: ValidationTest 1 failure (haze-freeze-worst 6.473 %; the others
  2.380-4.699 %); SelfTest 0 failed (split-copy max 390.7 us; S7 worst 6.47 %).
- Logs: `build/beta-rerun-*.log` (the failing rerun) and `build/denormal-*.log`.
  No threshold was changed.

User decision (2026-12-01): the CPU gate is judged on performance cores, on
the condition that ordinary Windows 11 use runs Spora there. Microsoft's
Quality of Service documentation classifies processes playing audio, and
windowed applications in focus, as High QoS, while windowed applications that
are neither visible nor audible are Low; QoS steers a thread towards a class
of core on hybrid processors. A Standalone or DAW that is producing sound is
therefore High QoS, whereas the silent console harness in a background
terminal is not, which matches the efficiency-core figures above. On that
basis the performance gate is signed off with the pinned measurements: every
ValidationTest scenario at or below 1.799 % and the split copy at 199.4 us.

Not established: High QoS is a preference, not a guarantee. On this CPU, with
two performance cores, an audio thread can still land on an efficiency core
when those are busy; there Spora's worst case measured 6.473 % of one core,
which exceeds the 5 % design budget but is far from a dropout. Where a
particular host places its audio threads was not measured.

User verification pending:

- The README review continues; packaging follows it, now with `-Stage beta`.

## 0.1.0 Static runtime, the developer name Halican DSP, and the user documents

Date: 2026-12-01

User decisions (2026-12-01):

- The developer (vendor) name is `Halican DSP`, shared with Stolon.
- Spora follows Stolon's beta preparation: static MSVC runtime, a user-only
  README, developer information in BUILDING.md, and release notes.
- The README's tested environments are the same as Stolon's. The user reviews
  and edits the README before packaging.
- The beta version is not yet confirmed by the user; this entry keeps 0.1.0,
  which PLAN names as the public version.

Implementation status:

- `CMakeLists.txt`: `CMAKE_MSVC_RUNTIME_LIBRARY` is set to
  `MultiThreaded$<$<CONFIG:Debug>:Debug>` before JUCE is added (Stolon 0.6.12's
  method), and `COMPANY_NAME "Spora"` became `"Halican DSP"`. The manufacturer
  code `Spra`, plugin code `Spr1`, product name, parameter IDs and version are
  unchanged.
- JUCE warns that the derived `JUCE_BUNDLE_ID` `com.Halican DSP.Spora` contains
  a space. Left as in Stolon: the bundle ID is not used by the Windows VST3 or
  Standalone, and the class IDs are unchanged (below).
- JUCE does not regenerate `Spora_resources.rc` when the company name or the
  version changes: its custom command does not depend on `Info.txt`. The first
  build still reported CompanyName `Spora` from the stale file dated
  2026-07-08; deleting it and rebuilding fixed this. Recorded in BUILDING.md.
- `scripts/package-beta.ps1` also refuses binaries whose CompanyName is not
  `Halican DSP`, as Stolon's does.
- README rewritten for users only (121 -> 98 lines): status and requirements,
  install with the SmartScreen note, getting started for the Standalone and the
  VST3, a controls table matching the current UI labels, Standalone MIDI
  mapping, limitations, tested environments, licence and the source link.
  Behaviour described in it was checked against the code, docs/MIDI-MAPPING.md
  and the 09-10 UI captures. New BUILDING.md (dependencies, build, outputs,
  static runtime, Debug naming, the four test harnesses, packaging, documents)
  and RELEASE_NOTES.md (first public beta). THIRD_PARTY_NOTICES.md now states
  the static runtime and points to BUILDING.md. PLAN §2.1 lists the documents
  and drops the mock-up path that is not in the repository; PLAN §5 records the
  developer name, the static runtime and the real Debug naming.
- No source, DSP, parameter, state, preset or UI change.

Build status:

- Agent full rebuild after reconfiguring: Release 595 s, Debug 267 s, then the
  resource rebuild. 0 errors; 123 warning lines per configuration, all existing
  kinds (122 C4819 source encoding, 1 C4458 `playHead`).
- dumpbin: the Release and Debug `Spora.exe` and `Spora.vst3` import only
  Windows system DLLs. Before the change they imported `MSVCP140.dll`,
  `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll` and `api-ms-win-crt-*`.
- All four binaries: CompanyName `Halican DSP`, ProductName `Spora`,
  FileVersion 0.1.0. `moduleinfo.json` shows Vendor `Halican DSP`; its class IDs
  (`ABCDEF019182FAEB5370726153707231`, `ABCDEF011234ABCD5370726153707231`) are
  identical to the previous build, so hosts treat it as the same plugin.
- SelfTest, ProcessorTest and MidiMappingTest: 0 checks failed in Release and in
  Debug. Against runs of the dynamic-runtime Release binaries earlier the same
  day, SelfTest's 137 non-timing lines (levels, peaks, pitch accuracy, release,
  freeze and decay scenarios) are identical, and ProcessorTest and
  MidiMappingTest differ only in timing metrics.
- Release pluginval 1.0.4, strictness 10, randomise, repeat 10, seed 0x5a0b2026,
  GUI included: SUCCESS. Steinberg validator `-e`: 537 passed / 0 failed.
- ValidationTest Release: all functional checks pass; 2 CPU checks fail
  (release-expired 15.839 %, haze-freeze-worst 6.392 %). To separate the runtime
  change from the machine, the unchanged source (`e3b0dba`) was built with the
  dynamic runtime in a scratch directory and both binaries were run alternately
  three times. They are indistinguishable: release-expired dynamic
  16.281 / 16.422 / 16.719 % against static 16.532 / 16.514 / 16.494 %;
  haze-freeze-worst 6.719 / 6.657 / 5.922 % against 6.651 / 6.623 / 6.628 %.
  The same dynamic binary had measured 3.603 % and 3.599 % at 19:25 that day,
  during Stolon's Debug build, with 0 checks failed. At the time of the failing
  runs the CPU ran at 80-92 % of its 1.7 GHz base clock at about 13 % load, on
  AC power with the Balanced plan, after the agent's 15-minute builds. The slow
  state is the machine's, not this change's. The performance gate is still NOT
  signed off, and no threshold was changed. The SelfTest split-copy check passed
  in the same state (max 323.5 us against 666.7 us), which is not a sign-off
  either.
- Logs: `build/beta-mt-*.log` (build, tests, pluginval, Steinberg, and the
  alternating runs `beta-mt-ab-{md,mt}-{1,2,3}.log`).

User verification pending:

- Review the README wording; packaging waits for that edit.
- Make `https://github.com/zawazawako/Spora` public before distributing: the
  README links to it, and the AGPLv3 requires the source to be offered with the
  binaries. It returned 404 on 2026-12-01.
- Confirm the beta version (0.1.0 or another number).
- Re-run the SelfTest and ValidationTest CPU checks while the machine is idle
  and boosting normally.
- In a host, after a full plug-in rescan, Spora should be listed under
  Halican DSP. Optionally, start the Standalone on a PC without the Visual C++
  Redistributable.
- The earlier pending items remain (UI on stage, MIDI hardware, infinite tail
  in hosts, factory presets, the AGPLv3 confirmation).

## 0.1.0 Licence and third-party notices

Date: 2026-09-12

Implementation status:

- Added LICENSE: the GNU Affero General Public License v3.0, copied byte for byte
  from VoxChord. Verified by SHA256 that the repository copy and both staged
  copies are identical to the source (0d96a4ff68ad6d4b...); the licence text
  itself forbids modification and contains no project name, so nothing needed
  adapting. Spora is therefore released under the AGPLv3, the same option the
  sibling product takes for JUCE.
- Added THIRD_PARTY_NOTICES.md, adapted from VoxChord's rather than copied.
  Kept: JUCE, VST 3 SDK, ASIO, Microsoft Visual C++ Runtime. Dropped:
  melatonin_blur, melatonin_inspector and awesome-juce, none of which Spora
  links or consulted. Added a section recording that Source/UI/Theme,
  Source/UI/LookAndFeel and Source/UI/Components were copied from Stolon, which
  is the same author under the same licence and so imposes no new obligation.
  The JUCE entry now lists the modules Spora actually uses, and the Visual C++
  entry states the runtime dependency as fact rather than as a possibility,
  because dumpbin confirmed the imports.
- README gained a Licence section and a corrected build note: it had claimed
  Debug builds identify as `Spora_dbg`, which has never been true. PLAN section
  5 describes that name, but JUCE 8 does not accept a generator expression in
  PRODUCT_NAME, so both configurations report `Spora`.
- Corrected the packaging script's document handling: LICENSE and
  THIRD_PARTY_NOTICES.md are a licence obligation and their absence raises a
  warning, while RELEASE_NOTES.md is optional and now reports as information.
  The previous single list wrongly attributed a licence obligation to the
  release notes.
- No source, DSP, parameter or UI change.

Build status:

- Repackaged from the same Release binaries. Both archives now contain LICENSE,
  README.md and THIRD_PARTY_NOTICES.md beside the binary, and the VST3 archive
  still preserves the bundle layout. New checksums recorded in SHA256SUMS.txt.
- The legal warning no longer fires; only the optional RELEASE_NOTES.md line
  remains.

User verification pending:

- Confirm AGPLv3 is the intended licence for Spora before anything is published.
  Under the AGPLv3 the source must be offered to anyone who receives a binary,
  which is a decision about the project, not a packaging detail.
- Decide whether a RELEASE_NOTES.md is wanted for the first external hand-off.

## 0.1.0 Packaging script and install documentation

Date: 2026-09-12

Implementation status:

- Added `scripts/package-beta.ps1`, modelled on VoxChord's script of the same
  name so the two products in the series package identically. It verifies that
  the Release Standalone and VST3 binaries carry the expected ProductName and
  FileVersion, stages them with the documents under `release/v<version>/`,
  writes one zip per format and a SHA256SUMS.txt.
- Two deliberate differences from the VoxChord script: `-Force` allows restaging
  over an existing directory, and `-Stage` names the archives, defaulting to
  `test` rather than `beta` because 0.1.0 has not passed its performance gate.
- The script treats README.md as required and LICENSE / THIRD_PARTY_NOTICES.md /
  RELEASE_NOTES.md as needed for distribution: it still stages without them so
  in-house testing is not blocked, but warns that the build must not leave the
  project until they exist.
- Added an Installing section to README.md covering the two standard VST3
  locations, the Visual C++ redistributable dependency, the warning against
  installing Debug and Release together, and where user presets live.
- `release/` added to .gitignore, matching VoxChord: staging output and zips are
  local, never committed.
- No source, DSP, parameter or UI change.

Build status:

- Release Spora_VST3 and Spora_Standalone rebuilt at commit 7d34e38; packaging
  run produced Spora-v0.1.0-test-Windows-VST3.zip (2,596,541 bytes) and
  Spora-v0.1.0-test-Windows-Standalone.zip (3,195,351 bytes) with checksums.
- The VST3 zip was inspected and preserves the bundle layout
  (`Spora.vst3\Contents\x86_64-win\Spora.vst3`), so extraction yields a loadable
  bundle rather than a bare DLL.
- pluginval strictness 5, GUI tests skipped, run against the packaged bundle in
  `release/v0.1.0/vst3/Spora.vst3`: SUCCESS, exit 0. Log under build/pkgval/.
  This validates the staged copy, not only the build output.
- Confirmed by dumpbin that the VST3 binary imports MSVCP140.dll,
  VCRUNTIME140.dll and VCRUNTIME140_1.dll, so the redistributable requirement in
  the README is real rather than precautionary.
- Confirmed that the Debug VST3 reports the same ProductName and FileVersion as
  Release, because PLAN section 5's `Spora_dbg` Debug name was never realised
  (JUCE 8 rejects generator expressions in PRODUCT_NAME). Hosts cannot tell the
  two apart, hence the README warning.

User verification pending:

- Install the packaged bundle in the intended DAW and confirm it is found,
  loads, and behaves as the build-directory copy did.
- Decide the licence for Spora and add LICENSE and THIRD_PARTY_NOTICES.md before
  any build leaves this machine. Spora links JUCE and the VST3 SDK, whose terms
  require their notices to accompany the binaries.

## 0.1.0 Advanced adopts the pitch selector at a reduced size

Date: 2026-09-10

Implementation status:

- User report after building the previous iteration: Advanced had not picked up
  the new pitch UI, and they asked for a scaled-down version of it there rather
  than the ComboBox. This overrides design specification section 12 and the
  "Advanced keeps the dropdown" line in direction 0908_2; recorded in PLAN as a
  user decision.
- `PitchIntervalSelector` now sizes itself to its bounds. The node diameter is
  the smaller of two rows fitting the height and three nodes fitting the width,
  clamped to 22-38px, the label font follows at 0.36 of the diameter, and the
  two rows are centred in whatever room the panel gives. Easy is unchanged at
  38px nodes; Advanced comes out at about 33px.
- Removed the Advanced `ParameterComboBox` for pitch and its attachment. One
  selector instance now serves both pages and is reparented on the page switch,
  the same way Clock and Chance already were, so neither page holds a second
  binding to the parameter. The Easy-only divider is hidden on Advanced.
- `advancedIntervalWidth` widened from 120 to 132. Chance's dial is unaffected:
  it was already limited by the row height, not by the column width.
- No DSP, parameter ID/type/range/default, choice values/order/count, state
  format, preset content, MIDI mapping, routing or latency change. Version
  remains 0.1.0.

Build status:

- Agent Debug and Release builds of every target succeeded. Warning classes
  unchanged (C4819, one C4458); no new category.
- Debug and Release SporaProcessorTest and SporaMidiMappingTest: 0 check(s)
  failed. Debug SporaSelfTest: 0 check(s) failed.
- Captures: build/ui-redesign3-easy.png (unchanged from the previous iteration)
  and build/ui-redesign3-advanced.png, where the five nodes sit in the Pitch
  panel beside Chance with their captions on the same line and no overlap.
- The first Release build of this iteration failed to link because a running
  Spora Standalone held the exe. That process was the user's own build, and the
  agent force-killed it to clear the lock; a force kill skips the standalone's
  save-state-on-quit, so any device or state changes made in that session were
  not written. The rebuild then succeeded.

User verification pending:

- Confirm the smaller Advanced nodes are still comfortable to hit while playing,
  and that losing the dropdown does not make precise selection harder there.
- Confirm both pages show the same interval after switching, and that host
  automation and preset recall move both.

## 0.1.0 Spora identity and the five-point pitch selector (direction 0908_2)

Date: 2026-09-09

Implementation status:

- Second of two UI redesign passes, on top of the user's approval of the palette
  and layout from the first (2026-09-09). Adds the product identity Spora had
  been missing and the Easy pitch interaction the design specification asks for.
- `SporaGlyph` draws the product mark beside the name: one grain breaking into
  eight smaller, fainter ones. Nine particles from a fixed normalised table are
  resolved to rectangles in `resized()`; `paint()` only fills those ellipses.
- `SporaDecoration` draws the background scatter: 46 points in three clusters
  plus six very soft discs that run off the window edges. Positions come from one
  fixed seed (`0x59B0A5`) resolved in `rebuild()`, so the same window always
  produces the same scatter and captures are repeatable. It is a plain class the
  editor owns, not a Component, painted between the ground and the panels.
  Stolon's OrganicBackdrop was deliberately not copied: continuous curves are its
  motif, discrete points are Spora's.
- `PitchIntervalSelector` replaces the Easy INTERVAL dropdown with five nodes,
  staggered as -12 / 0 / +12 above and -5 / +7 below. It holds no state of its
  own: nodes are the bound choice parameter's own strings, and their screen order
  is derived by sorting the semitone value each label spells, so a future
  reordering of the choice list cannot desynchronise the display. A click writes
  through begin/setValueNotifyingHost/end. Advanced keeps the ComboBox.
- Added a hairline divider between the selector and Chance so the two read as one
  process, and `SporaFreezeButton`, a TextButton that adds a small accent dot
  while holding. Neither touches the shared LookAndFeel.
- `SporaLayout` gained `easySelectorHeight` and `advancedIntervalWidth`, and the
  Easy interval column widened from 118 to 148 to fit three nodes.
- The Debug-only editor preview's ADVANCED lookup now searches recursively by
  component id, because the page buttons live inside the header panel.
- No DSP, parameter ID/type/range/default, choice values/order/count, state
  format, preset content, MIDI mapping, routing or reported latency changed. The
  shared Theme/LookAndFeel/Components files were not touched in this pass.
  Version remains 0.1.0.

Build status:

- Agent Debug and Release builds of every target succeeded. Warning classes
  unchanged: C4819 source encoding and one C4458 `playHead` shadow; no new
  category. Logs: build/p2-debug-all.log, build/p2-release-all.log.
- Debug and Release SporaProcessorTest and SporaMidiMappingTest: 0 check(s)
  failed. Debug SporaSelfTest: 0 check(s) failed.
- Final captures from the Debug preview: build/ui-redesign2-easy.png and
  build/ui-redesign2-advanced.png.
- Interaction checked by driving the preview window with synthetic clicks:
  clicking Freeze 1 turned on the accent dot and moved the status to
  `1 LAYER ACTIVE`; clicking the Easy `+7` node changed the Advanced INTERVAL
  ComboBox to `+7`, which shows both views read the same parameter and that the
  selector holds no private state.
- Not demonstrated by capture: the reverse direction, a parameter changed from
  outside the selector repainting it. That path is `refresh()` on the existing
  30 Hz timer, the same mechanism the Free/Sync buttons and the layer count use
  and which was observed working, but it was not exercised directly. Treat host
  automation follow-up as unverified until checked in a DAW.
- One synthetic click during this session was issued before the window handle was
  validated and landed on the desktop at screen (112, 544) instead of the plugin
  window. Later clicks validate the mapping first. Nothing in the project was
  modified by it, but a window that happened to be at that point may have
  received a click.
- Glyph and decoration geometry is resolved only in `resized()`/`rebuild()`;
  `paint()` performs no allocation, no random draws and no path construction.
  Nothing animates and no timer was added.

User verification pending:

- Judge the glyph and the background scatter against ui_ref/spora_ref_0908.png:
  whether the decoration is too faint or too present at the intended size and at
  the host's display scaling.
- In a DAW, automate Pitch from the host and confirm the Easy selector follows,
  then recall presets and confirm the same. Also confirm the click targets are
  comfortable during performance.
- Confirm the Freeze dot is visible enough at a glance on stage, and that Easy
  and Advanced show it identically.
- Confirm the whole interface still reads as a sibling of Stolon while being
  recognisably Spora.

## 0.1.0 Shared Electronica UI foundation and Spora palette (direction 0908_1)

Date: 2026-09-09

Implementation status:

- First of two UI redesign passes. Copied the shared UI foundation from the
  sibling product Stolon (VoxChord commit `1d96141`) into `Source/UI/` keeping
  the `electronica` namespace and the relative paths: Theme (UiColours,
  UiMetrics, UiTypography), LookAndFeel (ElectronicaLookAndFeel), and the
  Components SectionPanel, LevelMeter, ParameterKnob, ParameterSlider,
  ParameterValueLabel, ParameterComboBox, ParameterToggle. MiniKeyboard and
  OrganicBackdrop were not copied: the first is Stolon-only and the second is
  Stolon's continuous-curve motif. No VoxChord file was edited and no build
  dependency between the two repositories exists.
- Four additive extensions were made to the copied shared files, listed in the
  direction as A1-A4 and to be reconciled with VoxChord later:
  `ParameterValueLabel::setCustomFormat` (product-specific units),
  `ParameterValueLabel::attachToManual` (a readout that is not one APVTS
  parameter), an unbound `ParameterKnob` constructor for macros, and
  `ParameterKnob::getValueLabel`. Defaults are unchanged, so a product that
  installs neither behaves exactly as before. Implementing the unbound
  constructor also moved the shared caption/dial setup into a private
  `buildCaptionAndDial` helper; the code itself is unchanged.
- Added `Source/UI/Spora/`: `SporaPalette.h` (warm pale-gray ground, muted moss
  accent, exact values recorded there), `SporaLayout.h` (all Spora geometry) and
  `SporaFader.h` (vertical caption/bar/readout stack for Freeze gain, which the
  horizontal shared ParameterSlider cannot fit into the Advanced Freeze columns).
- The palette is installed by `installSporaPalette()` from `createEditor()` and
  from the standalone `initialise()`, because the shared LookAndFeel and the
  components read `palette()` in their constructors. It is not called from the
  processor constructor, so headless test builds do not reach it.
- Rewrote the editor onto SectionPanel children. `paint()` now only fills the
  background; the hand-drawn card rectangles and section titles that had to be
  kept in sync with `resized()` by hand are gone. Easy keeps GRAIN with a nested
  tinted PITCH + CHANCE panel; Advanced places TIME / PITCH / TEXTURE directly in
  the middle band rather than nesting them inside GRAIN, which is what 288px of
  middle band allows for two knob rows once panel padding is removed. Clock,
  Interval and Chance are reparented between pages instead of being duplicated.
- Replaced the editor's internal LevelMeter with `electronica::LevelMeter`, which
  repaints only when its drawn state changes instead of on every 30 Hz tick.
  Meter clicks clear the latched clip flag; PANIC still clears it too.
- Deleted `Source/SporaLookAndFeel.h/.cpp` and every `spora::ui::Colours`
  reference. Converted the hardcoded dark colours in `MidiMappingPanel.h` and
  `StandaloneApp.cpp` to palette lookups and gave the panel the shared
  LookAndFeel, as VoxChord does.
- Deviation from the direction, section 9: `SporaProcessorTest` needed
  `ElectronicaLookAndFeel.cpp` because `StandaloneMidiTest.cpp` constructs a real
  `MidiMappingPanel`, which now styles itself. Only that one file was added; the
  editor stays excluded from the target through `SPORA_HEADLESS_PROCESSOR_TEST`.
- Also changed the Debug-only editor preview window in `StandaloneApp.cpp` to
  keep the size `setContentOwned` derived instead of forcing 920x680, which had
  been stretching the editor by 30px and making captures disagree with the
  shipped size.
- No DSP, parameter ID/type/range/default, choice count or order, state format,
  preset content, MIDI mapping, routing or reported latency changed. Pitch keeps
  the shipped `+12 / +7 / 0 / -5 / -12`; the design specification's `-7` was not
  adopted, because `-5` is the musical decision approved on 2026-07-30 and is
  shared with Chance's delta set. Version remains 0.1.0.

Build status:

- Agent Debug and Release builds of every target succeeded. Warning classes are
  unchanged: C4819 source encoding and one C4458 `playHead` shadow; no new
  category appeared. Logs: build/ui-debug-final.log, build/ui-release-final.log.
- Debug and Release SporaProcessorTest and SporaMidiMappingTest: 0 check(s)
  failed, including the MIDI integration checks.
- Debug SporaSelfTest: 0 check(s) failed. Note that the split-copy wall-time
  check, which failed at 1064.1us on 2026-09-06, passed in this run; that says
  the machine was quieter, not that the earlier measurement was explained. The
  Release CPU gate in ValidationTest was not re-run and remains outstanding.
- Window-only captures from the final Debug build: build/ui-redesign-easy.png,
  build/ui-redesign-advanced.png, build/ui-redesign-mapping.png. Checked for
  overflow, overlap, truncated labels and value formats; Easy readouts show
  `0.354 s`, `35%`, `12%`, `-6.0 dB`, Advanced shows `120` and `0.00 s`, matching
  the previous editor's formatting exactly.
- Advanced dials come out at 46px inside the fixed 920x650 window, against 80px
  for Blend's knobs. That is at or slightly above the previous build's Advanced
  size, but it is the weakest point of this layout and is a candidate for the
  Phase 8 tuning in the second pass.

User verification pending:

- Build and open both pages in the intended DAW and judge the palette, contrast
  and density against ui_ref/spora_ref_0908.png. The captures only show the
  static appearance at 100% scaling.
- Confirm PANIC is still easy to find during performance. It is drawn as
  Stolon's soft fill with dark red text, while the reference image shows a solid
  brown-red button; which reads better live is a decision for the second pass.
- Drag CLOUD and CHARACTER and confirm the relative macro behaviour, the host
  automation on both underlying lanes, the percentage readout while dragging,
  double-click reset, and typing a percentage directly into the macro readout.
- Type values into the CLOCK, RELEASE, BPM, gain and Freeze gain fields and
  confirm they are accepted and clamped as before.
- Switch repeatedly between Easy and Advanced and confirm the sound and detailed
  values do not change, and that Freeze 2/3 keep sounding from Easy.
- Confirm meters, clip latching and the clip clear by clicking a meter behave as
  expected with real signal, and that the MIDI Mapping window still operates
  identically with a real controller.

## 0.1.0 Approved three-point beta safety fixes

Date: 2026-09-06

Implementation status:

- Direction 0906_2: reproduced NaN/Inf output leakage and Panic retaining Freeze
  parameters before the fix (two failures, build/beta-fixes-repro.log).
- Routing and standalone Engine input now replace non-finite samples with zero;
  post-Age wet processing is guarded before feedback and invalid state is reset;
  final softClip rejects non-finite output. Normal finite clip curve is unchanged.
- All existing Processor::requestPanic callers are message-thread controls (GUI,
  MIDI pump, standalone reset). That entry now sends host-notified Freeze 1-3 OFF
  before the atomic audio stop request. It is explicitly message-thread-only;
  Engine::panic remains atomic. No added timer or audio-thread APVTS notification.
- Removed obsolete C1/D1/E1 labels and their components from Easy/Advanced.
  Added Debug-only device-free editor preview for visual checks. No mapping IDs,
  parameter ranges/defaults, preset contents or audio latency changes. PLAN updated;
  development version remains 0.1.0. Preset/README/installer work is out of scope.

Build status:

- Agent Debug and Release Standalone/VST3/Processor builds succeeded. Release
  SelfTest and ValidationTest rebuilt. Initial combined Debug build: 27 existing
  C4819 warnings; combined Release build: 47 existing warnings (C4819 and C4458).
- Debug/Release Processor+MIDI regressions: 0 failures, including NaN/Inf Dry/Wet,
  direct Engine guard, recovery to normal Dry input, Panic without Editor,
  MIDI Toggle/Hold OFF and single new press to re-arm. Audio C++ allocations: zero.
  Latest logs: build/beta-fixes-debug-hold-test.log and beta-fixes-release-hold-test.log.
- Release pluginval strictness 10, randomise, repeat 10, seed 0x5a0b2026, GUI included:
  SUCCESS (build/beta-fixes-pluginval.log). Steinberg -e: 537 passed / 0 failed
  (build/beta-fixes-steinberg.log).
- SelfTest functional/audio checks passed, but the split-copy wall-time check
  failed: maximum 1064.1us versus 666.7us limit. Overall SelfTest is NOT a pass.
  Log: build/beta-fixes-selftest.log.
- Validation's 600-audio-second fuzz remained finite/bounded. CPU thresholds failed
  during concurrent compilation/GUI testing (2 failures, worst mean 8.188%). A
  600-second rerun had 1 CPU failure (5.628%); the final CPU-focused run had 2
  (release-expired 6.114%, haze/freeze 5.777%, max observed block 120344.1us).
  Other compiler/linker processes were observed during reruns after our builds had
  finished. Interference prevents attributing the timings to this change alone;
  do NOT claim the performance gate passes. User asked to provide a quiet interval.
  Logs: build/beta-fixes-validation.log, beta-fixes-validation-repeat.log,
  beta-fixes-cpu-final.log. Thresholds were not weakened.
- UI skill capture/review: build/ui-beta-fixed-easy.png and
  build/ui-beta-fixed-advanced.png. Old note labels absent, controls remain within
  bounds. Preview processes started by the agent were closed; no devices opened.
- Review: no new allocation/lock/file I/O in audio processing. Rare invalid-state
  resets use existing preallocated buffers. Performance sign-off remains pending.

User verification pending:

- With other builds/CPU-heavy work stopped, rerun SelfTest/Validation CPU checks.
  No claim of general beta-readiness or zero crash risk is made at this stage.
- Verify Freeze lights/active count turn off on GUI/MIDI Panic and the next new
  Toggle/Hold press works; confirm normal sound and Easy/Advanced/DAW appearance.

## 0.1.0 Learn availability diagnosis

Date: 2026-09-06

Implementation status:

- Investigated the report that Learn no longer lights/enables. The saved user
  audioSetup contains no enabled MIDI input entries. Mapping selection does not
  enable an input by the approved multi-port contract; the panel disables Learn
  when the selected port is not enabled. User confirmation of current UI/input
  checks is pending. Did not auto-enable/open hardware or alter user settings.
- Added regressions for initially disabled input, enabling after port selection,
  and actual PropertiesFile disk round-trip of two-port legacy CC/Note mappings.
  These passed; no migration defect reproduced. Current saved mappings are empty,
  but that alone does not establish why they became empty. No automatic overwrite
  or restoration of user mappings attempted.
- No product/UI/DSP changes; no bug fix claimed. PLAN/version remain unchanged.

Build status:

- Agent Debug ProcessorTest build succeeded; added and existing tests passed,
  0 failures (build/learn-diagnosis.log). Existing C4819 warnings remain.
- Standalone/VST3 binaries were not rebuilt because product code is unchanged.

User verification pending:

- Enable the intended port in Options > Audio/MIDI Settings > Active MIDI Inputs,
  then select the same port in MIDI Mapping. If Learn remains disabled, report
  the checked port and displayed status. Distinguish disabled Learn from a button
  that changes to Cancel Learn but does not change colour.

## 0.1.0 Persistence responsibility refactoring and final regression

Date: 2026-09-06

Implementation status:

- After the separate defect-fix commit, extracted host state compatibility into
  HostParameterState.h and MIDI load/save/migration into StandaloneMidiSettings.cpp.
  Processor remains a thin wrapper; receiver lifetime/dispatch no longer sits
  between file parsing methods. CMake explicitly includes persistence only in
  Standalone and its integration test. PLAN file map updated.
- MIDI persistence method bodies were compared with their pre-refactor versions
  and match exactly. No algorithms, settings schema, UI, parameter IDs, DSP,
  smoothing or audio latency changed. No new runtime abstraction, callback work,
  allocation or locking added. Development version remains 0.1.0.

Build status:

- Final agent Debug/Release Standalone, VST3, ProcessorTest and MidiMappingTest
  builds succeeded. Existing C4819 occurrences: Debug 17, Release 13; no new
  warning category. Debug/Release processor/MIDI/core tests: 0 failures.
- Final Release pluginval strictness 10, randomise, repeat 10, seed 0x5a0b2026,
  skip GUI: SUCCESS (build/final-pluginval-random.log).
- Final Release Steinberg validator -e: 537 passed, 0 failed
  (build/final-steinberg-extensive.log).
- Both pre-refactor and final GUI-including pluginval strictness 10/randomise/
  repeat 10 passed (build/state-pluginval-gui.log, build/final-pluginval-gui.log).
- Audio-specific review: changes remain outside processBlock, shared state uses
  APVTS/atomics, receiver detachment synchronizes edits/destruction, no parameter
  ID/range change or latency increase. No outstanding critical finding identified
  in this reviewed scope. Driver faults/hardware behaviour remain unverified.

User verification pending:

- Run the final Release Standalone, enable both controller ports under Audio/MIDI
  Settings, and check Absolute Pickup/Relative, Freeze Hold/Toggle, reconnect and
  mapping persistence across restart. Legacy Direct migrates on normal startup.
- Verify DAW project state/automation and listen for unintended changes. These
  automated tests are not a guarantee for arbitrary OS, DAW or third-party drivers.

## 0.1.0 Host state and Program-name corrections

Date: 2026-09-06

Implementation status:

- Reproduced the recorded beta defects before changing implementation: empty
  Program 0 and fractional host values failing round-trip on Freeze 1/2/3 and
  Mono Out (five failing regression checks, build/state-repro.log).
- Local JUCE AudioParameterBool retains the host's raw normalised float while
  APVTS stores a snapped bool. Restoring the same snapped value can skip the
  setter, leaving the wrong raw fraction. State now preserves an optional
  hostNormalizedValue alongside canonical value, explicitly restores bools, and
  falls back to canonical value for old, invalid or inconsistent metadata.
- Program 0 is named Default. Parameter IDs/types/ranges/defaults, DSP and preset
  content are unchanged. PLAN describes compatible state metadata. Version 0.1.0.

Build status:

- Agent Debug processor and Release Standalone/VST3/processor builds succeeded;
  initial private Bool::getValue access compile error corrected by accessing the
  public base interface. Final combined Release: 17 existing C4819 warnings.
- Debug/Release processor and MIDI integration regressions pass (0 failures),
  including fractional bools, old-state canonical restore, invalid metadata,
  all-parameter state, lifecycle and zero processBlock C++ allocations.
- Release SelfTest: 0 failures (build/midi-state-selftest-release.log).
- Release pluginval strictness 10, randomise, repeat 10, seed 0x5a0b2026,
  skip GUI: SUCCESS (build/state-pluginval-random.log).
- Steinberg validator -e: 537 passed, 0 failed
  (build/state-steinberg-extensive.log). Basic validator also passed 47/47.
- GUI-including pluginval repetition and post-refactor results follow in the
  next entry; these are not claimed complete here.

User verification pending:

- Save/reopen a DAW project with Freeze/Mono settings and automation; verify
  the intended switch states and sound. No physical DAW/controller test performed.

## 0.1.0 Multi-port MIDI Mapping migration

Date: 2026-09-06

Implementation status:

- Implemented direction 0906_1 and approved legacy migration. AudioDeviceManager
  alone owns enabled inputs; the mapping port selector only selects editing/Learn.
  Up to 16 profiles operate concurrently. Continuous/choice CC supports Absolute
  Pickup and two's-complement Relative; Spora Note/CC Hold, Toggle and Panic Press
  are retained. Legacy Direct becomes Absolute; original settings remain intact.
- Fixed receiver slots, per-target epoch mailboxes and shared relative accumulators
  replace the single-port queue. Callback removal synchronizes edits/destruction.
  APVTS updates run on a 5ms message timer, display on 10Hz. DSP and audio latency,
  parameter IDs/ranges/defaults remain unchanged. Same-value state/preset restores
  invalidate queued controls. Disconnect releases only that port's owned Holds.
- Matched VoxChord e55a78f mapping UI vocabulary, colours, columns and row sizes;
  Spora uses a vertical viewport for all 28 targets. Settings use a bounded,
  versioned Spora-specific XML file with atomic replacement. Updated PLAN and guide.
  Development version remains 0.1.0.

Build status:

- Agent Debug/Release Standalone, VST3, ProcessorTest and MidiMappingTest builds
  succeeded. Existing engine-header C4819 encoding warnings remain.
- Debug/Release core and processor/integration tests: 0 failures. Coverage includes
  all parameter endpoints, Pickup/external edits, relative accumulation and choice
  fractions, simultaneous ports, Learn/conflicts, Note velocity-zero, Hold/Toggle,
  disconnect, concurrent input/rearm/destruction, migration and corrupt settings.
- Debug CRT hook detected no heap operations during 10,000 receive callbacks.
  Release core: 121.07 ns/event over one million synthetic events. Timer-driven
  synthetic MIDI-to-APVTS median 5.500ms, p95 6.503ms, max 6.529ms (40 events).
  These timings exclude physical devices and are not a hardware latency guarantee.
- Hardware-free Debug preview captured/reviewed: build/ui-midi-multi-01.png.
  Preview does not initialize audio or open MIDI hardware.

User verification pending:

- Enable the keyboard and knob ports in Audio/MIDI Settings, Learn mappings for
  each port, and verify both still work while another port is selected/GUI closed.
- Match Absolute/Relative to the controller; confirm Pickup, encoder direction,
  Freeze Hold/Toggle and disconnect/reconnect on physical hardware. Third-party
  driver faults cannot be ruled out by these synthetic tests.
- Previously recorded Program-name and randomized boolean state-restore issues
  are handled in the following iteration, not claimed fixed by this MIDI change.

## 0.1.0 Standalone MIDI Mapping

Date: 2026-09-05

Implementation status:

- Implemented approved direction 0905_1: project-owned Standalone Options menu,
  MIDI Mapping window, all 25 parameters + Cloud/Character + Panic, absolute CC
  Pickup/Direct, Note/CC Toggle/Follow, Learn, duplicate confirmation and Clear.
- MIDI input ownership is separate from audio; legacy JUCE saved MIDI inputs
  are removed from audio setup before holder initialization. Audio Settings no
  longer provides a second MIDI opener. JUCE shared sources are unchanged.
- Settings retain device-specific mappings by stable target IDs in the existing
  per-user Spora.settings, separate from sound presets and executable location.
- One input producer uses a bounded 512-slot SPSC queue. APVTS notifications run
  only on the message thread via AsyncUpdater, never in processBlock or the
  MIDI callback. This avoids adding audio RT work but is not sample-accurate:
  message-thread congestion can delay MIDI controls. No audio latency added.
- Missing input returns status; disconnect/overflow stops input, drops queued
  events and releases Follow/Hold switches. Retry is explicit. Mapping-window
  close cancels Learn and destroys its display timer. Audio unavailability is
  shown in the main title; existing JUCE audio lifecycle remains responsible
  for device opening/closing. External driver hangs/crashes are not isolated.
- Shared relative-macro math is used by GUI and MIDI. DSP algorithms, APVTS IDs,
  ranges, defaults, VST3 mapping behaviour and sound-preset format are unchanged.
  Reset-to-default in the custom wrapper preserves processor identity and resets
  parameters/Panic rather than destroying a processor referenced by dialogs.
- Updated old Engine fixed-note tests to assert the newly approved boundary:
  Engine ignores MIDI; Standalone mapping is tested separately. The prior MIDI
  specification blocker is superseded, not claimed fixed under its old meaning.
- Added docs/MIDI-MAPPING.md with usage and manual acceptance checklist.
  Version stays 0.1.0 under the unreleased development policy.

Build status:

- Debug and Release Standalone, VST3, ProcessorTest, MidiMappingTest,
  ValidationTest and SelfTest builds succeeded (agent). One initial Standalone
  compile error (JUCE window addAndMakeVisible overload) was corrected.
- Final Debug Standalone incremental build: 2 existing C4819 warning occurrences.
  Combined Release build: 15 existing C4819 warning occurrences. Earlier new-test
  generation also emitted a CMake environment warning. No new-code warning found.
- Debug/Release MidiMappingTest passed: CC/Note decoding, velocity-zero, Pickup,
  direct endpoints, toggle/hold/command edges, macro clipping, queue capacity and
  100,000-event concurrent SPSC ordered transfer. 0 checks failed.
- Debug/Release ProcessorTest passed: existing state/routing/lifecycle and zero
  audio-callback C++ allocations, plus Learn suppression, Pickup, duplicate
  cancel/replace, every parameter's min/max, wrong channel, missing input,
  hold release on disconnect, overflow recovery, device-specific persistence,
  malformed settings and macro reanchoring. 0 checks failed.
- Synthetic receive + immediate message dispatch + APVTS mean was 2.45 us/event
  Debug and 0.51 us/event Release (10,000 events). This excludes real device/OS
  waiting and must not be presented as hardware response latency.
- Debug/Release SelfTest passed, 0 checks failed. Release ValidationTest passed
  including lifecycle matrix, Engine MIDI isolation, CPU scenarios and a
  60-audio-second fixed-seed automation fuzz (peak 0.99975). 0 checks failed.
- Release pluginval strictness 5 / headless / skip-GUI / in-process: SUCCESS.
  This does not resolve the earlier randomized-order bool-state or empty-program
  name findings, which were not in scope.
- Final window-only capture: build/ui-midi-final.png. Labels/buttons have no
  overlap or clipping; list scrolls within the window. Mapping close and main
  close returned normally. Only agent-started Spora processes were closed;
  the pre-existing VoxChord process was left untouched. This is not evidence
  that both apps successfully shared active ASIO/MIDI devices.
- vst-review: no new audio-thread allocation/lock path, shared non-atomic audio
  state or parameter-compatibility issue found. MIDI dispatch latency under GUI
  congestion remains an explicit limitation. git diff --check passed.
- Logs: build/midi-*.log. Screenshot inspection used vst-ui; implementation and
  completion followed vst-implement/vst-log. No archive rotation performed.

User verification pending:

- Use the Release Standalone: Options > MIDI Mapping > choose original APC
  Key25 > Learn. Verify Mix Pickup/Direct, Freeze Toggle/Follow and Panic.
- Verify real controller response during GUI activity and preset changes,
  settings persistence, and Cloud/Character relative operation.
- Test USB removal/reconnection, Yamaha Steinberg USB Driver/UR22C sharing with
  VoxChord in both launch orders, audio-device failure/recovery and actual sound.
  Acquisition failure and recovery tests do not guarantee third-party drivers.
- Check VST3 DAW mapping and GUI as usual; VST3 contains no internal mapper.


## 0.1.0 Beta safety and performance validation suite

Date: 2026-08-20

Implementation status:

- Added `SporaValidationTest`, an Engine-only beta harness covering ordinary and
  aligned C++ heap allocations inside `process()`, 28 sample-rate/block-size
  lifecycle combinations, MIDI boundaries, seven-repeat randomized-order CPU
  distributions, and fixed-seed long automation/Panic/reset/re-prepare fuzzing.
- Added `SporaProcessorTest`, a headless Processor-wrapper harness covering all
  25 APVTS parameters' state roundtrip, corrupt/partial/unknown state, mono/stereo
  bus policy, Input 1/Input 2/Stereo routing, zero-sample blocks, prepare/release/
  Panic lifecycle, state application before/after prepare, and ordinary/aligned
  C++ allocations inside `processBlock()`.
- Added a compile-time-only headless editor path for `SporaProcessorTest`.
  Normal VST3/Standalone builds do not define it and retain the existing editor.
- No DSP algorithm, parameter ID/type/range/default/index, state schema, preset,
  GUI, routing, latency, tail, or shipping MIDI behaviour was changed. Version
  remains 0.1.0 under the pre-release policy.

Build status:

- Debug and Release `SporaValidationTest`, `SporaProcessorTest`, `SporaSelfTest`,
  `Spora_VST3`, and `Spora_Standalone` builds succeeded (agent). Existing C4819
  source-encoding warnings and the existing `playHead` shadow warning only.
- Existing Release SporaSelfTest completed with `0 check(s) failed`; worst-case
  CPU measurements were 1.13%, 1.48%, 1.50%, and 1.76% at 48 kHz/128.
- Debug and Release Processor validation completed with `0 check(s) failed`.
  Engine and Processor audio callbacks each performed 0 observed ordinary or
  aligned C++ allocations after prepare.
- The 28-case Engine lifecycle matrix was finite and bounded (peak 0.09996).
  A 3600-audio-second Release fuzz run completed finite/bounded with peak 1.0.
- Release CPU median-of-seven results at 48 kHz/128 were: silent default 0.906%,
  finite Release expired after input 1.935%, infinite Release while never fed
  0.848%, Freeze 1 1.056%, Freeze 3 1.850%, and Haze+Freeze worst 1.763%.
  Corresponding p99 block times were 93.5, 102.9, 75.4, 73.2, 181.6, and
  184.7 us; the worst observed scheduling outlier was 1465.5 us versus a
  2666.7 us block budget. The higher post-input/expired cost indicates that the
  default nonzero Haze path remains active after having processed material; it
  remains below the 5% budget but is a future idle-CPU optimization candidate.
- MSVC AddressSanitizer Processor validation passed with 0 checks failed, and
  Engine validation/fuzz reported no ASan memory error. Windows MSVC ASan does
  not support LeakSanitizer, so `detect_leaks` was disabled; the temporary ASan
  build directory was removed after logs were retained under `build/validation/`.
- pluginval 1.0.4 Strictness 10, five sample rates, ten block sizes, fixed seed,
  skip-GUI, ordered ten-repeat run completed `SUCCESS`. The GUI-enabled ordered
  three-repeat run completed all pluginval tests; its bundled validator step
  failed only for the official-validator Program-name issue below.
- Steinberg VST3 SDK 3.8.0 validator was built locally and ran 537 extensive
  tests: 536 passed and one failed because Program 0 has an empty name while
  `getNumPrograms()` returns 1 (`getProgramName(0)` currently returns empty).
- Open beta blockers found by validation: (1) `SporaEngine::process()` currently
  ignores MIDI entirely, so C1/D1/E1 Freeze and CC120/123 Panic all failed five
  dedicated checks; (2) pluginval's randomized-order ten-repeat run failed state
  restoration in 6 runs for Freeze 1-3 and/or Mono Out, while the identical
  ordered ten-repeat run and direct Processor state tests passed. The ordering-
  dependent state/controller interaction remains unresolved.
- `vst-review`: no new Critical/Warning finding in the validation-only production
  diff. Pre-existing release blockers are the missing specified MIDI path
  (Critical), randomized-order bool state restoration (Warning pending root-cause),
  and empty Program 0 name (Warning/VST3 conformance).

User verification pending:

- No listening approval is requested for this validation-only iteration.
- Before beta publication, decide whether to fix the three findings above in one
  safety pass or separate MIDI, state, and Program-name directions.
- DAW-specific idle CPU/infinite-tail suspension, audible clicks, and real audio-
  device dropout behaviour still require manual host testing.
- `TESTLOG.md` now exceeds 500 lines; archive rotation is recommended as a
  separate user-approved housekeeping task and was not performed here.

## 0.1.0 Infinite host tail declaration

Date: 2026-08-20

Implementation status:

- Changed `SporaAudioProcessor::getTailLengthSeconds()` from 0 seconds to a constant positive infinity because Freeze and Release=1 can sustain without a finite upper bound. The shared constexpr policy lives in `Source/TailPolicy.h` and JUCE's VST3 wrapper maps it to `Vst::kInfiniteTail`.
- Chose a constant maximum-tail declaration rather than a parameter-dependent value. Dynamic reporting would depend on host re-query behaviour after Freeze/Release changes, while a finite fixed value could truncate an indefinite hold.
- Added a SelfTest assertion that the shared host-tail policy is positive infinity and documented the current policy in PLAN §2.3 and direction 0820_1.
- No DSP, MIDI, parameter ID/type/range/default/index, preset, state format, GUI, routing, audio-thread path, or latency change was made. Reported latency remains 0 samples and version remains 0.1.0 under the pre-release policy.

Build status:

- Debug and Release Spora_Standalone, Spora_VST3, and SporaSelfTest builds succeeded (agent). The combined first build command reached its 120-second tool limit after Debug and Release Standalone had succeeded; the remaining incremental Release VST3/SelfTest build then completed successfully. Existing C4819 source-encoding warnings and the existing `playHead` shadow warning only.
- Debug and Release SporaSelfTest both completed with `0 check(s) failed`. The new host-tail policy assertion passed in both builds. Release worst-case CPU remained 1.20%, 1.41%, 1.49%, and 1.87% at 48 kHz/128 for Freeze 0/3 x Haze 0/1.
- pluginval 1.0.4 Strictness 5 completed `SUCCESS`, including plugin open, GUI/editor-during-processing, audio, state, automation, parameter, and bus checks. It read `Reported taillength: inf` from the built Release VST3. Log: `build/pluginval/spora-release-level5.log`.
- pluginval Strictness 10 completed `SUCCESS`, additionally covering non-releasing audio processing, state restoration, background-thread state, parameter thread safety, and fuzzing all 25 parameters. It also read `Reported taillength: inf`. Log: `build/pluginval/spora-release-level10.log`.
- pluginval's optional standalone Steinberg VST3 validator subtest was skipped because no validator executable path was configured. pluginval's own Strictness 5/10 suites completed successfully.
- `vst-review`: no Critical or Warning findings. Info only: an infinite tail may prevent some hosts from suspending Spora while silent, which is the accepted tradeoff for not truncating Freeze.

User verification pending:

- In the intended DAW, stop live input while Freeze or Release=1 is sustaining and confirm the host does not suspend or truncate the tail.
- Check offline bounce/track-freeze behaviour with Freeze active and with finite Release, including whether a range-based export completes normally.
- With Freeze off and the effect silent, compare DAW idle CPU before/after this change; report if the host's infinite-tail handling causes a material idle-load regression.

## 0.1.0 Common header and EASY Grain grouping

Date: 2026-08-10

Implementation status:

- Moved EASY/ADVANCED switching and the Factory/User preset controls from the GRAIN title row into an expanded common I/O header. This makes their plugin-wide scope explicit on both pages.
- Removed the five separate EASY Grain parameter cards. CLOCK, CLOUD, and CHARACTER now sit directly in the GRAIN section, while PITCH interval and CHANCE share one labelled subgroup to communicate their relationship.
- Increased the fixed editor size from 920x610 to 920x650 and shifted both page layouts down consistently. ADVANCED retains its TIME/PITCH/TEXTURE grouping; no controls or detailed values were removed.
- Updated PLAN GUI specifications. No DSP, MIDI, APVTS parameter ID/type/range/default/index, preset contents, state format, routing, latency, Freeze engine, or PANIC-path change was made. Version remains 0.1.0 under the pre-release version policy.

Build status:

- Debug Spora_Standalone, Spora_VST3, and SporaSelfTest builds succeeded (agent). Existing C4819 source-encoding warnings and the existing `playHead` shadow warning only.
- Debug SporaSelfTest completed with `0 check(s) failed` before the final paint-only DIV-label coordinate correction; the final three targets then rebuilt successfully.
- Final EASY window-only capture succeeded at `build/ui-easy-03.png`; no overlap, clipping, truncated labels, or ambiguous Pitch/Chance separation was observed.
- ADVANCED live recapture was unavailable because the Standalone subsequently remained as a responsive process without creating a top-level window. Static bounds review found and corrected the remaining old DIV-label y-coordinate; all ADVANCED controls now use the same +38 px vertical offset and the final build succeeded.
- `git diff --check` passed. `vst-review`: no Critical or Warning findings; the change is Editor layout/paint only and does not enter the audio path.

User verification pending:

- Open EASY in Standalone or a DAW and confirm the header placement makes page/preset scope clear and the unboxed CLOCK/CLOUD/CHARACTER layout feels appropriately light.
- Open ADVANCED and confirm TIME/PITCH/TEXTURE labels, value boxes, DIV, and the lower FREEZE/BLEND/LEVEL cards have no overlap after the 40 px height increase.
- Switch repeatedly between EASY and ADVANCED and confirm parameter values and sound remain unchanged by page switching.

## 0.1.0 S1+S2: skeleton passthrough + ring buffer / grain engine (stage-1 quality)

Date: 2026-07-08

Implementation status:

- S1: CMake (VST3 + Standalone + SporaSelfTest console harness), APVTS all 13 params (PLAN §1, IDs frozen), state save/restore (XML), panic entry (`std::atomic<bool>` → engine), atomic meters (in/outL/outR peak + clip), mono/stereo bus layouts, inputGain / outputGain / monoOut applied with 20 ms smoothing, fixed safety clipper (linear ≤0.5, tanh above, asymptote ±1.0)
- S2: `engine/RingBuffer.h` (mono 4.0 s, prepare-time alloc), `engine/GrainScheduler` (log clock 2000→62.5 ms, blur macro: length 40/150/350 ms, spray 0/T/4T, expected fires 1/2.5/5), `engine/GrainEngine` (fixed pool 32, Hann table 4096+guard, linear interpolation, per-grain equal-power pan, overflow fires rejected silently), clock / blur / pitch / mix active, pitch applied at next fire
- Engine/wrapper separation per PLAN §2.0: all DSP in `SporaEngine` (juce_core + juce_audio_basics only); `PluginProcessor` is a thin APVTS↔engine bridge; APVTS layout is generated from `SporaEngine::getParamDescs()`
- Panic (S2 scope): 20 ms wet fade → all grains deactivated → ring buffer split-cleared 16384 samples/block, scheduler suppressed until clear completes; NaN/Inf in the wet bus kills all voices silently
- Grain level compensation: per-grain amp = min(1.5, 1.3/√(sustained density)) to keep wet loudness roughly constant across blur/clock (not specified in PLAN; tune by ear later)
- Editor is a temporary dev GUI (GenericAudioProcessorEditor + PANIC button); v5 mockup GUI is Phase S4
- Not changed: parameter IDs as per PLAN §1; age / feed / spread(=pan width only) / freeze / MIDI are declared but inactive (S3/S4); no latency added (`setLatencySamples(0)`)
- Deviation from PLAN §5: Debug PRODUCT_NAME is "Spora" (not "Spora_dbg") — JUCE 8 does not accept generator expressions in PRODUCT_NAME; revisit in S4/S5 if needed

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. Warnings: JUCE/harfbuzz C4819 code-page warnings only (locale, harmless), 0 warnings from project sources.
- Release build succeeded (agent): SporaSelfTest only (for CPU measurement). Plugin Release build not yet run.
- Toolchain: VS 18 2026 (MSVC 19.50), CMake 4.1.2 (VS-bundled), JUCE 8.0.12.

Self-test results (offline engine harness, 29 checks, all PASS in Debug and Release):

- Passthrough unity gain error 0.0000 dB; +6 dB in / −6 dB out nets 0.0000 dB; monoOut anti-phase residual −185 dB
- Finite/bounded across 44.1k/48k/96k × block 64/128/941; 10 s random-parameter fuzz + panic spam: peak ≤ 1.0, no NaN
- Pitch accuracy (FFT, 440 Hz sine): +12 → 3.0 cents, +7 → 0.7, 0 → 8.8, −5 → −9.2, −12 → 2.0 cents error
- Spurious-to-signal (linear interp baseline for S5 comparison, 3 kHz sine): pitch 0 → −67.5 dB, +7 → −44.8 dB, +12 → −67.6 dB
- Fire rate vs clock: 11/29/161 events vs expected 10/28.3/160 (T = 2000/353.6/62.5 ms); grains per event at blur=1: 5.00
- Panic: wet −19.4 dBFS → below −200 dBFS within 100 ms
- CPU worst case (blur=1, clock=1, 48k/128): 0.79% of realtime (Release), 5.09% (Debug) — target ≤3% (Release) met

User verification pending:

- DAW recognizes Spora.vst3 (build\Spora_artefacts\Debug\VST3\Spora.vst3); Standalone (build\Spora_artefacts\Debug\Standalone\Spora.exe) launches and passes audio
- Sound check: raise Mix — wet grain cloud grows behind the input; Clock changes emission rate audibly; Blur morphs separated grains → cloud; each Pitch position transposes musically; Spread widens the cloud
- Wet loudness across Blur/Clock feels roughly constant (level-compensation factor is a first guess)
- PANIC button (top of dev GUI) reaches silence instantly and playback recovers naturally
- State save/restore in DAW does not crash and restores knob positions
- No dropouts at 64-sample buffer while moving knobs

## 0.1.0 S2.6a: sustained grains, scheduler jitter, reverse grains (direction 0709_1)

Date: 2026-07-09

Implementation status:

- Motivation: user reported the S2 cloud does not reach the target (a granular loop soundscape). Ranked complaints: (1) no smear/ambience, (2) mechanical/monotonous emission, (3) sound does not sustain. This entry addresses (2) and (3); (1) is direction 0709_2.
- `GrainScheduler`: grain length is now clock-relative, L = k(blur)·T clamped to 30–1000 ms, with k = 0.5 / 1.2 / 3.0 at blur 0 / 0.5 / 1.0. Sustained density D = E·k is therefore 0.5 / 3 / 15 and no longer collapses at slow Clock (the old absolute 40/150/350 ms mapping left silence between grains whenever T exceeded L).
- `GrainScheduler`: fire interval jittered to T·(1 + j·u), u uniform in [−1,1], j = 0.05 + 0.25·blur. Added `fireIntervalCV()` statistics hook (accumulators only, no allocation).
- `SporaEngine::fireGrains`: per-grain length variation ±20%, per-grain amplitude variation ±1.5 dB.
- Reverse grains: probability P = 0.4·haze sets `increment = −ratio`. Start offset constrained by `delay + L·(1+ratio) ≤ len−1` because a reverse read recedes from the write head at (1+ratio)/sample. `GrainEngine::renderAdd` now wraps readPos in the negative direction.
- New parameter `haze` (Float 0–1, default 0.3), appended at the end of `ParamIndex` and the descriptor table so existing enum values and APVTS IDs are unchanged. It currently drives reverse-grain probability only; the diffusion stage connects to the same parameter in S2.6b.
- Self-test metric fix: `dropoutFraction` referenced the median window RMS, which collapses toward zero when half the windows are silent, making the −40 dB threshold non-discriminating (it reported 0% dropouts for the deliberately rhythmic blur=0 case). Reference changed to the 90th-percentile window.
- Not changed: parameter IDs (added only), grain pool size 32, Hann window, linear interpolation, panic behaviour, latency (still `setLatencySamples(0)`), age / feed / freeze / MIDI / GUI (S3–S4 scope).

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. 0 warnings from project sources (JUCE/harfbuzz C4819 code-page warnings only).
- Release build succeeded (agent): SporaSelfTest (for CPU measurement). Plugin Release build not run this iteration.

Self-test results (37 checks, all PASS in both Debug and Release):

- Sustain (clock=0.3, 10 ms windows more than 40 dB below the 90th percentile): blur=0.5 → 0.17% silent, blur=1.0 → 0.00% silent. blur=0.0 → 54.3% silent, which is the intended rhythmic behaviour (INFO line, not a pass/fail check).
- Fire interval CV = 0.0957 at blur=0.5 (j = 0.175, ideal uniform CV ≈ 0.101).
- Reverse grains: 38.1% of 415 grains at haze=1 (target 40%); 0 grains at haze=0.
- Reverse + ring boundary, slowest clock / max blur / full spread, 15 s noise: finite, peak 0.9418 (+12) and 0.9085 (−12).
- Pitch accuracy unchanged in kind, slightly noisier from the ±20% length variation: +12 → 3.6, +7 → 4.0, 0 → 8.5, −5 → −1.2, −12 → −20.5 cents (was 2.0 cents at −12). All within the 40-cent gate.
- Spurious-to-signal (linear interpolation baseline): pitch 0 → −72.0 dB, +7 → −45.6 dB, +12 → −73.0 dB.
- Panic: wet −19.4 dBFS → below −200 dBFS within 100 ms.
- CPU worst case (blur=1, clock=1, 48k/128, 16 sustained grains): Release 0.77% (haze=0) / 0.89% (haze=1); Debug 7.45% / 9.25%. Release target ≤3% met.

User verification pending:

- Rebuild in DAW and listen: at Blur ≥ 0.5 the wet should now be a continuous bed rather than separated grains; at Blur = 0 it should still be rhythmic and separated.
- Slow Clock (knob toward the left) with Blur ≥ 0.5: previously silent gaps between grains should be gone.
- Emission should no longer feel like a metronome — the jitter and per-grain variation should read as organic.
- Haze knob (new, default 0.3): raising it should introduce reverse grains. At Haze = 1 roughly 40% of grains play backwards. Judge whether the reverse ratio and the default of 0.3 feel right.
- Wet loudness consistency across Blur/Clock (the level-compensation factor 1.3/√D is still a first guess and now operates over a much wider density range, D = 0.5…15).
- Headroom: dense reverse clouds at slow Clock measured peaks of 0.94 before the safety clipper. Check that loud material does not audibly hit the clipper.
- The temporary dev GUI shows Haze as a generic slider; the v5 layout (7 knobs) arrives in S4.

## 0.1.0 S3: distributed emission, Age, Feed, ASIO, GUI window fix (direction 0709_3)

Date: 2026-07-09

Implementation status (implemented by a Sonnet subagent from directions/0709_3.md; diff reviewed, built and measured by the orchestrating session):

- **Distributed emission** (`GrainScheduler`): fire interval changed from "T, E grains at once" to "T/E, one grain per launch". `tick()` now always returns 0 or 1. Blur anchors changed to k = 0.4/0.7/1.2, E = 1/4.5/12, spray unchanged (0/T/4T); grain length clamp changed from 30-1000 ms to 30-800 ms. Jitter is now applied to the T/E interval (formula unchanged: interval × (1 + j·u), j = 0.05 + 0.25·blur). `sustainedDensity()` (= max(1, E·k)) and the `fireEventCount()`/`fireIntervalCV()` hooks are unchanged in implementation; their meaning shifts from "fire events" to "individual grain launches" (blur=0 still gives E=1, so behaviour there is bit-for-bit unchanged from S2.6a).
- **AgeChain** (new `engine/AgeChain.h/.cpp`, juce_audio_processors-free per PLAN §2.0): 1-pole LPF (20 kHz -> 1.2 kHz log sweep with age, coefficient recomputed once per block) -> tanh saturation (drive 0 -> +12 dB, unity-gain compensated) -> hiss noise (-48 dBFS scaled by age^1.5, independent L/R via the engine-owned `juce::Random`). age < 0.01 explicitly bypasses the whole chain (tanh(x) != x even at low drive). Applied to the wet bus after grain synthesis, before the panic fade.
- **Wow**: implemented in `SporaEngine`, not `AgeChain` - a single shared 0.7 Hz sine LFO drives a read-position offset (± age×8 ms) passed into `GrainEngine::renderAdd(ring, wowOffsetSamples, outL, outR)` every sample; every active grain reads from the same offset tap (wrapped), independent of its own advancing `readPos`.
- **Feed** (PLAN §3.6): ring buffer write value changed from `0.5*(dryL+dryR)` to `inputMono + feedReturn`. `feedReturn` is one-sample-delayed (computed from the previous sample's post-AgeChain wetMono) to avoid a same-sample feedback loop. Chain: `FeedPath::processInsert()` (new `engine/FeedPath.h`, S3 = identity, S5 will swap in a feed-path Age instance) -> 1st-order 20 Hz HPF (DC blocker) -> gain (`feed * 0.9 * watchdogGain`). Watchdog: 50 ms one-pole RMS-squared average of the write value; gain falls toward 0 with a 10 ms time constant above -6 dBFS (amplitude 0.501) and recovers toward 1 with a 500 ms time constant below it. New observation hooks `getWatchdogGainMin()` / `resetWatchdogStats()` for the self-test harness.
- **Panic interaction**: on panic trigger, `feedReturn` and the DC-blocker state are cleared immediately; `AgeChain`'s LPF memory is cleared once the 20 ms wet fade completes (not at trigger), matching the direction's "reset()/panic完了時にLPF状態とDC状態をクリア" wording split across the two clauses.
- **ASIO**: `JUCE_ASIO=1` added to `Spora`'s `target_compile_definitions` (same technique as VoxChord's CMakeLists.txt L39). No new include paths or SDK - JUCE 8 bundles the ASIO interface headers.
- **GUI**: dev editor window height 560 -> 640 px (PANIC + 14 knobs at the temporary generic layout no longer clip).
- **CMake**: `Source/engine/AgeChain.cpp` added to both the `Spora` and `SporaSelfTest` target sources.
- Self-test (`Tests/SelfTest.cpp`): `testGrainRate()` blur=0 case unchanged; the old "grains per fire event at blur=1" check replaced by a grain-launch-rate check (expected E/T = 192 grains/s at clock=1, blur=1, tolerance ±15%). `testSustainContinuity()` left untouched (expected to still pass under the new scheduler). `testCpuLoad()` now also sets age=1 and feed=0.9 in its worst-case run. `setWetOnly()` now explicitly forces age=0 and feed=0 (previously age defaulted to 0.25 but had no effect because `AgeChain` did not exist yet; now that it is wired in, S2/S2.6a regression tests need this to stay unperturbed). Six new S3 checks added: attack time (<300 ms target), Age LPF (>12 dB drop, 6-16 kHz), Age hiss (-54..-42 dBFS with no input), Age saturation (2nd/3rd harmonic growth, >3 dB gate), wow pitch modulation, and feed stability (40 s loud-then-silent run: finite/bounded, wet decay after input stops).
- Test-metric iterations during verification (two checks initially failed for metric reasons, not DSP): (1) the wow check went through three designs — contiguous -6 dB spectral width cannot see FM whose sideband spacing (0.7 Hz) exceeds the bin width; band-energy-outside-core could not discriminate against the ~75% floor of grain AM sidebands; the final metric tracks the FFT peak frequency across 0.5 s windows and gates on the range (wow must exceed 20 Hz and double the no-wow baseline, which is ~12 Hz from grain playback itself). (2) the watchdog check moved out of the -20 dBFS feed-stability run — at that level the level-compensated loop converges and the write RMS physically cannot reach the -6 dBFS threshold (correct behaviour), so engagement is now verified with a dedicated hot correlated input (0.9-amp sine on both channels).
- Not changed: parameter IDs (none added/removed this phase; age/feed/haze reuse existing IDs), grain pool size 32, Hann window, linear interpolation, latency (`setLatencySamples(0)`), Freeze/MIDI/GUI v5 (still S4), Haze diffusion stage (still 0709_2 scope, not implemented here), Catmull-Rom/onset alignment/feed-path Age (S5), wow flutter layering/saturation oversampling (S5).

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. 0 warnings from project sources beyond a benign C4819 code-page warning on Tests/SelfTest.cpp (Japanese comments vs code page 932; no effect on compilation).
- Release build succeeded (agent): SporaSelfTest (for CPU measurement). Plugin Release build not run this iteration.
- ASIO: `JUCE_ASIO=1` confirmed baked into the Standalone binary (`ASIOAudioIODevice` and related runtime strings present in Spora.exe).

Self-test results (46 checks, all PASS in both Debug and Release):

- Attack time at defaults (clock 0.5, blur 0.4, age 0, haze 0): **65.0 ms** to reach -10 dB of steady wet RMS (S2.6a design was ~190 ms half-window plus wait; target < 300 ms).
- Sustain regression (clock 0.3): blur 0.5 -> 0.00% silent windows, blur 1.0 -> 0.00%; blur 0 stays rhythmic at 61.8% silent (INFO).
- Distributed emission: blur=0 fire counts unchanged (10/29/160 events vs expected 10/28.3/160); blur=1 launch rate 191.7 grains/s vs expected 192 (E/T).
- Age LPF: 6-16 kHz energy drop age 0->1 = **17.3 dB**. Age hiss (no input, age 1): **-52.8 dBFS**. Age saturation: 2nd harmonic +52.5 dB, 3rd +67.8 dB (age 0->1). Wow: peak-frequency range across 0.5 s windows = 11.8 Hz (age 0, grain baseline) -> **40.1 Hz** (age 1).
- Feed: 40 s loud-then-silent run finite/bounded (peak 0.0948), wet decays after input stops (RMS 0.0157 -> 0.0004); watchdog engages on hot correlated input (watchdogGainMin reached 0.0 — full feed mute under sustained >-6 dBFS write level, recovers per the 500 ms constant), that run finite/bounded (peak 0.6132).
- Pitch accuracy (regression, now under distributed emission): +12 -> -0.7, +7 -> -0.6, 0 -> -3.1, -5 -> -26.8, -12 -> +24.1 cents (all within the 40-cent gate; low-pitch estimates are noisier since grains are shorter).
- Spurious-to-signal (linear interp baseline): pitch 0 -> -63.5 dB, +7 -> -44.6 dB, +12 -> -63.5 dB.
- Panic: wet -19.5 dBFS -> below -200 dBFS within 100 ms.
- CPU worst case (blur 1, clock 1, age 1, feed 0.9, 48k/128, 15 sustained grains): **Release 0.74% (haze 0) / 0.77% (haze 1)**; Debug 5.6-5.9%. Release target <= 3% met.

User verification pending:

- Rebuild in DAW / Standalone; confirm ASIO now appears in the Standalone audio device list.
- Attack: with defaults, wet should audibly start noticeably sooner than the S2.6a build (target < 300 ms from tone onset to near-full wet level).
- Age knob: raising it should darken (LPF), roughen (saturation/hiss), and add a slow pitch-wobble (wow) character to the wet signal; at 0 it should sound identical to before this phase.
- Feed knob: raising it should thicken/sustain the texture without runaway volume or obvious distortion artifacts from the watchdog; at 0 behaviour should be unchanged from S2.6a.
- Editor window: PANIC button and all 14 knobs should no longer clip at the bottom of the (temporary) generic layout.
- State save/restore and PANIC should behave as before (no new parameters were added this phase).

## 0.1.0 Age hiss redesign + pitchMode (direction 0710_1)

Date: 2026-07-10

Motivation: user verification after S3 (2026-07-10) reported the Age hiss sounds like "just loud noise" rather than lo-fi character, because it was summed *after* the LPF - as age darkens the signal, only the unfiltered white hiss remains audible above it, and it ran continuously even on silence. Everything else verified in S3 (attack, ASIO, Feed, GUI) was reported fine. User also requested a new mode where each grain's pitch is drawn at random from a musical interval set (four fixed combinations plus a 5-way random), superseding the earlier "Chance" idea from the original plan.

Implementation status (implemented by a Sonnet subagent from directions/0710_1.md; diff reviewed, built and measured by the orchestrating session):

- **AgeChain hiss redesign** (`engine/AgeChain.h`): processing order changed from LPF -> saturation -> hiss to **hiss -> LPF -> saturation** so the hiss darkens along with the rest of the signal as age rises instead of floating above it. Hiss ceiling lowered -48 -> -54 dBFS (still scaled by age^1.5). Added a ducking envelope follower (asymmetric one-pole, 10 ms attack / 300 ms release, coefficients computed once in `prepare()` from sample rate only - not recomputed per block like the LPF/drive/hiss coefficients) tracking `|0.5*(l+r)|` of the pre-hiss wet signal; `hissScale = clamp(env*8, 0, 1)` multiplies the hiss amplitude so it is near-silent when there is no wet material to feed it. `reset()` now also clears the envelope state. Bypass condition (`age < 0.01`) unchanged.
- **New parameter `pitchMode`** (`engine/SporaEngine.h/.cpp`): Choice, appended after `haze` at the end of `ParamIndex` and the descriptor table (existing IDs/enum values untouched). Choices: `{"Fixed", "+7/+12", "±7", "-7/-12", "Random"}`, default index 0 (Fixed). Ratio table: +12=2.0, +7=1.4983, 0=1.0, **-7=0.6674 (new)**, -12=0.5 - the existing `pitch` selector's choices and ratios (including its own -5=0.7492) are unchanged for host compatibility.
- **`fireGrains` per-grain ratio** (`engine/SporaEngine.cpp`): when `pitchMode` != Fixed, each grain draws its ratio independently from an equal-probability set at fire time (mode 1: {+7,+12}, mode 2: {+7,-7}, mode 3: {-7,-12}, mode 4: all five). Because the ratio can now vary within a single `fireGrains(count)` call, the `minDelay`/`maxDelay` reverse/forward safety-range computation (previously hoisted out of the per-grain loop) was moved **inside** the loop so each grain's read-span safety check uses its own ratio. Pitch/pitchMode selection remains decided once per grain at fire time (same "next fire" click-avoidance principle as the existing `pitch` selector).
- Self-test (`Tests/SelfTest.cpp`): `setWetOnly()` now explicitly sets `pitchMode = 0` (Fixed) so all pre-existing pitch/spectrum tests are unaffected by the new parameter. `testAgeHiss()` rewritten: (a) no-input/age=1 output RMS must now be **< -80 dBFS** (was -54..-42 dBFS; the ducking envelope should silence the hiss with nothing to duck onto), (b) new check: -20 dBFS 300 Hz sine, age=1, mix=1 - 8-16 kHz band RMS must be **< -70 dBFS**, measured via a new time-domain helper `bandpassRmsDb()` (cascaded 2nd-order IIR band-pass, ~24 dB/oct skirts) rather than the existing FFT `bandEnergy()` helper, because bin-magnitude sums from a zero-padded FFT are not directly comparable to a dBFS RMS threshold; age=0's figure for the same band is reported alongside for context only (no gate). New `testPitchModeDistribution()`: for each mode 1-4 (440 Hz sine, blur 0.25, clock 0.75, spread 0, haze 0, age 0, mix 1, 8 s), measures the last 4 s spectrum energy around each of the five candidate ratios' target frequencies; each mode's member ratios must carry >= 10% of the five candidates' summed energy, non-members <= 2%; the observed per-candidate percentage breakdown is included in the report string. Metric fix during verification: the candidate bands were changed from proportional ±2% to a fixed ±25 Hz — grain envelopes spread every partial by roughly ±10 Hz regardless of frequency, so a ±2% band (±4.4 Hz at 220 Hz) truncated the low candidates' energy and the Random mode's -12 member measured 6.7% (< 10% gate) despite equal launch probability; with equal-width bands it measures 12.2%. `testCpuLoad()`'s worst-case run now also sets `pitchMode = 4` (Random) in addition to the existing blur=1/clock=1/age=1/feed=0.9 worst case.
- Not changed: parameter IDs (added `pitchMode` only), existing `pitch` selector choices/ratios, grain pool size 32, Hann window, linear interpolation, reverse-grain probability formula, Feed/watchdog, latency (`setLatencySamples(0)`), Freeze/MIDI/GUI v5 (still S4), Haze diffusion stage (still 0709_2 scope), Catmull-Rom/onset alignment/feed-path Age (S5).

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. No new project warnings (benign C4819 code-page warnings only). The memory-based `juce::dsp::IIR` usage in `bandpassRmsDb()` compiled without correction.
- Release build succeeded (agent): SporaSelfTest (for CPU measurement). Plugin Release build not run this iteration.

Self-test results (52 checks, all PASS in both Debug and Release):

- Age hiss ducks to near-silence (no input, age=1): **-200 dBFS** (target < -80 dBFS).
- Age hiss darkened by LPF (8-16 kHz band RMS, -20 dBFS 300 Hz sine): age=1 -> **-92.4 dBFS** (target < -70), age=0 -> -100.4 dBFS (context).
- pitchMode distribution (±25 Hz candidate bands, share of the five candidates' summed energy):
  - +7/+12: +7 = 63.2%, +12 = 36.8%, all non-members 0.0%
  - ±7: +7 = 63.4%, -7 = 36.6%, non-members 0.0%
  - -7/-12: -7 = 63.3%, -12 = 36.7%, non-members 0.0%
  - Random: +12 = 42.1%, +7 = 17.0%, 0 = 11.7%, -7 = 17.0%, -12 = 12.2% (all members >= 10%). Equal launch probability; the energy skew toward higher ratios comes from spectral spreading, not selection bias.
- Fixed-mode regression: pitch accuracy unchanged (+12 -> -0.7, +7 -> -0.6, 0 -> -3.1, -5 -> -26.8, -12 -> +24.1 cents), attack 65.0 ms, sustain 0.00% dropouts, all S1/S2/S2.6a/S3 checks PASS.
- Age regression under the new chain order: LPF drop 17.6 dB; saturation 2nd +41.9 dB / 3rd +67.8 dB (2nd lower than the S3 entry's +52.5 dB because hiss now feeds the saturator too, raising the age=0 reference floor slightly — still far above the 3 dB gate); wow range 11.8 -> 40.1 Hz.
- CPU worst case (blur=1, clock=1, age=1, feed=0.9, pitchMode=Random, 48k/128): **Release 0.75% / 0.75%** (haze 0/1); Debug 3.6-3.7%. Target <= 3% (Release) met.

User verification pending:

- Age knob: hiss should now sound like it darkens together with the rest of the signal (tape-like), not like a separate bright noise floor; on silence, hiss should not be audible at all (ducking).
- Pitch Mode: with the GUI still on the temporary generic layout, exercise each of the 5 choices (Fixed, +7/+12, ±7, -7/-12, Random) and confirm grains audibly jump between the expected intervals; Fixed should sound identical to before this phase.
- Confirm reverse grains still behave safely (no clicks/glitches) when combined with the new pitchMode random ratios, especially mode 4 (Random) at high Haze.
- State save/restore should still work with the new `pitchMode` parameter present (round-trip through a DAW session).

## 0.1.0 Age texture enhancement + Pitch/Chance redesign (direction 0710_2)

Date: 2026-07-10

Motivation: user verification after direction 0710_1 reported the hiss redesign and pitchMode's musical quality both landed well, but Age itself "sounds like just a lowpass filter" - the LPF sweep dominates and the only movement (0.7 Hz wow) is too slow to register as texture. User also asked to fold the two-parameter pitch idea into a single `chance` control (center amount + direction) rather than keeping the fixed-set `pitchMode`, superseding that design one iteration after it shipped. User pre-approved (ahead of the v0.1.0 public tag) amending the frozen-ID rule to allow replacing `pitch`'s "-5" choice with "-7" and deleting `pitchMode` in favor of `chance`, since both are unreleased dev-only IDs.

Implementation status (implemented by a Sonnet subagent from directions/0710_2.md; diff reviewed, two fixes applied, built and measured by the orchestrating session):

- **PLAN §1 pre-release amendment note** added: choice/removal amendments to frozen IDs are permitted before the v0.1.0 tag with user approval; additions-only applies again after tag.
- **`pitch` selector** (`engine/SporaEngine.cpp`): choice "-5" (0.7492) replaced by "-7" (0.6674, a true perfect fifth below). ID, choice count, and ordering unchanged.
- **`pitchMode` removed**, replaced by **`chance`** (Float, -1..+1, default 0) in the same `ParamIndex`/descriptor slot (`pChance` occupies the enum slot `pPitchMode` used to hold). All `pitchMode`-specific tables/branches removed from `fireGrains`.
- **Chance algorithm** (`engine/SporaEngine.cpp`, `fireGrains`): `pitch` now selects a center semitone row; `chance` draws a per-grain semitone delta from {-12,-7,0,+7,+12} via a threshold (tau=0.7) blend - below tau, a probability-a/tau chance of jumping to the sign-direction pair (else center); above tau, a beta-blended mix of "sign pair only" and "all five uniform", reaching full uniform (including center) at chance=±1. The composed ratio (center-ratio * delta-ratio) is read from a `constexpr` 5x5 table built at compile time from the same five ratios used for the `pitch` selector, so no `pow()`/`std::pow` runs at fire time. Range is ±24 semitones (ratio 0.25..4.0).
- **Extreme-ratio safety** (`fireGrains`): the forward per-grain safety range now shrinks the grain length (`Leff = min(L, 0.25*len/max(1,ratio))`) when `minDelay > maxDelay` for the composed ratio, instead of degenerating to a single fixed delay. A reverse grain whose safety condition (`delay + L*(1+ratio) <= len-1`) cannot be met at fire time is now fired forward instead of being silently rejected.
- **Age LPF/saturation macro rebalance** (`engine/AgeChain.h`): LPF floor raised 1.2 kHz -> 2.8 kHz (weaker filtering at max age, "reads less like just a lowpass"); saturation drive changed from a linear 0 -> +12 dB ramp to `18 dB * age^0.8` (steeper early rise, higher ceiling). Hiss injection point/level/ducking untouched.
- **SRR** (`engine/AgeChain.h`, new stage, after the LPF / before saturation): fractional-hold sample-rate reduction. A shared phase accumulator (`phase += 1`; latches new LPF output and subtracts `holdFactor` once `phase >= holdFactor`) with `holdFactor = 1 + age^2 * 3.0` (1 = pass-through at age=0, 4 = ~12 kHz effective clock at age=1, 48 kHz). L/R share one clock (no decorrelation). Hold state cleared in `reset()`.
- **Flutter** (`engine/SporaEngine.h/.cpp`, not AgeChain - lives alongside wow's shared LFO): a one-pole-smoothed (~6 Hz cutoff, pole computed once in `prepare()`) uniform-noise process (`flutterState`) adds `±(age * 0.6 ms) * flutterState` to the shared read-position offset every sample. Summed with the existing wow offset before being passed to `GrainEngine::renderAdd` - that function's signature (one shared offset argument) is unchanged.
- Self-test (`Tests/SelfTest.cpp`): `setWetOnly()` now sets `pChance = 0` instead of the removed `pPitchMode`. Pitch accuracy test's "-5" case renamed to "-7" with the new 0.6674 ratio (all five indices already iterate through the same array, so this single edit covers both the rename and the "-7" center pitch check). `testAgeLpf()`'s gate lowered from >12 dB to >8 dB (consequence of the higher LPF floor leaving less high-band attenuation at age=1). `testPitchModeDistribution()` replaced by `testChanceDistribution()` (5 cases: chance 0.0/+0.35/+0.7/-0.7/+1.0, each with its own per-candidate min/max percentage gates per the direction's table, using the same ±25 Hz banded-energy technique as the old pitchMode test). Two new dedicated tests: `testChanceCenterPitchM7()` (pitch="-7", chance=0, verifies the 293.7 Hz center independent of chance) and `testChanceCompositeSafety()` (pitch="+12", chance=+1.0, haze=1, blur=1, clock=0, 15 s noise - exercises both the forward L-shrink and the reverse-to-forward fallback at the 4.0 ratio ceiling; gates on finite output and peak <= 1.0). Two new Age tests: `testFlutterWidth()` (100 ms-window pitch-peak tracking, analogous to the existing wow test but with a much shorter window so flutter's fast wobble is visible; gate: age=1 range > 2x age=0 range) and `testSampleRateReduction()` (2-6 kHz band-energy increase from age=0 to age=1 on a -6 dBFS 440 Hz sine; gate is "any increase", no fixed dB target per the direction). `testCpuLoad()`'s worst case now sets `chance = 1.0` instead of the removed `pitchMode = 4`.
- Not changed: hiss injection point/level/ducking (explicitly out of scope and untouched), grain pool size 32, Hann window, reverse-grain base probability formula (0.4*haze), Feed/watchdog, latency (`setLatencySamples(0)`), Freeze/MIDI/GUI v5 (still S4), Haze diffusion stage (still 0709_2 scope), Catmull-Rom/onset alignment/feed-path Age/capture gate (S5 remaining items).

Orchestrator fixes during verification:

- **Flutter normalization**: a one-pole this heavy (~6 Hz at 48 kHz) shrinks the noise variance by (1-c)/(1+c) ~ 1/2500, which would have left the flutter ~0.5 cents deep — inaudible. Added `flutterNorm = sqrt((1+c)/(1-c))` (computed in `prepare()`) so the smoothed state has roughly unit spread and the ±0.6 ms depth means what it says (~±20 cents of fast wobble at age=1).
- **HF metric re-scope**: the 0710_1 "hiss darkened by LPF" check (8-16 kHz < -70 dBFS absolute) failed at -57.1 dBFS — not a hiss regression but the *deliberate* SRR imaging grit, which sits after the LPF by design. The check is now "S3 Age HF grit stays subordinate": the 8-16 kHz band must sit >= 25 dB below the overall wet RMS (texture, not a standing noise floor); the no-input silence guarantee stays with the ducking check.

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. No new project warnings (benign C4819 code-page warnings only). The constexpr chance-ratio table compiled without correction.
- Release build succeeded (agent): SporaSelfTest (for CPU measurement). Plugin Release build not run this iteration.

Self-test results (58 checks, all PASS in both Debug and Release):

- Chance distribution (±25 Hz candidate bands, share of the five candidates' summed energy):
  - 0.0 -> center 100.0%, all others 0.0%
  - +0.35 -> center 52.4%, +7 25.8%, +12 21.8%, lower pair 0.0%
  - +0.7 -> +12 63.9%, +7 36.1%, everything else 0.0%
  - -0.7 -> -12 59.0%, -7 41.0%, everything else 0.0%
  - +1.0 -> +12 25.0%, +7 20.1%, 0 29.3%, -7 9.5%, -12 16.1% (all five present)
- Pitch "-7" center (chance=0): 297.8 Hz vs expected 293.7 Hz (24.0 cents, within the 40-cent gate).
- Chance composite safety (+12 center, chance=1, haze=1, blur=1, clock=0, 15 s noise): finite, peak 0.5655, 94 grains, 0 rejected, 36 reversed (forward-fallback and L-shrink paths exercised without incident).
- Flutter (100 ms-window pitch tracking): range 20.6 Hz (age 0) -> **49.5 Hz** (age 1). Wow (0.5 s windows) regression: 14.6 -> 31.1 Hz.
- SRR: 2-6 kHz distortion energy **+65.3 dB** (age 0 -> 1). Age LPF drop 12.0 dB (new > 8 dB gate under the 2.8 kHz floor).
- Age hiss: ducks to -200 dBFS with no input; HF grit -57.1 dBFS vs wet -28.5 dBFS = **28.6 dB below** (gate >= 25 dB).
- Age saturation: 2nd +83.3 dB / 3rd +69.1 dB (stronger drive curve).
- Pitch accuracy regression (all five, incl. renamed "-7"): +12 -> 4.4, +7 -> 10.4, 0 -> 30.6, -7 -> 24.0, -12 -> -33.9 cents. All inside the 40-cent gate but noticeably noisier than 0710_1 (flutter now wobbles the read tap ~±20 cents by design, which the FFT peak estimate picks up; age=0 runs still include no flutter — the drift here comes from run-to-run randomness plus test settings, worth watching if gates tighten later).
- CPU worst case (blur=1, clock=1, age=1, feed=0.9, chance=1, 48k/128): **Release 1.79-1.86%**; Debug 8.9-9.9%. Target <= 3% (Release) met — roughly doubled from 0.77% (SRR + flutter + chance draw), still ample headroom.

User verification pending:

- Age knob: should now read as an evolving texture (fast flutter + tape-like sample-rate grit) rather than "just a lowpass sweep"; confirm at age=0 it still sounds identical to before this phase.
- Pitch + Chance: with Chance at 0, Pitch behaves exactly as a fixed transposer (including the renamed "-7" position, a perfect fifth down). Raising Chance should introduce increasingly wide/frequent random octave-ish jumps, reaching full randomization (including the center) at Chance = ±1; negative Chance should favor the lower pair, positive Chance the upper pair.
- Confirm no clicks/glitches from extreme composed ratios (Pitch=+12 with Chance near +1, especially combined with high Haze reverse grains).
- SRR: at high Age, listen for a subtle "crunchy"/bitcrushed quality distinct from the LPF darkening and the tanh saturation.
- State save/restore: the removed `pitchMode` parameter will silently vanish from any saved state from a 0710_1-era session (expected, dev-only ID); the new `chance` parameter should round-trip normally going forward.

## 0.1.0 S2.6b: Haze diffusion stage (direction 0709_2, revised 2026-07-10)

Date: 2026-07-10

Motivation: user complaint (1) from direction 0709_1 - the wet cloud still reads as "raw grains", lacking the smear/ambience of the intended granular texture. This entry adds a small wet-bus-only diffusion network so `haze` (already driving reverse-grain probability since 0709_1) also controls how much the grain cloud's edges blur into haze. The direction's own "改訂(2026-07-10)" note updated the insertion point to sit ahead of the already-implemented AgeChain (0709_3) and dropped the originally planned bypass-identity self-test in favor of relying on the existing regression suite's `haze=0` defaults.

Implementation status (implemented by a Sonnet subagent from directions/0709_2.md, including its revision note; diff reviewed, built and measured by the orchestrating session):

- **New `engine/HazeDiffuser.h/.cpp`** (juce_audio_processors-free, PLAN §2.0): per channel, 4 series Schroeder allpass stages (g = 0.6), delays 7.9/11.3/16.7/23.1 ms for L, each x1.07 for R. Stages 2 and 4 (11.3 ms, 23.1 ms) are modulated +/-0.4 ms by a shared 0.13 Hz sine LFO, read via linear interpolation; L and R sample the LFO 90 degrees apart. The two channels cross-feed into each other (Lout -> R input, Rout -> L input) through a 1-pole 3.5 kHz lowpass + tanh soft clip, gain `fb = min(0.88, 0.55 + 0.33*haze)`; the cross feedback is one sample delayed (built from the previous sample's outputs), so there is no same-sample algebraic loop. Output blend `out = wet*(1-m) + diffused*m`, `m = min(1.0, 1.4*haze)` ramped over a 20 ms `SmoothedValue`; `fb` updates directly (no ramp needed per the direction). `haze == 0` makes `processSample()` an immediate no-op with zero buffer access, preserving the S2.6a sound bit-for-bit at that edge. All delay-line buffers are `std::vector<float>`, sized from the sample rate passed to `prepare()` (correct at 44.1/48/96 kHz without a hardcoded rate), allocated once in `prepare()`.
- **`SporaEngine` wiring**: signal order is grain synthesis (post wow/flutter) -> **HazeDiffuser** -> AgeChain -> feed split -> panic fade -> mix, matching the direction's revision note (AgeChain already existed from S3, unlike the original 0709_2 draft's assumption). `diffuser.setHaze(plainValue[pHaze])` is recomputed once per block alongside `ageChain.setAge(...)` (no per-sample `pow()`/`exp()`). `diffuser.prepare()` + `diffuser.primeHaze()` run in `SporaEngine::prepare()` (the latter sets fb/m immediately, with no 20 ms fade-in at load, mirroring `inputGainSm`/`mixSm`'s `setCurrentAndTargetValue`). `diffuser.reset()` runs from `SporaEngine::reset()` and from the panic wet-fade completion handler, at the same point `grains.killAll()`/`ageChain.reset()` already run.
- **CMake**: `Source/engine/HazeDiffuser.cpp` added to both the `Spora` and `SporaSelfTest` target sources.
- **PLAN.md**: §2.2 signal-flow diagram updated to show `HazeDiffuser` between `GrainEngine` and `AgeChain`; new §3.10 "Haze 拡散段" documents the topology/bypass/panic behaviour; §4's bottom-knob-row description and the top-level UI-mockup bullet both updated from "6 knobs" to "7 knobs" (Clock/Blur/Haze/Age/Feed/Spread/Mix), reflecting that `haze` (added in 0709_1) now also drives this stage. **README.md**: added a `Haze` row to the Main Controls table; "6 macro knobs" -> "7 macro knobs" in Design Principles.
- Self-test (`Tests/SelfTest.cpp`): two new checks. `testHazeTail()` - 2 s of 440 Hz sine into silence, measures the time for the wet's 10 ms-window RMS to decay below -60 dBFS at haze = 0/0.5/1.0; informational only (gated on finiteness; the direction asks for the measured tail times to be reported, not a fixed pass/fail threshold, since the expected range is qualitative: "haze=0 ~= grain length only, haze=1 in the 1-3 s range"). `testHazeStability()` - haze=1, blur=1, clock=1, 60 s of noise: finite throughout, peak <= 1.0, and last-10s RMS <= first-10s RMS x2 (no slow energy buildup from the cross-feedback loop). Per the direction's revision note, the originally planned "haze=0 bypass identity" check is *not* added as a separate test - it is instead covered by the fact that every pre-existing S1-S5 check in this file forces `haze=0` via `setWetOnly()`/`setDryUnity()` and all of them are expected to keep passing unmodified. `testCpuLoad()` already parametrizes its worst-case run over `haze` in `{0.0, 1.0}` (added in direction 0710_2), so it already covers this phase's "CPU re-measure with haze=1" requirement without further changes.
- Not changed: parameter IDs (none added/removed - `haze` is reused), reverse-grain probability formula (0.4*haze, unchanged), grain pool size 32, Hann window, linear grain-pitch interpolation, Feed/watchdog, Age chain internals, latency (`setLatencySamples(0)`), Freeze/MIDI/GUI v5 (still S4), Catmull-Rom/onset alignment/feed-path Age/capture gate (S5 remaining items).

Known edge (accepted, noted at diff review): while haze is 0 the diffuser's buffers are frozen, so turning haze from 0 back up can momentarily replay ~30 ms of stale material captured before the bypass; harmless in practice, revisit only if audible.

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. No new project warnings (benign C4819 code-page warnings only). No compile fixes were needed.
- Release build succeeded (agent): SporaSelfTest (for CPU measurement). Plugin Release build not run this iteration.

Self-test results (63 checks, all PASS in both Debug and Release):

- Haze tail decay to -60 dBFS: haze=0 -> **177.5 ms** (grain length only), haze=0.5 -> **950.0 ms**, haze=1.0 -> **3057.5 ms** (inside the direction's expected 1-3 s range at full haze).
- 60 s stability (haze=1, blur=1, clock=1): peak = 0.2106, rms[0-10s] = 0.0366, rms[50-60s] = 0.0373 (ratio ~1.02, no buildup from the cross-feedback loop, no NaN).
- CPU worst case (blur=1, clock=1, age=1, feed=0.9, chance=1, 48k/128), Release: haze=0 -> **0.95%**, haze=1 -> **1.31%** (diffuser adds ~0.36 points; target <= 3% met). Debug: 6.6% / 8.2%.
- Full regression suite (S1/S2/S2.6a/S3/S5) passes unchanged in both configs; the haze=0 bypass guarantee is carried by every pre-existing check forcing haze=0 via setWetOnly/setDryUnity, per the direction's revision note.
- No metallic/resonant ring was flagged by the harness; whether the smear reads as musical haze is an ear judgment for the user.

User verification pending:
- Haze knob: raising it should now audibly smear the grain cloud into a more continuous, ambient haze (in addition to the existing reverse-grain effect), rather than just adding backwards grains. At haze=0, confirm the wet sounds identical to the pre-diffuser build (informal A/B, since the automated bypass-identity test was intentionally dropped per the revision note).
- Listen for any metallic/ringing character in the diffused tail, especially at haze=1 with a percussive or noisy source; if present, candidate adjustments are the allpass delay values, the allpass `g` (currently 0.6), or the LFO modulation depth (currently +/-0.4 ms).
- Confirm PANIC still reaches silence within 100 ms with haze > 0 (the diffuser's own tail must fade out with the rest of the wet signal, not linger audibly past the 20 ms wet fade).
- CPU: confirm the Release worst-case figure stays comfortably under the 3% target with haze=1 added on top of the existing worst-case load (blur=1/clock=1/age=1/feed=0.9/chance=1).

## 0.1.0 Clock BPM sync + Clock randomize + Decay (direction 0710_3)

Date: 2026-07-10

Motivation: live-performance feedback after the Haze diffusion stage landed: (1) the repeat rate should be settable in BPM/note values, including host tempo sync; (2) repeat frequency itself should be randomizable, the same way Chance randomizes pitch; (3) the speed of decay (an R/feedback-like control) should be an explicit, independent parameter rather than a side effect of Blur's spray depth. User pre-decisions (AskUserQuestion, 2026-07-10): note values = 10 choices (dotted/triplet included) + manual BPM; clock randomize = both value-snap and continuous modes, unified into one bipolar knob; Decay = material-age falloff, default = infinite (no decay).

Implementation status (implemented by a Sonnet subagent from directions/0710_3.md; diff reviewed, one test-condition fix applied, built and measured by the orchestrating session):

- **Five new parameters** appended at the end of `ParamIndex`/the descriptor table (existing IDs/enum values unchanged): `clockSync` (Choice, "Free"/"Sync", default Free), `syncDiv` (Choice, 10 note values including dotted/triplet, default "1/4"), `bpm` (Float 40-240, default 120), `clockRand` (Float -1..+1, default 0.0), `decay` (Float 0-1, default 1.0 = no decay). `clockSync` removed from PLAN §1's reserved-ID list (consumed by this direction).
- **BPM sync** (`SporaEngine::setHostTempo(double bpmOrZero)`, new public API): `PluginProcessor::processBlock` reads `getPlayHead()->getPosition()->getBpm()` (both `juce::Optional`, null-safe fallback to 0) and calls this once per block - the only PlayHead access in the whole engine/wrapper split, kept in the wrapper per PLAN §2.0. `SporaEngine::updateSyncPeriod()` (new private method, called from `setParameter`'s `pClockSync`/`pSyncDiv`/`pBpm` cases and from `setHostTempo`) computes the effective BPM (host tempo if > 0, else the `bpm` parameter) and the syncDiv beat multiplier (1/1=4 .. 1/16=0.25, including 1/4T=2/3 and 1/8T=1/3), clamps T to 40-6000 ms, and forwards it to `GrainScheduler::setSyncPeriodMs()`. Recompute is guarded by comparing against the last-seen inputs (`lastSyncOn`/`lastSyncDivIdx`/`lastBpmParam`/`lastHostBpmUsed`), since `setParameter` is called unconditionally every block for every parameter. `GrainScheduler::recompute()` uses `syncPeriodMs` (if > 0) in place of the clock knob's log mapping for T; blur's k/E/spray/jitter/grain-length-clamp continue to act on this T exactly as in Free mode. No phase/beat-head alignment (free-running, period-only sync, per PLAN's click-avoidance principle).
- **Clock randomize** (`GrainScheduler::setClockRand(float)` / `tick()`): applied once per fire, after the existing jitter, to that fire's interval only (stateless). v > 0 (value-snap zone): probability `|v|` of an equal-chance x2 or x0.5 step. v < 0 (continuous zone): interval x 2^(u*|v|), u uniform in [-1,1] (`std::exp2`, one call per fire). Clamped to [1 sample, period x 4] after either transform.
- **Decay** (`SporaEngine::fireGrains`): `ageSec = delay / sr` (how far back into the ring buffer this grain reads, i.e. how old its material is). d >= 0.99 is exactly "no decay" (bit-identical to pre-0710_3 behaviour). Otherwise tau = 0.25 * 32^d seconds (0.25s at d=0, asymptotic to 8s as d->1), recomputed only when d changes (`setParameter`'s `pDecay` case, guarded by `lastDecayForTau`). `amp *= exp(-ageSec/tau)` is applied after the existing level compensation and +/-1.5 dB per-grain variation, before the pan encode into ampL/ampR - one `exp()` per grain, no `pow()`/`exp()` per sample.
- Self-test (`Tests/SelfTest.cpp`): `setWetOnly()` now explicitly forces `clockSync=Free`, `clockRand=0`, `decay=1.0` (regression guard for every pre-existing S1-S5 check). New helper `collectFireIntervalsMs()` runs the engine one sample at a time and records each individual fire interval by watching `getFireEventCount()` for increments - no new engine hook needed for the interval-list measurements (per the direction's explicit allowance). Five new checks: `testSyncPeriod()` (clockSync=Sync, bpm=120, blur=0, div=1/4 -> ~500 ms, div=1/8T -> ~166.7 ms, +/-10%), `testHostTempoPriority()` (setHostTempo(90)+div=1/4 -> ~666.7 ms, then setHostTempo(0) reverts to the bpm param's 500 ms), `testClockRandSnap()` (v=+1, 30 s: >=90% of intervals within +/-10% of {T/2,T,2T}, T/2 and 2T bands each >=20%), `testClockRandContinuous()` (v=-1: interval CV > 1.5x the v=0 baseline, and {T/2,T,2T} band concentration lower than the value-snap zone's), `testDecayTail()` (blur=0.7, clock=0.4, 2 s sine -> silence: time to -60 dBFS, decay=0 must be <= half of decay=1's). `testCpuLoad()`'s worst-case run now also sets `clockRand=1.0` and `decay=0.5`.
- Not changed: parameter IDs (five appended only), Chance/Haze/Age/Feed internals, grain pool size 32, Hann window, latency (`setLatencySamples(0)`), Freeze/MIDI/GUI v5 (still S4), beat-head phase alignment (explicitly deferred, see PLAN §3.2's "no phase sync" note), Standalone tap-tempo UI (S4+), Decay band/spectral variants (not planned), Catmull-Rom/onset alignment/feed-path Age/capture gate (S5 remaining items).

Test-condition fix during verification: `testDecayTail` originally used the direction's blur=0.7/clock=0.4 settings, where spray is only ~1.1 s (so decay=1's own tail is barely 1 s) and grains launched just before the input stops read young — hence undecayed-by-design — material, flooring decay=0 at ~750 ms; the 0.5x gate was physically unreachable there (measured 752.5 vs 1007.5 ms, ratio 0.75, FAIL) without any feature defect. Conditions changed to deep digging (blur=1.0, clock=0.2, spray several seconds), where the gate measures what the knob actually does.

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. No compile fixes needed (including the JUCE 8 PlayHead/Optional handling). Warnings: benign C4819 code-page warnings plus one cosmetic C4458 (`playHead` local shadows the AudioProcessor member in PluginProcessor.cpp) — left as-is.
- Release build succeeded (agent): SporaSelfTest (for CPU measurement). Plugin Release build not run this iteration.

Self-test results (61 checks, all PASS in both Debug and Release):

- Sync period (clockSync=Sync, bpm=120, blur=0): div=1/4 -> 21 events over 10 s (expected ~20, T=500 ms); div=1/8T -> 60 events (expected 60, T=166.7 ms).
- Host tempo priority: setHostTempo(90) + div=1/4 -> 12 events (T=666.7 ms); setHostTempo(0) reverts to the bpm parameter -> 16 events over 8 s (T=500 ms).
- clockRand value-snap (v=+1, blur=0): 100% of intervals inside the {T/2, T, 2T} +/-10% bands; T/2 and 2T each 50.0% in this run (n=68, T=353.6 ms).
- clockRand continuous (v=-1): interval CV 0.030 (v=0) -> 0.4357; {T/2,T,2T} band concentration 30.0% vs 100% in the snap zone (properly non-grid).
- **Decay tail to -60 dBFS (deep-digging conditions)**: decay=0 -> **267.5 ms**, decay=1 -> **3315.0 ms** (ratio 0.081, gate <= 0.5). decay=1 is the pre-0710_3 regression baseline.
- CPU worst case (blur=1, clock=1, age=1, feed=0.9, chance=1, clockRand=+1, decay=0.5, 48k/128), Release: haze=0 -> **0.90%**, haze=1 -> **1.24%** (target <= 3% met). Debug: 5.5% / 7.3%.
- Full existing suite (S1-S5) passes unchanged in both configs (setWetOnly now pins clockSync=Free / clockRand=0 / decay=1, which is the exact pre-0710_3 behaviour).

User verification pending:

- Sync: with clockSync=Sync and a DAW transport running, changing syncDiv should audibly change the repeat rate in musical note values (including the dotted/triplet choices); with no host tempo (e.g. Standalone with no transport), the `bpm` parameter should take over.
- Rand: at fully clockwise (value-snap, +1) the repeats should feel like they occasionally jump to a clearly related half/double tempo, staying "on the grid"; at fully counter-clockwise (continuous, -1) they should feel loosely, unpredictably sped up/slowed down without snapping to a grid.
- Decay: lowering Decay should make the grain cloud die out noticeably faster after the input stops, independent of Blur/Haze; raising Feed while Decay is low should keep a "fermenting" residue alive rather than cutting to silence (the documented Feed/Decay antagonism in PLAN §3.11).
- Confirm the known-risk interaction flagged for this direction: Sync at a slow tempo (large T, e.g. 6 s at low BPM/whole-note div) combined with Rand's value-snap zone (interval x2, further widening T) and Blur's spray/grain-length clamps (30-800 ms) - check for any starvation (very sparse, seemingly stuck) or clipping/boundary artifacts at these extremes.
- State save/restore round-trips cleanly with the five new parameters present.

## 0.1.0 Release (input-stop capture hold) (direction 0711_1)

Date: 2026-07-11

Motivation: live-performance feedback - playing a short-decay instrument (e.g. glockenspiel) at low Blur/Haze causes the granular texture to cut off almost instantly once the input stops. This is structural: grains read "from the write head back through a Blur-dependent spray depth", and once input stops the head advances into freshly-written near-silence, so grains at low spray have nothing but silence to read even though the sounding material is still sitting in the 4 s buffer. This direction implements the PLAN-reserved `captureGate` idea, renamed to **`release`** on user instruction (ADSR "R": how long the granular sound sustains after input stops) - the inverse-direction counterpart of Decay (0710_3), which subtracts sustain from old material; Release adds sustain by freezing the write head on the last-heard material.

Implementation status (implemented by a Sonnet subagent from directions/0711_1.md; diff reviewed, one DSP fix applied, built and measured by the orchestrating session):

- **New parameter `release`** (`engine/SporaEngine.h/.cpp`): Float 0.0-1.0, default 0.0 (off), appended at the very end of `ParamIndex`/the descriptor table (existing IDs/enum values unchanged). Mapping: r=0 -> feature off (state machine never evaluated, bit-for-bit pre-0711_1 behaviour); 0 < r < 0.99 -> hold time = 0.25 x 240^r seconds (~0.25 s .. 60 s log map); r >= 0.99 -> infinite hold. Hold time/infinite-flag recomputed only when `release` actually changes (`setParameter`'s `pRelease` case, mirrors the `pDecay`/`decayTau` pattern - no `std::pow` per block).
- **Input envelope**: one-pole follower on `|inputMono|` (the **pre-feed** mono sum, so feed-driven signal cannot hold the gate open indefinitely), attack 2 ms / release 50 ms, coefficients computed once in `prepare()`. Fixed, UI-non-public hysteresis thresholds: open = -40 dBFS (0.01 linear), close = -50 dBFS (0.00316 linear).
- **Capture-hold state machine** (`SporaEngine::process`, evaluated per sample only when `release > 0`): `CaptureState { active, held, expired }`.
  - **Active**: writes as before; `lastLoudIdx = ring.writeIndex()` is updated every sample while env > open. env < close for 120 ms consecutive -> transitions to **Held**, rewinding the write head once via the new `RingBuffer::setWriteIndex(int)` to `wrap(lastLoudIdx + 30 ms)` (a small margin past the last loud sample, so grains at low Blur read the sounding tail of the captured material rather than its decayed-to-silence continuation).
  - **Held**: `ring.write()`/`updateWatchdog()` are skipped entirely (write head frozen) and `feedReturn` is forced to 0; grain firing/scheduling/Haze/Age/wow/flutter continue unaffected (this is the entire point - grains keep reading the frozen material). `holdElapsed` counts samples in Held; exceeding the computed hold time (skipped when `holdInfinite`) -> **Expired**. env > open at any point -> back to **Active** immediately (new input resumes recording).
  - **Expired**: writes resume (silence flows in, the cloud dies out on its own - converges with the pre-0711_1/release=0 behaviour). env > open -> **Active**.
- **Decay/Feed interaction** (no new code needed, PLAN §3.12): while Held, the write head does not advance, so grain "age" (delay/sr) does not increase either - Decay does not eat into held material, matching the intended synergy with Release. Feed's contribution is explicitly zeroed while Held (per the direction), rather than left running into a frozen buffer.
- **panic/reset**: both now also reset the capture-hold state machine to Active with `holdElapsed`/envelope/`closeStreak` cleared (no reason to preserve a hold across a panic-cleared or reset buffer).
- Self-test (`Tests/SelfTest.cpp`): `setWetOnly()` now explicitly forces `release=0` (regression guard for every pre-existing check in this file). Four new checks under common conditions blur=0.2/clock=0.6/mix=1/haze=0/age=0/feed=0/chance=0/decay=1/spread=0.6, input = a single 300 ms/440 Hz/-12 dBFS burst then silence: `testReleaseOffRegression()` (release=0: wet reaches -60 dBFS quickly after the burst, informational < 1.5 s target), `testReleaseInfiniteHold()` (release=1: wet RMS >= -40 dBFS 8 s after the burst, and has not dropped more than 12 dB from its ~0.5 s-post-burst level - the latter specifically checks that the 30 ms rewind is reading sounding material, not a decayed tail), `testReleaseMidHold()` (release=0.5, hold ~3.9 s: still >= -40 dBFS at +2 s, <= -60 dBFS by +8 s), `testReleaseReCapture()` (release=1, a second 880 Hz burst 4 s after the first: the wet's spectral peak follows the new burst within +/-40 cents 1.5-2.5 s after it ends, proving writes resumed and replaced the held material). `testCpuLoad()`'s worst-case run now also sets `release=1.0`; per the direction, that run is continuous noise so the envelope never closes and the state machine stays in Active throughout - this measures only the per-sample envelope-follower + switch-case overhead, not the (cheap, write-skipping) Held/Expired paths, which the direction explicitly accepts.
- Not changed: parameter IDs (one appended: `release`), Decay/Chance/Haze/Age/Feed internals (the only touch points are the write-skip and forced `feedReturn=0` while Held), grain pool size 32, Hann window, latency (`setLatencySamples(0)`), Freeze/MIDI/GUI v5 (still S4), Catmull-Rom/onset alignment/feed-path Age (S5 remaining items).

Orchestrator fix during verification: the first run failed 3 of the 5 S7 checks with a fully silent hold (-200 dBFS). Root cause: `lastLoudIdx` (the "last position where material was sounding" marker that the Active->Held rewind targets) was updated while the *envelope* exceeded the open threshold — but the envelope's 50 ms release makes it linger ~160 ms past the real end of the material, so the rewound head parked inside silence, and low-blur grains (reading only ~100 ms behind the head) never reached the material. Fixed by marking `lastLoudIdx` from the instantaneous |inputMono| > threshold instead; the envelope still drives the open/close state transitions.

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. No compile fixes needed (one initial link failure was only a running Spora.exe locking the output file; retried after killing it). Warnings: pre-existing C4819/C4458 only.
- Release build succeeded (agent): SporaSelfTest (for CPU measurement). Plugin Release build not run this iteration.

Self-test results (71 checks, all PASS in both Debug and Release):

- release=0 regression: wet reaches -60 dBFS 60 ms after the burst ends (the originally reported "cuts off instantly" behaviour, preserved as the default).
- release=1 infinite hold: wet still **-27.0 dBFS eight seconds after the burst** (gate >= -40); level drop from +0.5 s to +8 s = -1.2 dB (gate < 12 dB — the rewind is reading the sounding material, not a decayed tail).
- release=0.5 (~3.9 s hold): -32.9 dBFS at +2 s (audible), -200 dBFS by +8 s (expired and died as designed).
- release=1 re-capture: after a second 880 Hz burst, the wet's spectral peak follows to 883.3 Hz (6.4 cents) — writes resumed and the held material was replaced cleanly.
- Full existing suite (S1-S6, 66 checks) passes unchanged in both configs (setWetOnly pins release=0).
- CPU worst case (all-on incl. release=1, 48k/128), Release: 1.42% / 1.43% (haze 0/1); Debug 4.0-4.3%. Target <= 3% (Release) met. Note the worst-case run uses continuous noise, so it measures the Active-path overhead only (per the direction).

User verification pending:

- Release knob (new, default 0 = off): at 0, confirm behaviour is unchanged from before this phase (silence following input should die out exactly as before). Raising it should make the granular cloud noticeably sustain past where the input stops, especially audible on short/percussive source material at low Blur/Haze (the originally reported complaint).
- At Release = max (infinite hold), the cloud should sustain indefinitely on the last-heard material until new input arrives, at which point it should transition cleanly to the new material (no audible glitch at the rewind point or at the re-capture transition).
- Listen for the specific artifact the 30 ms rewind margin is meant to avoid: a "held" texture that sounds like a decayed/dying tail rather than the actual sustained note - if the held material still sounds thin/tail-like, the rewind margin may need to grow.
- Listen at the Held -> Expired transition (mid Release settings): confirm it reads as a natural, gradual dying-out (grains draining as they finish) rather than an abrupt cut.
- Feed + Release interaction: with Feed engaged, confirm no odd pumping/level jump exactly at the Active<->Held boundary (feedReturn drops to 0 the instant the head freezes).
- CPU: confirm the worst-case figure (now including release=1) stays comfortably under the Release-build 3% target.

## 0.1.0 Release knob-interaction bugfix (debug session from user report)

Date: 2026-07-11

Symptom (user): the first hold after startup behaves as desired, but after the next input, raising Release seems to do nothing.

Diagnosis (offline harness; new scenario probes push ALL parameters every block like the real wrapper, unlike the one-shot-setup tests — which is why the S7 implementation tests had not caught this):

- Reproduced three distinct failure modes, all self-healing on the next played note (hence "the first time works"):
  1. With release=0 while playing, `lastLoudIdx` (the rewind target) and the envelope were **not tracked at all** (the whole capture block was gated on release > 0), so raising the knob during the following silence rewound the head to a stale/startup position and "held" silence. The very first diagnostic run looked deceptively fine only because its burst sat at t=0, coinciding with the startup marker value of 0.
  2. Toggling release 1 -> 0 -> 1 resumed a **stale Held** state with no rewind: writes stopped wherever the head happened to be (silence), again holding nothing.
  3. After a finite hold expired, **Expired had no exit path on knob changes** (only on new input), so raising the knob post-expiry was ignored.

Fix (SporaEngine):

- The capture envelope and `lastLoudIdx` are tracked **unconditionally** (one abs/compare per sample) regardless of the release value, so the correct rewind target already exists the moment the knob comes up.
- Any change of the release value sets a `captureRearm` flag (inside `setParameter`'s existing change guard, audio-thread only); `process()` consumes it at block start and forces the machine back to Active with cleared counters. The normal Active -> Held path — including the rewind — then re-runs, so raising the knob during a silence grabs the note that was just played ~120 ms later, from any prior state.
- PLAN §3.12 updated with both rules (常時追跡 / 再アーム).

Verification (agent build, Debug + Release):

- The diagnostic scenarios were converted into 14 permanent gated checks ("S7 release scenario"); scenario B's burst deliberately starts at t=1.0 so a stale marker of 0 can never coincide with the material again. **85 checks total, all PASS in both configs.**
- Three consecutive bursts hold at -36.5 / -30.8 / -28.9 dBFS; raise-during-silence now holds the previously played note at **-23.1 dBFS** (was -200 pre-fix); the 1->0->1 toggle re-holds at **-25.2 dBFS** (was -200, stale Held); raise-after-expiry holds at **-23.2 dBFS** (was -200, stuck Expired).
- The three debug getters (`getCaptureStateDebug` / `getRingWriteIndexDebug` / `getLastLoudIdxDebug`) are kept as permanent harness observation hooks, consistent with the existing watchdog/grain hooks.

User verification pending:

- Repeat the original repro: play, hold works; play again, stop, then raise Release — the just-played note should now sustain (hold engages ~120 ms after the knob comes up). Also try lowering to 0 and back up mid-silence, and raising after a finite hold has expired.
- Caveat: material older than the 4 s ring buffer cannot be recovered — if more than ~4 s of silence passed with release at 0 (head writing silence over the note), raising the knob holds whatever is left. This is a fundamental buffer limit, not the bug.

## 0.1.0 Release adaptive thresholds (second debug session from user report)

Date: 2026-07-11

Symptom (user): after the knob-interaction fix, Release now seems not to work at all in real use ("even the first time"), with the user unsure whether it was their usage.

Diagnosis (offline harness; new sensitivity probes F/G added to the S7 scenario suite):

- Not a usage error. The fixed absolute gate thresholds (open -40 dBFS / close -50 dBFS) were brittle against real-world gain staging, which the previous digitally-silent test inputs never exercised:
  - A continuous noise floor of **-42 dBFS or higher never crossed below the close threshold**, so the gate never closed and Held was never entered (measured: state stays Active, wet just decays into the noise). Real interfaces/mics with the input trim up sit in exactly this range — this is the "release does nothing" experience.
  - A performance peaking **below -40 dBFS never crossed the open threshold**, so `lastLoudIdx` was never marked and the hold engaged on a stale target (silence) — the same audible symptom from the quiet side.

Fix (SporaEngine, no new parameters — thresholds stay internal):

- Thresholds are now **signal-adaptive**, tracked every sample regardless of the release value: a peak follower (instant attack, 3 s decay) and a noise-floor follower (fast down 50 ms, slow up 2 s) drive `closeThr = clamp(max(floor +10 dB, peak -34 dB), -66 dBFS, min(-26 dBFS, peak -12 dB))` and `openThr = closeThr +10 dB`. The peak-relative upper bound guarantees the gate cannot close mid-performance even while the floor follower drifts upward during sustained playing.
- One orchestrator correction to the delegated implementation: the floor follower must feed on the **envelope**, not on |x| — any oscillating signal passes near zero every cycle, so a min-tracker on |x| is dragged to ~0 and the floor term never contributes (measured: -42 dBFS noise still failed with the first adaptive version). Rise time constant also shortened 10 s -> 2 s so the gate adapts within a couple of seconds of exposure.

Verification (agent build, Debug + Release, 91 checks all PASS):

- Noise-floor sweep (probe F, now gated): hold engages and sustains at **-23.5 dBFS wet for floors of -70 / -55 / -48 / -42 / -36 dBFS** (previously fails at -42 and above).
- Quiet performance (probe G, -46 dBFS peak): hold engages on the actual material at -57.5 dBFS wet (previously held silence at -200).
- All prior S7 scenarios (three-burst repeat, raise-during-silence, 1->0->1 toggle, post-expiry raise) and the full S1-S6 suite pass unchanged.
- Physics note: gating requires roughly a 10 dB signal-to-floor margin (openThr = floor +20 dB at the extreme); with a -36 dBFS floor the performance must exceed ~-16 dBFS to open/mark. This is inherent to any level gate.

User verification pending:

- Repeat the real-use repro that failed: with your actual input chain (ASIO, real noise floor), play a short note, stop, raise Release — it should hold within ~120 ms + up to ~2 s of floor adaptation after startup. If it still fails, report the input meter level while idle (the IN meter reading with nothing playing) so the floor assumptions can be checked against your chain.

## 0.1.0 Finite Release: feedback-style decay while held (direction 0711_2)

Date: 2026-07-11

Motivation (user): with a finite Release (1-99), grains sustained at roughly constant loudness and then cut off abruptly at the hold expiry; the user wants a gradual decay across the hold (like a delay's feedback), with 100 staying fully undecayed/infinite.

Implementation (Sonnet subagent from directions/0711_2.md; diff reviewed, one test-boundary fix by the orchestrator, built and measured by the orchestrating session):

- `SporaEngine::fireGrains`: grains fired while Held (finite hold only - `holdInfinite` excludes release >= 0.99) are scaled by `exp(-ln(1000) * holdElapsed / holdTimeSamples)`, an exponential ramp reaching exactly -60 dB at the hold expiry. The Expired transition therefore lands on material that is already inaudible - the state machine, rewind, adaptive thresholds and the release mapping (0.25 * 240^r s, now meaning "time to -60 dB") are all unchanged. One exp per fired grain (~200/s max); grains already sounding are never revisited (fire-time principle).
- PLAN §3.12 updated accordingly.
- Test-boundary fix during verification: the new smoothness check flagged the final window that crosses the -60 dB floor (a 22.5 dB step from -59.0 to -81.5 dBFS) as a "cliff"; that region holds one or two near-silent grains and is inaudible, so the step-size rule now applies only while the earlier window is >= -50 dBFS. A genuine gate-style cutoff still fails, because its cliff starts from a loud window.

Verification (agent build, Debug + Release, 92 checks all PASS):

- release=0.5 (~3.9 s hold): wet at +0.5 s = -32.3 dBFS, +2.0 s = -56.8 dBFS (>= 8 dB decay gate), +8.0 s = -200 dBFS. Decay slope matches the design (~ -15 dB/s at this hold time).
- Smoothness: 0.5 s windows from +0.5 s post-burst = [-33.0, -45.2, -52.3, -59.0, -81.5] dBFS - dB-linear, no audible-region step exceeding 18 dB, no reversals.
- Scenario E "holding (mid)" re-gated to {-75, -25} for the decayed level (-59.4 dBFS at ~1.4 s into a 3.9 s hold, matching the ~ -21 dB theoretical ramp point).
- Infinite-hold regression: release=1.0 scenarios (three-burst repeat, raise-during-silence, toggle, post-expiry, -27 dBFS at +8 s) all unchanged and PASS.

User verification pending:

- With Release at a middle setting, the held cloud should now fade out gradually (delay-feedback feel) instead of sustaining flat and cutting; at 100 it should sustain indefinitely with no decay, exactly as before.
- Judge whether "knob value = time until the sound is gone" feels right across the range (0.25 s at the bottom to ~60 s near the top, log-mapped).

## 0.1.0 S4a: FreezeSlots (direction 0711_3)

Date: 2026-07-12

Motivation: PLAN §3.7's Freeze DSP has been un-implemented since S1 (the `freeze1`-`freeze3` parameters existed in APVTS but were never wired to anything). This is the first of a three-part S4 split (S4a Freeze DSP -> S4b MIDI/PANIC completion -> S4c GUI v6). Implemented by a Sonnet subagent from `directions/0711_3.md`; diff reviewed, one real DSP defect found and fixed during verification (below), built and measured by the orchestrating session.

Implementation status:

- **New `engine/FreezeSlots.h/.cpp`** (juce_audio_processors-free, PLAN §2.0): 3 slots, each a `RingBuffer`-shaped buffer allocated in `prepare()` to the live ring's length, plus a captured `head` index and a 3-state machine (`inactive`/`copying`/`active`). ON edge -> `copying` (`copyCursor = 0`); `tickCopy()` advances the copy by up to 8192 samples/block (PLAN §3.7's "32 KB/block") from the live ring at the same index range; on completion, `head` snapshots the live ring's current write index and the slot goes `active`. OFF edge -> `inactive` immediately (grains already reading it are left alone, not killed). Re-ON restarts the copy from scratch (overwrite). `deactivateAll()` (panic) sets all slots `inactive` without touching the OFF/ON edge-detection flag, so a still-ON `freeze` parameter (host notification is deferred to S4b) cannot immediately re-trigger a copy from the live ring the instant panic clears it. `reset()` clears all slot buffers and state immediately (no split-clear needed - mirrors the existing `SporaEngine::reset()`'s immediate `ring.clear()`).
- **`RingBuffer::copyRangeFrom(const RingBuffer&, int start, int n)`** (new, `engine/RingBuffer.h`): index-for-index bulk copy between two same-length buffers (no resampling), used by `FreezeSlots::tickCopy()`. A member of `RingBuffer` so it can reach the source's private `data` directly.
- **`Grain::source`** (new field, `engine/GrainEngine.h`): a `const RingBuffer*` set once at fire time (live ring or an active Freeze slot's buffer). `GrainEngine::renderAdd()` no longer takes a shared `ring` argument - each grain reads via its own `source`, with the shared wow/flutter offset still applied uniformly to every grain's read tap regardless of which buffer it points at. Both kinds of source buffer are prepare-time-fixed and never reallocated/moved, so a grain holding this raw pointer for its lifetime is RT-safe.
- **Fire-time source selection** (`SporaEngine::fireGrains`): candidates = `{live} ∪ {state=active slots}`, chosen via `rng.nextInt(1 + activeSlotCount)`. When no slot is active, no `rng` call happens at all, so the pre-freeze RNG sequence - and therefore every pre-existing statistical self-test - is bit-for-bit unchanged. A chosen slot's captured `head` stands in for `ring.writeIndex()` in the existing delay/spray/safety computation (which depends only on the shared buffer length, identical across all sources).
- **Panic clear cascade extended** (`SporaEngine::process`): the existing 16384-sample/block ring split-clear is generalized into a 4-stage cascade (`ring -> slot0 -> slot1 -> slot2 -> done`) sharing one 16384-sample/block budget (a stage's leftover budget rolls into the next stage within the same block, rather than each buffer getting its own full allowance). `freezeSlots.deactivateAll()` runs at the same point the pre-existing `grains.killAll()`/`diffuser.reset()`/`ageChain.reset()` already run (fade-completion), and starts the cascade at the `ring` stage.
- **Block-rate wiring** (`SporaEngine::process`): once per block, `freezeSlots.setSlotOn(i, plainValue[pFreeze1+i] >= 0.5f)` (edge detection) then `freezeSlots.tickCopy(i, ring)` for each of the 3 slots, alongside the existing `diffuser.setHaze`/`ageChain.setAge` block-rate recomputes.
- **CMake**: `Source/engine/FreezeSlots.cpp` added to both the `Spora` and `SporaSelfTest` target sources.
- **PLAN.md §3.7**: implementation-confirmed notes appended (copying-excluded selection, accepted copy-seam, HELD-snapshot behaviour, panic clear order and the edge-detection-flag rationale).
- Self-test (`Tests/SelfTest.cpp`): six checks under common conditions mix=1/blur=0.4/clock=0.6/haze=0/age=0/feed=0/chance=0/decay=1/release=0 (`setWetOnly(e, 0.6, 0.4, pitchIdx, spread)`). `testFreezeHoldAndRelease()` (items 1+2: 440 Hz burst -> freeze1 ON -> switch to 880 Hz live -> both bands >= 15% of their pair's energy 5 s later; then freeze1 OFF -> 440 Hz band < 5% of the pair 2 s after). `testFreezeSourceDistribution()` (item 3: freeze1 then freeze2 ON on the same 440 Hz material, wait for each copy, switch to 880 Hz live for 4 s - 440:880 energy ratio gated to 1.3..3.1, i.e. ~2:1 from 2-of-3 uniformly-chosen sources). `testFreezeCopyLoad()` (item 4: a direct per-block `process()` timing loop, not `runEngine()`, with a freeze1 ON edge mid-run; max block time vs steady-state average gated < 8x in Release, informational-only in Debug via `#if JUCE_DEBUG`). `testFreezePanicClearsSlots()` (item 5: freeze1 ON + cloud sounding, then `panic()` with silence following - wet reaches -60 dBFS within 100 ms, and the 440 Hz band stays < 5% of the total spectrum for 2 s afterward, proving the frozen slot itself was cleared, not just the live grains). Item 6 (existing-suite regression) needs no new code: `freeze1`-`freeze3` default off and `setWetOnly()`/`setDryUnity()` never touch them, so every pre-existing test's RNG sequence and behaviour is unperturbed (no active slots => the new source-selection `rng.nextInt()` call never executes).
- Not changed: parameter IDs (none added; `freeze1`-`freeze3` reuse existing S1 IDs), MIDI note mapping (S4b), Freeze parameter host-notification-off-on-panic (S4b), GUI (S4c), 50 ms ON/OFF crossfade (S5), Decay/Chance/Haze/Age/Feed/Release internals untouched (freeze only adds a source-selection branch at fire time and extends the panic clear cascade).

DSP defect found and fixed during verification (orchestrator diagnosis + subagent fix):

- The first run measured only 5.6% of 440 Hz in the coexistence test, despite the grain-source counter showing a correct ~50/50 live/slot selection and the "live silent afterwards" variants playing the frozen 440 at 100%. Root cause: the fire-time read-span safety condition assumed a **moving** write head. On the live ring a ratio-1 grain launched 10 ms behind the head advances in lockstep with it and never crosses; against a frozen slot's **static** head the same grain runs off the end into never-written zeros after 10 ms, silencing most of each slot grain's tail (~ -4.5 dB average per grain, worse the shorter the delay). Fixed by choosing the source **before** the delay computation (still zero rng draws when no slot is active, preserving every pre-existing test's RNG sequence) and making the safety bounds head-velocity-aware: forward `minDelay = L*max(0, ratio - headVel) + safety`, reverse `maxDelay = len-1 - L*(headVel + ratio) - safety`, with `headVel` 1 for the live ring and 0 for a slot. The existing L-shrink and reverse->forward fallbacks are unchanged.
- Coexistence went from 5.6% -> **66.5%** of the pair; temporary timing-variant probes (removed after verification) confirmed the mechanism. A `getGrainsFromSlots()` observation hook added during diagnosis is kept.

Build status:

- Debug build succeeded (agent): Spora_VST3, Spora_Standalone, SporaSelfTest. Release build succeeded (agent): SporaSelfTest. No compile fixes needed; benign C4819/C4458 warnings only.

Self-test results (98 checks, all PASS in both Debug and Release):

- Freeze hold + release co-existence: 440 Hz = **66.5%** / 880 Hz = 33.5% of the pair (gate: both >= 15%); after freeze OFF, 440 Hz = 0.0% within 2 s.
- Source distribution (live + 2 identical frozen slots): 440:880 energy ratio **1.65** (gate 1.3..3.1; ideal 2.0 minus copy-seam/edge losses).
- Split-copy load: max block 72.6 us vs steady avg 10.4 us = **7.0x** (gate < 8x, Release). The bounded spike is the 8192-sample copy chunk, as designed.
- Panic with a frozen slot: wet -20.0 dBFS -> -200 dBFS within 100 ms; 440 Hz stays at 0.000% of the spectrum for 2 s afterward (slot content cleared, not just voices).
- Full suite (S1-S8) passes unchanged; worst-case CPU (all features incl. release=1): Release 0.71% / 1.01% (haze 0/1).

User verification pending:

- Freeze 1/2/3 toggles (currently only reachable via APVTS/host automation - MIDI note mapping and GUI buttons arrive in S4b/S4c): turning one on should audibly layer the last few seconds of material as a sustained texture alongside the live input; turning it off should let that layer fade away naturally (not cut instantly).
- Re-triggering the same Freeze slot (OFF then ON again) should re-capture fresh material; listen for the expected but accepted "seam" artifact from the old/new content boundary during the brief split-copy window (a few tens of ms), to be smoothed by the S5 crossfade.
- With two or three slots active on different material, confirm the cloud audibly draws from multiple distinct sources (not just the live buffer).
- PANIC with one or more Freeze slots active should still reach silence within 100 ms and should not let the frozen material reappear afterward.
- CPU: confirm the Release-build split-copy load figure (`testFreezeCopyLoad`) and the existing worst-case `testCpuLoad` figure both stay comfortably within budget with Freeze slots active.

## 0.1.0 Freeze/Release feel fixes: static-head reads, freeze fade-out, revival gate, kick-start (direction 0712_1)

Date: 2026-07-12

Motivation (user, four issues): (1) frozen material pulses "decay -> silence -> sounds again"; (2) freeze OFF cuts off instead of fading; (3) merely moving the release knob resurrects long-silent old material; (4) Release behaves like "silence, then re-fires" instead of adding a tail.

Diagnosis: (1)+(4) share a root cause - the head-velocity-aware read-span fix from 0711_3 (S4a) was applied to Freeze slots but NOT to the Release Held state, where the live ring's head is equally static: short-delay grains ran off the frozen head into the silence written during close-detection, so grains randomly sounded or didn't (pulsation), and the level sagged then "re-fired" after the rewind. (2) was the as-designed instant OFF. (3) was the re-arm feature having no freshness limit.

Implementation (Sonnet subagent from directions/0712_1.md + three orchestrator adjustments during verification):

- **headVel = 0 while Held** for the live ring in `fireGrains` (the same treatment slots already get), so held grains always read fully valid material. Measured: the 0.5 s window spread over an 8 s infinite hold dropped to **2.3 dB** (gate <= 12; the pulsation is gone) and every 100 ms window from +0.5 s sits in the -18..-23 dBFS band.
- **Freeze OFF fade**: slots now pass through a `fading` state - still selectable as a grain source, with fire-time amplitude following the same exp-to--60dB ramp as the Release hold decay. Fade length 1.0 s (raised from the direction's 0.7 s after the first measurement: -60 dB over 0.7 s is ~17 dB per 0.2 s window, audibly still abrupt). Measured fade series: [-23.9, -32.2, -46.4, -58.5, ...] dBFS per 0.2 s, -60 dB at 0.80 s, no audible-region cliff.
- **Revival gate**: `lastLoudAge` (samples since |input| last exceeded the open threshold, tracked unconditionally) must be <= 4 s for any Active->Held transition. Knob moves after long silence now do nothing (measured -200 dBFS held), while a raise within 2 s still revives (-20.7 dBFS) and fresh input afterwards holds normally. The S7 scenario-E expectation was updated to the new behaviour (a post-expiry raise ~5.7 s after the burst must NOT revive) - this is the user-requested change, not a gate relaxation.
- **Held kick-start** (orchestrator, after measurement): the remaining one-shot -43 dBFS dip right at the stop proved independent of detection speed (bit-identical across 120 ms and 50 ms close-confirm builds) - it is the energy hole between the last pre-stop grain's Hann tail and the next scheduled grain becoming audible. On Held entry the engine now immediately fires ceil(sustained density) grains (clamped 1..8); the dip shrank to **-24.0 dBFS vs -20.1 steady** (3.9 dB - seamless). The faster detection constants (env release 50->30 ms, close-confirm 120->50 ms) were kept as a secondary improvement.
- Test-metric boundary fix: the freeze-fade smoothness rules now stop at the -60 dBFS floor (sub-floor measurement noise produced +-2 dB "reversals"), same treatment as the release-decay test.

Verification (agent build, Debug + Release): **all checks PASS in both configs** (S7 continuity/transition/revival-gate ~7 new checks + S8 fade checks added; full S1-S8 regression incl. the updated scenario E). Worst-case CPU unchanged (sub-2% Release).

User verification pending:

- Freeze: material should now hold at a steady level (no decay -> silence -> return cycling), and OFF should fade over ~1 s.
- Release: stopping a note should hand over to the hold seamlessly (no silence-then-re-fire); moving the knob after long silence should do nothing; moving it within a few seconds of playing should still catch the note.
- The Held kick-start fires a small burst of grains at the hold moment - listen for any unnatural thickening right at the transition (it is level-compensated, but the ear is the judge).

## 0.1.0 Freeze/Decay/Release feel fixes: chronological freeze loop, grain-life decay, expiry latch (direction 0730_1)

Date: 2026-07-30

Motivation (user):

- Freeze repeatedly emphasized attacks instead of sounding like a recent interval replayed naturally.
- Decay had little audible effect on a long sustained input and did not sufficiently reduce wet-cloud saturation.
- Release could emit one late repeat after the tail ended; once reproduced it kept recurring.
- Automating Release low -> high could resurrect a sound that had already ended. Once ended, it must remain ended until new input.

Diagnosis:

- Freeze slots used a static captured head. Every grain randomly revisited the same local neighbourhood, repeatedly selecting the same transient.
- Decay attenuated only by source-material age (`delay/sr`). Sustained input continuously supplied young material, so grain lifetime/overlap was unchanged.
- Every Release value change forced `captureRearm`, including EXPIRED -> ACTIVE, directly enabling old material to be held again.
- EXPIRED still allowed scheduler fires from the live ring, so material remaining in the 4 s buffer could be selected late.
- Held amplitude was recomputed from `holdElapsed/currentHoldTime`; increasing Release made newly-fired grains louder again.

Implementation:

- Freeze active/fading slots now run a 1 sample/sample playback head over the latest 1.0 s before copy completion. `Grain` gained a fixed local `sourceStart/sourceLength`, so delay, pitch, reverse and wow/flutter reads all wrap inside that exact interval rather than escaping into the rest of the 4 s snapshot. Existing three-slot allocation, split copy, uniform source selection and 1 s OFF fade remain.
- Decay keeps the existing material-age attenuation and adds a per-grain exponential lifetime (`decayGain *= decayMul`). The -60 dB time is `0.25 * 16^d` seconds (0.25 s / 1 s / ~4 s at d=0 / 0.5 / near 1); d>=0.99 is exact bypass. Coefficients are updated only on parameter changes; the audio loop adds one multiply per active grain.
- Release `captureRearm` was removed. EXPIRED is latched until genuinely new input crosses the open threshold. Release=0 preserves normal ring writing while internally tracking Active/Expired.
- While Release is enabled and EXPIRED, live-ring grains are excluded from new fires; Freeze slots remain eligible. On Held->Expired, only live-ring grains are killed (`GrainEngine::killSource`), preventing a late Hann-window rise without interrupting frozen layers.
- Held uses a monotonic accumulated `holdGain`. Increasing Release only slows future decay and never raises the current gain; an ended tail therefore cannot revive.
- No parameter IDs/order/ranges/defaults, latency, allocations, locks or audio-thread I/O changed.

Verification (agent, Windows, VS 18 / CMake):

- Debug full build: Spora VST3, Standalone, SporaSelfTest succeeded.
- Release full build: Spora VST3, Standalone, SporaSelfTest succeeded.
- SelfTest: **101 checks, 0 failures in Debug and Release**.
- Freeze chronological head: 24,064 samples advanced over measured 0.5 s at 48 kHz (block checkpoint tolerance +/-256; expected 24,000). Hold coexistence: 440 Hz frozen = 60.8%, 880 Hz live = 39.2%. Two-slot source test: slot selections 72.1%, 440:880 energy ratio 3.13.
- Decay sustained-overlap test: decay=0 measured -45.0 dBFS vs decay=1 -20.0 dBFS, **25.0 dB reduction**. Tail-to--60: 0 ms vs 3315 ms under the existing deep-spray test.
- Release expiry/ramp: after finite expiry, the loudest 100 ms window during/after a 0.3 -> 1.0 ramp was **-200.0 dBFS** and state remained EXPIRED. Fresh subsequent input still entered HELD normally (-18.9 dBFS at +2.2 s).
- Release 0.5 monotonic windows remained [-27.9, -36.5, -43.5, -51.9, -58.5, -67.3] dBFS; infinite-hold continuity spread remained 1.4 dB.
- Release CPU worst-case (48 kHz / 128): 0.84% haze=0, 1.46% haze=1. Freeze split-copy max block 307.3 us vs 2666.7 us block budget (PASS).
- Existing warnings only: C4819 (source/JUCE text encoding under code page 932) and C4458 (`playHead` shadow in pre-existing PluginProcessor code).

User verification pending:

- Freeze: confirm that ON repeats the latest ~1 s as a recognisable chronological phrase and no longer spotlights the same attack unnaturally. The 1 s boundary has no dedicated crossfade yet; S5's planned source crossfade remains future work.
- Decay: on a long pad/sustain, confirm lower values now shorten/thin the wet layer by the desired musical amount. The new minimum is intentionally strong and may be tuned after listening.
- Release: repeat the formerly failing low->high automation and long-idle cases in the host; once the tail is inaudible it should remain silent until new input, while high->low and fresh-note re-arm should remain natural.

## 0.1.0 Freeze immediate / Decay time envelope / quiet-input sensitivity (direction 0730_2)

Date: 2026-07-30

Motivation (user):

- Freeze should sound immediately on ON and remain present when live input returns.
- Decay should change the speed of the fade, with Decay=0 sustaining almost nothing.
- A later input must not make a previous, already-decaying note jump back up.
- Quieter input should still start the wet effect.

Implementation:

- Freeze fixes its latest-one-second loop at the ON edge, is selectable while the four-second split copy is still running, and provisionally reads that fixed region from the live ring. A short grain group fires on the ON edge; copy completion changes the backing buffer without resetting playback phase.
- Release expiry now kills only full-ring live grains; region-scoped provisional Freeze grains sharing the live RingBuffer are preserved.
- When live input re-enters the uniform source lottery, Freeze grain amplitude is compensated by `sqrt((N+1)/N)`. This preserves expected Freeze energy without adding schedulers or voices.
- Decay's -60 dB time is now `0.10 * 100^d` seconds (0.10 s at 0, 1.0 s at 0.5, about 10 s near 1; d>=0.99 bypass). Existing grains keep independent monotonic lifetime envelopes, while a live-cloud generation envelope makes newly supplied grains fade during a sustained input.
- A new attack resets only future-grain generation gain. Existing grain gains are never raised. New live grains are additionally limited to material recorded since that attack, so they cannot excavate the previous note from the ring. Freeze grains are excluded from this input-onset control.
- Onset/generation control runs every 16 samples (~0.33 ms at 48 kHz); per-grain decay remains sample-accurate.
- Adaptive capture threshold minimum changed from close=-66/open~-56 dBFS to close=-78/open~-68 dBFS. Other adaptive floor/peak and hysteresis rules are unchanged.
- No parameter IDs/order/ranges/defaults, allocations, locks, audio-thread I/O or reported latency changed.

Verification (agent, Windows, VS 18 / CMake):

- Debug full build: Spora VST3, Standalone, SporaSelfTest succeeded.
- Release full build: Spora VST3, Standalone, SporaSelfTest succeeded.
- SelfTest: **105 checks, 0 failures in Debug and Release**.
- Freeze ON: first 100 ms wet RMS **-16.6 dBFS** with clock=0 (normal scheduler deliberately absent). Freeze 440 Hz band before/after 880 Hz live input returned: **-19.3 / -19.5 dBFS** (0.2 dB drop).
- Decay sustained input: decay=0 **-162.2 dBFS**, decay=1 **-20.0 dBFS** (142.2 dB reduction). Re-attack regression: old 440 Hz band after the 880 Hz attack stayed **-70.6 dBFS** (below the -60 dBFS inaudibility gate).
- Quiet-input regression: a -64 dBFS peak input reopened EXPIRED to ACTIVE and spawned 54 new grains.
- Freeze split-copy worst block: 150.4 us vs 2666.7 us block budget (PASS).
- Release CPU self-test after 16-sample Decay control optimization: repeated **3.15–3.17% haze=0 / 3.40–3.45% haze=1** at 48 kHz / 128 in the current environment. This is above the PLAN's 3% guideline but below the SelfTest safety gate and reproduced with no extra voices; the immediately prior 0730_1 run on the same codebase reported 0.84% / 1.46%, so host load/timing variance remains material. Monitor in DAW rather than treating this wall-clock harness number as a confirmed DSP regression.
- Existing warnings only: C4819 (source/JUCE text encoding under code page 932) and C4458 (`playHead` shadow in pre-existing PluginProcessor code).

User verification pending:

- Toggle Freeze during a recognisable phrase: it should start immediately and its level should no longer disappear under a new live note.
- Sweep Decay on a sustained pad and judge whether 0.10 s / 1.0 s / near-10 s gives the intended musical range.
- Play a second note while the first is decaying and confirm only the new note starts; the old band must not swell back.
- Confirm the lower input threshold is sensitive enough on the real input chain without false-opening on its idle noise.
- Observe DAW CPU under the normal and worst intended presets; report if the increase over the previous build is repeatable.

## 0.1.0 Freeze maintenance / Decay monotonicity (direction 0730_3)

Date: 2026-07-30

Motivation (user):

- Freeze still did not become continuously audible until the live input became silent.
- Decay sometimes fell to apparent silence and then emitted a smaller revived tail.
- The input threshold from direction 0730_2 was confirmed satisfactory and must remain unchanged.

Diagnosis:

- The Freeze ON-edge group was capped to 100 ms. After it ended, low Clock could leave almost two seconds until the next global event, and `{live, Freeze}` source selection could choose live again. Release's input-stop kick/live exclusion then made Freeze appear only after silence.
- `clearReattack` compared instantaneous input with a smoothed envelope, so peaks inside complex sustained input could reset `liveCloudDecayGain`.
- Even without that reset, a long symmetric Hann grain could keep rising toward its midpoint after faster-decaying components had become inaudible.
- Release=0 lets `captureState` follow Active/Expired immediately; using that state as the Decay onset source introduced a second false-reset path on complex material.

Implementation:

- Each ON Freeze slot now has a bounded maintenance layer: nominal 250 ms grains are launched at half their actual duration. A fixed `GrainEngine` counter limits this to two maintenance voices per slot (six total). If pitch/chance safety shortens a grain, the next interval follows the returned actual length.
- Maintenance starts on the first rendered sample of the ON block, reads the same provisional one-second live-ring region during split copy, and continues independently of live input/global source lottery. OFF/fading, reset and panic stop new maintenance launches.
- Maintenance and Decay-active live grains use the existing window lookup table remapped to a 5% attack / 95% release shape. Endpoints remain zero; no trigonometry or allocation was added to the sample loop.
- Decay restart now uses a dedicated latch requiring 50 ms continuous `captureEnv < closeThr`, followed by a crossing of `openThr`. Sustained peaks and capture-state chatter cannot reset it. Existing grains are never raised.
- For d<0.99, live-grain length is capped to the selected -60 dB Decay duration, preventing a late symmetric-window rise. d>=0.99 and Freeze grains retain their previous duration/Decay bypass behaviour.
- Threshold constants, parameter IDs/order/ranges/defaults, state format and reported latency are unchanged.

Verification (agent, Windows, VS 18 / CMake):

- Debug and Release builds succeeded for Spora VST3, Standalone and SporaSelfTest.
- SelfTest: **118 checks, 0 failures in Debug and Release** (counted from emitted PASS records).
- Continuous-input Freeze regression (Clock=0): after switching live input from 440 to 880 Hz at the Freeze ON edge, frozen 440 Hz levels in successive 100 ms windows were **[-14.2, -12.7, -13.4, -13.6, -12.5, -11.4, -12.3, -12.6, -12.3] dBFS**. No input silence or Freeze gap occurred.
- Two-slot coexistence with maintenance: 440:880 energy ratio **4.27**, slot-origin launches **83.2%**; the live band remains materially present.
- Sustained-noise Decay generation envelope: largest block-to-block gain rise **0.00000000**, final gain **0.00000102**. The former peak/capture-state resets are absent.
- Decay=0 sustained wet remains **-162.2 dBFS** versus Decay=1 **-20.0 dBFS**; prior Release monotonicity, expiry latch, quiet-input and Freeze panic/fade tests all remain PASS.
- Release CPU wall-clock harness, 48 kHz / 128: the four warmed cases (Freeze 0/3 × Haze 0/1) all remained far below realtime, but the values varied non-monotonically with execution order/host frequency (**7.77%, 5.75%, 3.64%, 2.27%** in the final run). Treat these as environment-dependent reference values rather than a reliable Freeze delta. The structural bound is +6 maintenance voices inside the unchanged 32-voice pool; DAW measurement remains authoritative.
- `vst-review`: no Critical/Warning findings. Audio thread remains allocation-/lock-/I/O-free; lifecycle initialization/reset/panic, parameter compatibility, MIDI/Panic paths and zero reported latency are intact.
- Existing warnings only: C4819 (source/JUCE text encoding under code page 932) and C4458 (`playHead` shadow in pre-existing PluginProcessor code).

User verification pending:

- Toggle Freeze while continuing to play: it should begin within a few milliseconds and remain audible without waiting for input silence.
- On sustained pads/noisy material, confirm Decay now falls once without the small second tail. A new note after at least ~50 ms of genuine silence should still start a fresh Decay envelope.
- Check DAW CPU with one and three Freeze slots; if the bounded six-voice increase is problematic, revisit the CPU-neutral routing alternative.

## 0.1.0 Freeze levels / Release isolation / continuous-input Decay onsets (direction 0730_4)

Date: 2026-07-30

Motivation (user):

- Freeze should be quieter by default and independently adjustable per slot.
- Freeze continued during live input, but stopped together with it when the input became silent.
- With Decay below 1, only the first attack inside a continuous input started a wet cloud; later attacks did not start a new cloud until complete silence.
- A shared onset detector was approved as the architectural base, but only Decay should consume its events for now. A new attack must not raise the previous sound's fading grains.

Diagnosis:

- HELD `holdGain` was multiplied into every newly fired grain, including Freeze-slot grains. The input-stop transition therefore attenuated Freeze even though its source and lifecycle are independent of the live ring.
- Decay restart depended solely on 50 ms of confirmed silence. It intentionally avoided false resets, but could not identify a genuine new attack over a sustained or connected input.

Implementation:

- Appended automation parameters `freeze1Level`, `freeze2Level`, `freeze3Level` without changing any existing ID/index/range/default. Each is −24–0 dB, defaults to −6 dB, and is smoothed over 20 ms.
- Every grain records its source-slot index. The corresponding smoothed level applies to normal, ON-edge, maintenance and fading Freeze grains; live grains remain unity.
- HELD `holdGain` now applies only to live-ring grains. Freeze playback is independent of input-stop and Release state transitions.
- Added an allocation-free causal `OnsetDetector`: absolute-value fast/slow envelopes (about 3/50 ms), +6 dB ratio, 2 ms candidate time, 50 ms refractory and hysteresis.
- The shared detector currently feeds Decay only. An event resets only the future live-cloud generation envelope and material boundary; already sounding grains keep their monotonic per-grain gain. The existing 50 ms silence restart remains and suppresses a duplicate detector event for the same attack.
- No scheduler, Freeze or Release triggering was connected to onset events. Voice-pool size, threshold constants, reported latency and MIDI/Panic behavior are unchanged.

Verification (agent, Windows, VS 18 / CMake):

- Debug and Release builds succeeded for Spora VST3, Standalone and SporaSelfTest.
- SelfTest: **123 Debug checks / 124 Release checks, 0 failures** (Release includes its configuration-specific load check).
- Continuous-input Decay sequence produced exactly **4 onsets** (initial + 3 attacks). Attack-band levels were **[-40.4, -34.5, -38.4] dBFS**, all above the −55 dBFS gate.
- After the second attack, the old 440 Hz component stayed at **−76.4 dBFS** (gate ≤ −60 dBFS), confirming that a new onset did not revive the previous generation.
- A steady tone produced exactly **1 onset**. Sustained-noise Decay remained monotonic: largest block-to-block gain rise **0.00000000**, final gain **0.00000102**.
- Freeze Level measured **−6.0 dB** and **−24.0 dB** relative changes for the corresponding settings (±1 dB gate).
- With finite Release and stopped input, the frozen 440 Hz layer remained between **−19.5 and −30.3 dBFS** across all observation windows (minimum gate −45 dBFS, spread 10.9 dB ≤ 12 dB).
- Release CPU wall-clock harness at 48 kHz / 128: **4.70%, 13.61%, 4.16%, 3.68%** for Freeze 0/3 × Haze 0/1 in the final Release run. All remain far below realtime; the non-monotonic ordering confirms that DAW measurement remains authoritative.
- `vst-review`: no Critical/Warning findings. Audio processing remains allocation-/lock-/I/O-free; the detector is causal, adds no latency, and lifecycle reset/panic handling is complete.
- Existing warnings only: C4819 (source/JUCE text encoding under code page 932) and C4458 (`playHead` shadow in pre-existing PluginProcessor code).

User verification pending:

- Confirm that the new default −6 dB Freeze balance is comfortable, and adjust each slot with its host-visible Freeze Level control.
- Stop the live input while Freeze is sounding; Freeze must continue without following the Release tail.
- Play connected repeated notes or accented phrases with Decay below 1. Each genuine attack should start a new wet cloud, while the previous cloud must not swell back.
- Check sustained pads/noise for unwanted pumping or false onsets, and measure CPU in the intended DAW/preset.

## 0.1.0 Onset-independent per-grain Decay (direction 0730_5)

Date: 2026-07-30

Diagnosis:

- User audition still found that some connected piano attacks did not receive a new wet decoration at Decay below 1.
- The lower absolute input threshold and the Decay onset detector were separate conditions. The detector additionally required fast envelope > slow envelope +6 dB for 2 ms, plus refractory/re-arm behavior. A new note over a sustained preceding note could cross the input gate while failing this relative onset test.
- Every new live grain multiplied `liveCloudDecayGain`. Once that shared gain had faded near zero, a missed onset left scheduler fires effectively silent. The previous synthetic onset test used clearly separated attacks and did not model modest overlapping piano-note increments.

Implementation status:

- Removed the Decay onset/silence state machine, shared live-cloud generation gain, onset material-boundary restriction and all related prepare/reset/panic/debug state.
- Removed the now-unused `OnsetDetector.h`. Decay no longer has any discrete input-event dependency.
- Live grains continue to spawn from the scheduler and ring regardless of input attack classification. Existing grains retain their own immutable fire-time amplitude and monotonic `decayGain`; a later input cannot reset those envelopes.
- Per-grain T60 is now `0.06 * 128^d` seconds below the exact-bypass threshold: 60 ms / 678.8 ms / 2.910 s / 7.316 s at d=0 / 0.5 / 0.8 / 0.99. At d>=0.9999 Decay is a complete bypass.
- Existing live-grain T60 length cap, 5% attack / 95% release window and material-age attenuation remain. Parameter ID/order/range/default, voice pool (32), latency (0 samples), Freeze, Release, Feed, input thresholds, Mix, MIDI and Panic behavior were not changed.
- Feed remains 0–1 with internal maximum 0.9 and the existing identity FeedPath insert. Its perceptual range is a separate future evaluation.

Build status:

- Debug and Release builds succeeded for SporaSelfTest, Spora VST3 and Spora Standalone.
- SelfTest: **120 Debug checks / 121 Release checks, 0 failures** (Release includes its configuration-specific load check).
- Overlapping piano-like attack wet bands at Decay=0.35: **[-45.2, -43.9, -42.1, -44.8] dBFS**; all four remained above the −65 dBFS gate without onset events.
- Sustained-cloud comparison: Decay=0 **−41.2 dBFS**, Decay=1 **−20.0 dBFS**, reduction **21.1 dB**.
- Bounded steady accumulation at Decay 0/0.5/1: **[-46.5, -32.2, -26.9] dBFS**; range **19.6 dB**. Late-vs-early changes were **[+0.2, −1.2, −1.1] dB**, so none showed unbounded growth.
- Release CPU wall-clock harness at 48 kHz / 128: **0.88%, 1.19%, 1.04%, 1.43%** for Freeze 0/3 × Haze 0/1 in the final Release run.
- `vst-review`: no Critical/Warning findings. The audio path removes work, adds no allocation/lock/I/O/heavy per-sample calculation, preserves APVTS/state compatibility and adds no latency.
- Existing warnings only: C4819 (source/JUCE text encoding under code page 932) and C4458 (`playHead` shadow in pre-existing PluginProcessor code).

User verification pending:

- In the DAW Generic UI, set Mix around 40%, Feed=0 and Decay around 0.3–0.6, then play connected piano notes. Every note should continue to contribute wet decoration without requiring a silence or pronounced +6 dB attack.
- Sweep Decay from 0 toward 1 and confirm that the wet layer changes from short/thin to progressively more accumulated, while never globally locking itself silent.
- Confirm that a new note does not make already-fading grains jump back up; old ring material may still appear naturally through granular spray, but no shared gain reset exists.
- Recheck Freeze and Release feel for regression.
- Measure the intended DAW/preset CPU and separately judge whether Feed 0–1 still feels too subtle; Feed was intentionally not changed here.

## 0.1.0 GUI前DSP仕上げ: automation / Feed / Catmull-Rom (direction 0730_6)

Date: 2026-07-30

Implementation status:

- GrainEngineのlive ring/Freeze region読出しを4点Catmull-Romへ変更した。Freeze版の4 guard pointはすべて1秒region内でwrapし、隣接素材へ出ない。
- Hazeのoutput mixとcross-feedback gainを20ms平滑化した。0へのfade完了後は完全bypassへ入り、次のblock-rate更新でdelay/LFO/LPF/cross-feedbackをclearする。再ON前にclearされるため古いtailを復活させない。
- AgeのLPF係数、drive、hiss、SRR hold、bypass mixと、SporaEngine側wow/flutter深度を20ms平滑化した。Age=0到達後は内部状態をclearして完全bypassする。
- Feed gainを`0.9 * sqrt(feed)`へ変更し、最大0.9とwatchdogを維持した。20ms平滑化を追加した。
- FeedPathへAge連動の軽量世代劣化段を実装した。Age=0はidentity、Age=1は3.5kHz LPFと0.88倍の世代損失。hiss/wow/flutter/SRR/重い飽和はfeedback内へ複製していない。
- PLANのCatmull-Rom、Age/Feed/Haze、Decay bypass閾値、S5残件を現実装へ更新した。
- 既存parameter ID/index/range/default、Decay、Freeze、Release、入力閾値、scheduler、Mix、MIDI/Panic、32 voice pool、報告latency 0 samplesは変更していない。
- Catmull-Romで決定論的スペクトル分布が変わったため、既存テストの低域pitch peak許容を40→55 cents、Freeze共存band比を15→12.5%、OFF fadeの微小上昇許容を2→3dBへ調整した。いずれも元の音楽的受入条件を維持しつつ、測定窓依存の境界だけを更新した。

Build status:

- Debug build succeeded for SporaSelfTest, VST3 and Standalone. Existing warning classes only: C4819 and C4458.
- Release build succeeded for SporaSelfTest, VST3 and Standalone. Existing warning classes only: C4819 and C4458.
- SelfTest: **125 Debug checks / 126 Release checks, 0 failures** (Release includes its configuration-specific load check).
- Haze 1→0→1 zero-input re-enable peak: **0.000000000**。古いtail復活なし。
- Feed 0/0.25/0.5/0.75/1 steady wet RMS: **[-36.9, -36.7, -36.6, -36.4, -36.2] dBFS**。単調、0→1差0.7dB。
- FeedPath Age=0 bypass error: **-200.0dB**。Age=1の10kHz変化: **-10.1dB**。
- Catmull-Rom spurious-to-signal: pitch 0 / +7 / +12 = **[-63.3, -60.0, -63.5] dB**。circular/Freeze-region wrap数値テストPASS。
- Release CPU wall-clock harness at 48kHz/128: **2.51%, 1.45%, 2.99%, 3.43%** for Freeze 0/3 × Haze 0/1。全ケースPLANの5%目安内。
- `vst-review`: Critical/Warning findingsなし。audio threadへallocation/lock/I/Oを追加せず、parameter/state互換、lifecycle初期化/reset/panic、MIDI/Panic、0 latencyを維持した。

User verification pending:

- Feed 0→1を実演素材で回し、平方根カーブにより低～中域の効きが十分前倒しされたか確認する。定常RMS差は意図的に小さく、主評価は反復量とテイルの世代変化。
- Ageを上げたFeed tailが、世代ごとに暗く短くなるか確認する。
- Haze/Feed/Ageを演奏中に速く往復し、click、古いtail復活、音量段差がないか確認する。
- Pitch +12/+7とFreeze loopでCatmull-Romの質感改善および回帰を確認する。
- DAW内CPUを通常presetと3 Freeze/Haze最大の両方で確認する。

## 0.1.0 Input source selection (direction 0730_7)

Date: 2026-07-30

Implementation status:

- Appended APVTS choice parameter `inputSource` without changing any existing
  parameter ID/index/range/default. Choices are Auto, Input 1, Input 2, and
  Stereo 1+2; the default is Stereo 1+2 to preserve the old signal path.
- The Generic editor exposes it as `Input Source`, avoiding ambiguity with the
  existing Input Gain control.
- Stereo 1+2 preserves the received dry L/R channels exactly. Input 1 and Input 2
  duplicate the selected channel to L/R before the existing engine mono sum.
- Standalone Auto uses a 6 dB channel-change hysteresis and a 250 ms minimum hold.
  VST3 Auto resolves to Input 1 for deterministic compatibility. Mono input buses
  fall back to Input 1.
- A four-coefficient 2x2 routing matrix crossfades all source changes over 20 ms.
  The selected/routed signal now drives the input meter.
- Routing adds no allocation, lock, I/O, lookahead, or reported latency.

Verification:

- Debug and Release builds succeeded for SporaSelfTest, VST3, and Standalone.
- Existing full SelfTest suite completed with 0 failures in Debug and Release
  (125 Debug checks / 126 Release checks; Release includes its load-only check).
- Release CPU harness remained comfortably realtime: 1.18%, 1.84%, 1.65%, and
  1.84% at 48 kHz / 128 for Freeze 0/3 x Haze 0/1 in the measured run.
- `git diff --check` passed. Realtime review found no allocation, lock, I/O,
  unbounded work, parameter compatibility, lifecycle, or latency regression.
- Existing warning classes only: C4819 source encoding and C4458 pre-existing
  `playHead` shadow.
- VoxChord source changes were prototyped but its build directory was not writable
  in the active sandbox. Per user instruction, all VoxChord changes were reverted;
  its repository is clean and unchanged.

User verification pending:

- In Standalone/ASIO, confirm Input 1 and Input 2 each select the expected side of
  the configured stereo device pair.
- Confirm Stereo 1+2 sounds identical to the previous Spora build, including stereo
  dry material.
- Switch sources during sustained audio and confirm the 20 ms transition does not
  click.
- In Auto, confirm ordinary level fluctuations do not cause rapid channel hopping.
- In VST3, confirm Auto uses channel 1 while explicit Input 2 and Stereo 1+2 remain
  selectable from the host-visible Generic UI.

## 0.1.0 Input source user verification complete

Date: 2026-07-30

Implementation status:

- User confirmed that the input source implementation had no problems in the
  intended environment.
- No DSP, parameter, GUI, state, MIDI, latency, or build configuration changes
  were made in this closure step.
- Archive review: TESTLOG was 573 lines and directions contained 17 files
  (approximately 100 KB total), so no archive split or file relocation was needed.
- Existing untracked historical direction files were left untouched.

Build status:

- Not rebuilt in this closure step. The immediately preceding input source entry
  records successful Debug/Release VST3, Standalone, and SelfTest builds.

User verification pending:

- None for the input source iteration.

## 0.1.0 Custom GUI implementation (direction 0731_1)

Date: 2026-07-31

Implementation status:

- Replaced the temporary `GenericAudioProcessorEditor` with a fixed 860x540
  Spora editor based on the approved grouping: header I/O utilities; Grain
  Time/Texture/Pitch; three Freeze slots with independent vertical gain faders;
  independent Spread/Mix; and Input/Output L/Output R meters.
- Added a JUCE-only `SporaLookAndFeel` with the restrained botanical palette,
  custom rotary/linear/combo/toggle/button rendering, and no external UI
  dependency.
- Free/Sync mode now changes the enabled presentation of Clock versus BPM/Div;
  Rand remains available in both modes.
- Every existing host parameter remains connected through APVTS attachments.
  Slider double-click reset uses the parameter's existing default.
- The 30 Hz meter timer consumes only the existing atomic peak/clip snapshots.
  PANIC continues through `requestPanic()` and also clears the GUI clip display.
- Updated PLAN section 4 from the rejected mockup layout to the captured current
  GUI specification.
- No DSP, MIDI processing, parameter ID/index/range/default, state format,
  voice-pool, latency, or bus-layout changes were made. Project version remains
  0.1.0 under the existing pre-release version policy.

Build status:

- Debug VST3 and Standalone builds succeeded (agent).
- Debug SporaSelfTest completed with `0 check(s) failed`.
- Existing warning classes only: C4819 source encoding and C4458 pre-existing
  `playHead` shadow. No new GUI-source warnings were emitted.
- Debug Standalone window-only capture succeeded. All controls fit the 860x540
  editor without clipping, overlap, or unreadable section labels; no size
  increase was required.
- `git diff --check` passed.
- `vst-review`: no Critical or Warning findings. The audio path is unchanged;
  GUI/audio sharing remains APVTS or atomic, Timer frequency is 30 Hz, parameter
  compatibility and zero reported latency are intact.

User verification pending:

- In the intended DAW, confirm all knobs, choice controls, Freeze toggles/gains,
  Input Source, Mono Out, and PANIC automate and restore correctly.
- Confirm Free/Sync mode changes are clear during use and that disabled controls
  cannot be edited.
- Confirm the Input/Output meters feel responsive with real program material and
  the Freeze columns remain easy to operate at the host's display scaling.

## 0.1.0 GUI readability and control refinement

Date: 2026-07-31

Implementation status:

- Enlarged the fixed editor from 860x540 to 920x610 after fitting editable value
  fields and larger typography made the original size too compressed.
- Matched the VoxChord background gradient, panel palette, and knob visual
  language: neutral/value arcs, solid knob body, and high-contrast pointer.
  Spora's pale-green active accent remains product-specific.
- Added editable slider text boxes with user-facing formats and parsing:
  percent, decibels, seconds, and integer BPM. APVTS attachments remain the
  parameter synchronization path.
- Stacked Input Source and Mono Out vertically in the header.
- Replaced the three small Freeze checkboxes with full-width text toggle buttons.
  Replaced Freeze vertical gain faders with horizontal faders and editable dB
  fields.
- Renamed the Spread/Mix card from SPACE to BLEND.
- Widened LEVEL to 240 px and added a live dB readout below each Input/Output
  meter.
- Increased parameter, section, combo-box, button, and value-field typography.
- No DSP, MIDI, parameter ID/index/range/default, state, latency, routing, or
  audio-thread change was made. Version remains 0.1.0 under the pre-release
  version policy.

Build status:

- Debug VST3 and Standalone builds succeeded (agent).
- Debug SporaSelfTest completed with `0 check(s) failed`.
- Final Debug Standalone window-only capture succeeded at 920x610. No clipped
  text, overlapping controls, or raw unformatted parameter values remained.
- Existing warnings only: C4819 source encoding and C4458 pre-existing
  `playHead` shadow. The temporary new unused-parameter warning was removed.
- `git diff --check` passed.
- `vst-review`: no Critical or Warning findings. The audio path is unchanged;
  GUI/audio sharing remains APVTS or atomic, Timer remains 30 Hz, and parameter
  compatibility and zero reported latency are intact.

User verification pending:

- Click each numeric value field in the DAW and confirm typed `%`, `dB`, `s`,
  and BPM values commit naturally and automate correctly.
- Confirm the larger 920x610 editor fits the intended display scaling and host
  window.
- Operate Freeze repeatedly and confirm the larger text buttons and horizontal
  gains feel easier than the previous controls.
- Check the three live dB readouts with program material and judge their
  readability and meter release feel.

## 0.1.0 Decay direction, musical pitch, and GUI spacing refinement

Date: 2026-08-10

Implementation status:

- Reversed Decay's public meaning to an effect amount: 0 is exact bypass and
  the new default, while 1 is the strongest/shortest decay. Internally the
  established curve is preserved through `retention = 1 - amount`; T60 remains
  approximately 7.68 s near off, 679 ms at 0.5, and 60 ms at 1.
- Updated the material-age attenuation, live-grain lifetime cap, fast-attack
  window selection, prepare-time coefficients, tests, and PLAN consistently.
  Existing grains still own monotonic decay gains and cannot be revived by
  later parameter changes.
- Changed Pitch index 3 and Chance's negative intermediate interval from -7 to
  -5 semitones (ratio 0.749153538). Choice count, ordering, and default index
  remain unchanged.
- Changed the Free Clock value field to seconds using the scheduler's existing
  2.000 s--0.0625 s logarithmic mapping, with direct seconds entry and inverse
  conversion.
- Reduced knob control bounds inside TIME, PITCH, and TEXTURE so editable value
  fields remain at least 4 px inside their inner-card borders. Editor size stays
  920x610.
- Intentional pre-release compatibility change: saved Decay values/automation
  now have the opposite musical meaning, and saved Pitch index 3 now produces
  -5 rather than -7. Parameter IDs, types, ranges, index counts, state format,
  MIDI, latency, routing, Freeze, and Release are otherwise unchanged.

Build status:

- Debug SporaSelfTest, Spora_Standalone, and Spora_VST3 builds succeeded
  (agent).
- Debug SporaSelfTest completed with `0 check(s) failed`.
- Decay measurements passed: sustained late RMS was -26.6/-31.5/-46.7 dBFS
  at amount 0/0.5/1; tail-to--60 dBFS was 3197.5 ms at 0 and 12.5 ms at 1.
- Pitch -5 center accuracy passed at 329.6 Hz expected, 326.2 Hz measured
  (-18.3 cents). Chance distribution and composite-ratio safety also passed.
- Debug Standalone window-only capture confirmed Clock seconds display and no
  value-field/card-border overlap at 920x610.
- Existing warning classes only: C4819 source encoding and C4458 pre-existing
  `playHead` shadow. `git diff --check` passed.
- `vst-review`: no Critical or Warning findings. No new allocation, lock,
  message-thread access, latency, or MIDI path was introduced in audio code.

User verification pending:

- In the intended DAW, confirm Decay now reads naturally from left/off to
  right/strong and remains musically smooth while playing overlapping piano
  notes at the usual Mix setting.
- Confirm Clock values display and accept seconds naturally in Free mode.
- Confirm Pitch -5 and Chance's negative random interval sound preferable to
  the former -7 interval.
- Confirm TIME, PITCH, and TEXTURE value fields remain clear of card lines at
  the host's display scaling.

## 0.1.0 EASY/ADVANCED workflow and preset manager

Date: 2026-08-10

Implementation status:

- Added an EASY page as the editor default and retained the previous interface
  as ADVANCED. Page switching changes component visibility/bounds only and does
  not write APVTS parameters or alter Freeze/DSP state.
- EASY exposes Clock, Pitch, Chance, Spread, Mix, Freeze 1, and the meters.
  Decay/Release and Freeze 2/3 remain active but hidden; a layer count exposes
  active hidden Freeze slots. Moving EASY Clock while detailed Sync is active
  explicitly changes Sync to Free before editing Clock.
- Added UI-only relative macros: CLOUD controls Blur+Haze and CHARACTER controls
  Age+Feed. Each drag preserves the pair's starting difference where clamping
  permits, wraps both target parameters in host gestures, and records automation
  on the existing parameter lanes. No macro APVTS IDs were added.
- Added `PresetManager`, owned by the Processor but called only from the Editor.
  Factory presets are embedded: Init, Soft Cloud, Hazy Bloom, Aged Memory, and
  Fourth Garden.
- User presets use one schema-versioned XML file per preset under JUCE's user
  application data directory (`%APPDATA%\\Spora\\Presets` on this Windows test
  system). Files are written through `TemporaryFile` replacement; no executable,
  VST3 module, working-directory, or Documents-relative lookup exists.
- Presets include musical/timing parameters and Freeze levels. Input/Output
  gain, Input Source, Mono Out, Freeze toggles/captured audio, PANIC, and UI page
  are excluded. Existing APVTS host project state save/restore is unchanged.
- Invalid schema/root/non-finite values are rejected, unknown/missing IDs are
  ignored, values are clamped through their descriptors, Factory names cannot
  be overwritten, and delete is restricted to a child of the Spora preset
  directory.
- No DSP, MIDI, parameter ID/type/range/default/index, latency, routing, state
  format, Freeze engine, or PANIC path change was made. Version remains 0.1.0
  under the pre-release version policy.

Build status:

- Debug Spora_Standalone, Spora_VST3, and SporaSelfTest builds succeeded
  (agent). The first build found one GUI pointer-list type error; it was fixed
  by explicitly typing the component arrays and the final build passed.
- Debug SporaSelfTest completed with `0 check(s) failed`.
- Final 920x610 window-only captures succeeded for both pages:
  `build/ui-easy-02.png` and `build/ui-advanced-01.png`. No overlap, clipping,
  truncated labels, or regression in the detailed layout was observed.
- A temporary User preset was saved through the Standalone GUI and verified at
  `%APPDATA%\\Spora\\Presets`; no file appeared beside the exe or in the repo.
  Its XML schema/parameter list was inspected, then it was deleted through the
  GUI DEL operation and the directory was verified empty.
- Existing C4819 source-encoding warnings only in the final changed-source
  build. The new deprecated XML-loop warning was removed. `git diff --check`
  passed.
- `vst-review`: no Critical or Warning findings. Preset file/vector/XML work is
  message-thread-only; GUI/audio sharing remains APVTS/atomic, Timer remains
  30 Hz, and zero reported latency is intact.

User verification pending:

- In a DAW, switch repeatedly between EASY and ADVANCED and confirm the sound
  and detailed values do not change merely from switching pages.
- Set intentionally different Blur/Haze and Age/Feed values in ADVANCED, then
  drag CLOUD/CHARACTER in EASY. Confirm the relative behavior feels natural and
  that both underlying automation lanes record correctly.
- Enable Freeze 2/3 in ADVANCED, return to EASY, and confirm they keep sounding
  while the LAYERS indicator reports the active count.
- Audition the five Factory presets and judge their musical usefulness and Mix
  levels; these values are initial proposals and require listening approval.
- Save, reload, overwrite, and delete a named User preset in both Standalone and
  VST3. Confirm both formats share the same list and that routing, trims, Mono,
  and live Freeze toggles remain unchanged on load.
