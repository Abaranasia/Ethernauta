# Ethernauta

A JUCE + C++ drone synthesizer with six independent drone voices. Each voice has a waveform selector,
a latch switch (the voice keeps sounding until toggled off), a gain fader and a pitch control.

Status: step 5, slice 1. Six independent voices (`Voice 1`..`Voice 6`), click-free waveform switching, an
output headroom stage, a shared-root tuning engine (free, 12-TET, just, degree, choir, chord tone) with glide, snap
controls, choir tuning (3- and 4-note chords from the shared root, each with an on/off toggle), slow per-member choir drift, a master volume, a Latch All button, voice linking, per-voice chord role badges, per-chord roots and plugin-layer tests.
No general modulation or roughness model yet.

License: AGPL-3.0-or-later, see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Structure

| Path | Contents |
|---|---|
| `Source/core` | `ethernauta_core`: JUCE-free, real-time-safe C++17 static library. `Oscillator` (PolyBLEP sine/saw/square, triangle; 5 ms waveform crossfade), `ParamSmoother`, `LatchGate`, `DroneVoice`, `VoiceParams`, `MasterStage`, `MasterVolume` (smoothed output level), `Tuning` (math + just table), `Choir` (chord ratios and the in-order voice resolver), `TuningEngine` (incl. the Chord Tone mode), `DriftLfo` (slow choir drift source), `VoiceLink` (pure voice link resolver), `ChordRole` (pure chord role of a voice, for the editor badge) |
| `Source/plugin` | `EthernautaPlugin` (VST3 + Standalone): processor, editor, `VoicePanel`, parameter layout |
| `tests` | Catch2 v3 tests for the core, plus a guard that the core links no JUCE |
| `tests/plugin` | Opt-in Catch2 tests of the real processor, parameter layout, state and editor (needs `ETHERNAUTA_BUILD_PLUGIN=ON`) |
| `cmake` | Warning policy, pinned JUCE fetch, JUCE-link guard script |
| `docs/research` | Research notes |
| `troubleshooting` | Solved-bug knowledge base |
| `.claude/skills`, `AGENTS.md` | Agent skills and conventions |

Design notes:

- `DroneVoice::process()` **adds** into the output buffer (clear once, loop over voices).
- Gain is in dB; at or below -60 dB the voice is exactly muted. Pitch is a fractional MIDI note plus cents (default A2 = 110 Hz).
- Block-size independent: any block split renders bit-identical audio.
- Six voices: `kNumVoices` in `Source/plugin/ParameterLayout.h` is the single count used by the layout, processor and editor.
- Parameter IDs are stable strings per voice: `v1_wave`, `v1_latch`, `v1_gain`, `v1_pitch`, `v1_tuning`, `v1_degree`, `v1_octave` ... `v6_*`, plus `v1_snap` ... `v6_snap` and the globals `root`, `snap_hysteresis`, `choir1_chord`, `choir2_chord`, `choir_drift`, `master_gain`, `v1_link` ... `v6_link`, and `choir1_on`, `choir2_on`, and `v1_tonechord`, `v1_tonenote` ... `v6_tonechord`, `v6_tonenote`, and `choir1_root`, `choir2_root` (76 parameters). Parameter order is append-only because hosts may automate by index: `v1..v6` wave/latch/gain/pitch first (the original layout), then `v1..v6` tuning/degree/octave, then `root`, then `v1..v6` snap and `snap_hysteresis`, then `choir1_chord`, `choir2_chord`, then `choir_drift`, then `master_gain`, then `v1..v6` link, then `choir1_on`, `choir2_on` (indices 60-61), then `tonechord`, `tonenote` voice by voice (indices 62-73), then `choir1_root`, `choir2_root` (indices 74-75; state schema 10); new parameters are appended, never inserted. Defaults: sine, unlatched, -12 dB; pitches form an open A-major stack (A2 E3 A3 C#4 E4 A4); tuning Free.
- Headroom: the summed voices pass through a fixed -6 dB trim and `tanh`, so six latched full-gain voices stay within [-1, 1]; silence stays exactly 0.
- A waveform change while sounding crossfades over 5 ms (no click); while idle it switches instantly. A gain change while idle (or at latch) never ramps.

## Tuning engine

All voices are tuned from ONE shared root (never neighbour to neighbour), so just intervals cannot
accumulate comma drift. The root is the global `root` parameter (MIDI note 12..96, whole notes,
default 45 = A2 = 110 Hz). Each voice picks a mode (`v{n}_tuning`):

| Mode | Target frequency of the voice |
|---|---|
| Free (default) | the voice's own `pitch` parameter, as before; root, degree and octave are ignored |
| 12-TET | `pitch` snapped to the nearest equal-tempered semitone relative to the root, plus `octave` octaves |
| Just | `pitch` snapped to the nearest entry of the 16-entry just scale relative to the root (octave kept), plus `octave` octaves |
| Degree | `root * ratio(degree) * 2^octave`; `pitch` is ignored |
| In chord (called Choir in code) | `root * ratio(chord, member) * 2^octave`; `pitch` is ignored (see below) |
| Chord Tone | `root * ratio(chord, note) * 2^octave` for one chosen note of chord 1 or 2; `pitch` is ignored (see below) |

- `v{n}_degree` indexes the table in `Tuning.h`: 0..15 are the octave-reduced 5-/7-limit intervals sorted by cents (`1/1` ... `15/8`), 16 is `2/1`, 17..32 are harmonic partials 1..16. The order is frozen; entries may only be appended.
- `v{n}_octave` is an integer -3..+3 added to the tuned result.
- Snapping uses 3 cents of hysteresis: a voice leaves its grid point only when another is more than 3 cents closer, so jitter at a midpoint cannot flap it. A root change re-snaps Free-pitch voices on the new grid; Degree voices keep exact ratios to the root and transpose with it.
- Frequency changes glide: while a voice sounds, its frequency moves to the new target with a one-pole of 80 ms in the log (cents) domain, so retuning does not click. An idle voice jumps straight to its target. The glide also applies to the plain pitch knob. It advances per sample, so rendering stays bit-identical for any block size.
- The pitch dial is the value to tune in Free, 12-TET and Just. In Degree, In chord (in a chord slot) and Chord Tone the engine ignores it, so the dial is disabled and shows the note the voice plays instead (for example `55.87 (A3)`, the nominal note: no drift, no glide). The stored pitch is never changed and comes back when the voice leaves those modes. A voice set to In chord but in no active slot plays its own pitch, so its dial stays enabled. The dial stops at notes 12 and 96; hover over it to see the exact frequency in Hz. A linked voice shows the note of its own chord slot. The Degree selector is enabled only in Degree mode.
- State schema 2 added these parameters; state saved by schema 1 loads with the tuning parameters at their defaults.
- Out of scope for this slice: root cents, modulation, roughness model.

### Choir tuning

A choir is a musical chord: a group of voices tuned together from the one shared root (never neighbour to neighbour, so no comma drift). Each chord has 3 or 4 notes (member 0 = root). Set a voice's Tuning to `In chord` (named `Choir` in earlier builds; the fifth `v{n}_tuning` choice, index unchanged) and pick the chords with the global `choir1_chord` / `choir2_chord` (editor: "Chord 1" / "Chord 2", with a hint line underneath and tooltips on the chord controls and the voice Tuning, Chord and Note selectors):

| Chord | Notes | Root | 2nd | 3rd | 4th |
|---|---|---|---|---|---|
| Major (default) | 3 | 1/1 | 5/4 | 3/2 | |
| Minor | 3 | 1/1 | 6/5 | 3/2 | |
| Septimal Minor | 3 | 1/1 | 7/6 | 3/2 | |
| Supermajor | 3 | 1/1 | 9/7 | 3/2 | |
| Sus2 | 3 | 1/1 | 9/8 | 3/2 | |
| Sus4 | 3 | 1/1 | 4/3 | 3/2 | |
| Maj7 | 4 | 1/1 | 5/4 | 3/2 | 15/8 |
| Min7 | 4 | 1/1 | 6/5 | 3/2 | 9/5 |
| Dom7 | 4 | 1/1 | 5/4 | 3/2 | 7/4 (harmonic seventh) |
| Add9 | 4 | 1/1 | 5/4 | 3/2 | 9/4 |

- Chords fill the voices in order: choir 1 takes voices 1..n1 (n1 = its size), choir 2 takes the next n2 voices. Two triads give voices 1-3 and 4-6, as before; Maj7 + Major gives 1-4 and 5-6 (the third note of choir 2 does not fit and does not exist). The assignment is positional (`resolveChoirSlot` in `Source/core/include/ethernauta/Choir.h`) and independent of any voice's tuning mode: a voice sits in its slot even when it is not in Choir mode, and only Choir-tuned voices use the chord ratio.
- Chord on/off: the global bools `choir1_on` / `choir2_on` (editor: an "On" toggle next to each chord selector, default on) switch a chord off. An off chord takes ZERO voices, so the fill skips it: with choir 1 off, choir 2 starts at voice 1; with both off no voice is in a chord. With both on the layout is exactly as above, so existing presets sound the same.
- Leftover voices: a Choir-tuned voice that sits in no active chord slot plays like Free (its own `pitch`, no chord, no drift, `octave` ignored). This is reachable in the plugin: switch a chord off, or use a four-note choir 1 with choir 2 off (voices 5-6 are left over). The voices of an off chord are not special: they are simply in no chord, so they fall back to their own pitch when Choir-tuned. Other tuning modes are unaffected on every voice.
- `v{n}_octave` still transposes each voice; `pitch` is ignored in Choir mode. The chord order is frozen (`Choir.h`); entries may only be appended (the six new chords were appended after Supermajor).
- State schema 4 added the chord parameters; older state loads with both chords at Major. State schema 8 added the on/off toggles; older state loads with both chords on. Appending chord choices needs no schema bump: the state stores the choice index, so earlier presets load to the same chord.

### Chord Tone tuning

A free voice can tune itself to one note of a chord instead of sitting in a chord slot. Set the voice's tuning to `Chord Tone` (the last `v{n}_tuning` choice, appended after In chord) and pick the chord and the note with `v{n}_tonechord` (`Chord 1` default, `Chord 2`) and `v{n}_tonenote` (`Note 1` default = the root, up to `Note 4`). Editor: the voice panel has a "Chord" and a "Note" selector under the Degree selector, enabled only while the voice's tuning is Chord Tone.

- The voice plays `root * ratio(chord, note) * 2^octave`: the same ratio table as Choir, the shared root, and the voice's `v{n}_octave` dial shifts it up or down (-3..+3). `pitch` is ignored.
- It follows the chosen choir's CURRENT chord type live: changing `choir1_chord` retunes the voice with the usual 80 ms glide. It keeps following when that choir is switched OFF (`choir1_on` / `choir2_on`), so a chord can be muted while its notes still sound on free voices.
- A note past the chord's size (Note 4 of a triad) resolves to the root. This is the same sanitising contract as `choirRatio` / `choirEntry` (`chordToneRatio` in `Source/core/include/ethernauta/Choir.h`).
- Chord Tone voices are free voices: they get no choir drift (drift stays limited to Choir-tuned voices in an active chord) and they do not use chord slots by position. The slots stay positional as before, and only Choir-tuned voices use the chord ratio.
- Entering or leaving Chord Tone clears the voice's snap memory, exactly like Choir, so a later Just selection starts fresh.
- Voice linking: `tonechord` and `tonenote` are linked fields. A follower copies them together with the source's tuning, so a follower of a Chord Tone voice plays the same note; its selectors are locked and show the source's values.
- State schema 9 added these parameters; older state loads with every voice on Chord 1, Note 1.

### Chord roots

Each chord can have its own root: `choir1_root` and `choir2_root` (whole notes 11..96, default 11). The value 11 is shown as `Follow` and means "use the global `root`"; 12..96 are absolute notes (middle C = C4, so 52 is E3) that do not move when the global root changes. Only voices tuned to `In chord` or `Chord Tone` use it; Free, 12-TET, Just and Degree (and their snap keys) stay relative to the global root. A Chord Tone voice pointing at a chord that is switched off still uses that chord's root. Chord roots are global: a linked voice does not copy them. A change glides over the usual 80 ms like any target change. State schema 10 added these parameters; older state loads with both chords on Follow, which sounds exactly as before. Editor: a "Chord 1 root" and a "Chord 2 root" slider in a row under the chord row.

### Chord role badges

Each voice panel shows a small badge under its title saying how the voice relates to the chords. It is informational only: no audio, parameter or state change, and nothing to automate. The text carries the meaning; the colour is only a scanning aid (orange = chord 1, sky blue = chord 2, grey = free; Okabe-Ito colour-blind-safe accents).

| Voice state | Badge |
|---|---|
| Tuning In chord, voice sits in an active chord slot | `Chord 1 · Note 2` in that chord's colour (chord number, then member number) |
| Tuning In chord, voice in no active slot (falls back to its own pitch) | `Free` (grey; tooltip "No chord slot: playing own pitch") |
| Tuning Chord Tone | `→ Chord 1 · Note 3` in the followed chord's colour; the note is the EFFECTIVE one (Note 4 of a triad shows Note 1) |
| Chord Tone and the followed chord is switched off | the same text plus ` (off)`: the voice keeps following the chord |
| Any other tuning | `Free` (grey) |

- The badge uses the voice's effective settings: a linked follower shows the source's tuning and tone settings, but its OWN position for the chord slot (`describeVoiceChordRole` in `Source/core/include/ethernauta/ChordRole.h`, pure and real-time safe).
- It refreshes on the message thread whenever a voice's tuning or tone settings, either chord, either chord toggle or a link changes. The text is also the badge's accessible title.

### Choir drift

The global `choir_drift` (0..6 cents, step 0.1, default 0 = off; editor: "Drift", second row) makes every Choir-tuned voice that sits in a chord wander by up to +-depth cents so the members of a choir are not perfectly static. Other tuning modes never drift, and depth 0 renders bit-identically to a synth without the feature.

- The offset is added in the cents domain, per sample, on top of the tuned target and the retune glide; the tuned grid itself never changes.
- Each voice has its own generator (`DriftLfo`): the mean of two sines at slow, incommensurate rates (0.05-0.19 Hz, different per voice index) with fixed start phases, so voices never lock and every run is identical (no random numbers, no clock). The value depends only on the number of samples a voice has sounded, so rendering stays bit-identical for any block size.
- The depth is smoothed (250 ms one-pole), so changing the knob or leaving Choir mode fades the drift in or out without a click. While a voice is idle there is no drift: it sits exactly at its target, and the drift clock continues where it stopped when the voice sounds again. `prepare()` and `reset()` restart it.
- State schema 5 added this parameter; older state loads with drift off.

### Master volume and Latch All

The global `master_gain` (-60..0 dB, step 0.1, default 0 dB; editor: "Master", third row) is the final output level. It is applied after the tanh master stage, so the output stays within [-1, 1] at every setting (there is deliberately no boost); at -60 dB the output is exactly muted. At 0 dB the gain is exactly 1.0 and the output is bit-identical to a build without the control. The gain is smoothed (20 ms one-pole, `MasterVolume`), applied to every output channel, and rendering stays bit-identical for any block size. State schema 6 added this parameter; older state loads at 0 dB.

"Latch All" (editor, third row) is a button, not a parameter: it sets the six existing `v{n}_latch` parameters through the parameter tree (host-visible, automatable gestures). When every voice is latched it reads "Unlatch All" and unlatches them all; otherwise it reads "Latch All" and latches them all. The label follows the latch toggles, automation and state loads.

### Voice linking

Each voice has a `v{n}_link` choice (editor: "Link" row, between Latch and Tuning): None (default), V1 ... V6. A voice linked to a source voice plays the source's waveform, gain, pitch, tuning, degree, octave, snap strength and Chord Tone chord and note; the global snap hysteresis, choir chords and chord on/off toggles stay global. Rules:

- Linking is one-way and has no offsets. The latch is never copied: each voice keeps its own latch, so a follower sounds only when it is latched itself.
- No chains: if the chosen source is itself linked, or a voice selects itself, the link is ignored and the voice uses its own values. The list is the same for every voice (a voice's own entry is greyed out in the editor) and a self-selection counts as None.
- The follower's stored parameters are never overwritten; the resolve happens per block in `processBlock` from the parameter atomics (`resolveLinkedSettings` in `Source/core/include/ethernauta/VoiceLink.h`, no allocation, locks or exceptions), so choosing None again restores the voice's own sound.
- Each voice keeps its own drift LFO and glide state (no phase lock), so a follower in Choir mode still drifts independently.
- Editor: while a valid link is in effect the linked controls are disabled and show the source's values (display only, nothing is written to the follower's parameters); the latch and the link selector stay editable.
- State schema 7 added these parameters; older state loads with every link at None.

## Build and test

Default build: core and tests only, no JUCE needed (Catch2 is fetched at a pinned commit).

```
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

Plugin build (opt-in, use a separate directory). JUCE is taken from `ETHERNAUTA_JUCE_DIR`
(default `../../JUCE`, relative to this repo); if absent, pinned JUCE 9.0.0 is fetched.

```
cmake -S . -B build-plugin -DETHERNAUTA_BUILD_PLUGIN=ON
cmake --build build-plugin --config Debug --target EthernautaPlugin_Standalone EthernautaPlugin_VST3
```

Plugin-layer tests (opt-in, Catch2 linked against the plugin's shared-code target, so they use the real
`AudioProcessor`; Catch2 is already a dependency, no second framework). Building them also builds the
core tests in the same directory:

```
cmake --build build-plugin --config Debug
cmake --build build-plugin --config Debug --target ethernauta_plugin_tests
ctest --test-dir build-plugin -C Debug --output-on-failure
```

CPU budget test (`[cpu]`, in `tests/plugin/test_plugin_cpu.cpp`): renders six sounding voices in a
worst-case configuration and fails if the audio thread's real-time factor gets grossly worse. It only
measures in optimized builds (it reports as skipped in Debug), so run it from a Release build:

```
cmake -S . -B build-plugin-release -DETHERNAUTA_BUILD_PLUGIN=ON
cmake --build build-plugin-release --config Release --target ethernauta_plugin_tests
ctest --test-dir build-plugin-release -C Release -R "CPU budget" --output-on-failure -V
```

Using a local JUCE (`ETHERNAUTA_JUCE_DIR`) bypasses the pinned download and prints a CMake warning.

Host validation: `pluginval --strictness-level 10 --timeout-ms 120000 --validate <path to Release .vst3>`
(built above; the `.vst3` is under `build-plugin-release/Source/plugin/EthernautaPlugin_artefacts/Release/VST3/`).
CI runs this in the informational job `windows-msvc-plugin-release` with pluginval v1.0.4, downloaded
hash-pinned (see `ci.yml`), and uploads the log as the `pluginval-log` artifact. GUI tests are kept on
(`--skip-gui-tests` is the fallback if they hang on a headless runner).

Other options: `-DETHERNAUTA_JUCE_DIR=<path>`, `-DETHERNAUTA_JUCE_FETCH=OFF`, `-DETHERNAUTA_SANITIZE=ON` (clang/gcc).

## Building the Windows installer

Prerequisite: [Inno Setup](https://jrsoftware.org/isinfo.php) 6 or 7 (for example `scoop install extras/inno-setup`).
The script finds `ISCC.exe` on `PATH` or in the usual install folders; otherwise pass `-IsccPath`.

```
powershell -ExecutionPolicy Bypass -File scripts/build-installer.ps1
```

It reads the version from `project(Ethernauta VERSION ...)` in `CMakeLists.txt`, builds the Release VST3 and
Standalone in `build-plugin-release`, checks the artefacts, compiles `installer/Ethernauta.iss` and prints the
path and SHA256 of `installer/Output/Ethernauta-<version>-Windows-x64-Setup.exe` (gitignored; publish it as a
GitHub Release asset). What it installs (64-bit Windows only, administrator rights required):

| Component | Location |
|---|---|
| VST3 plugin | `C:\Program Files\Common Files\VST3\Ethernauta.vst3\` (whole bundle folder) |
| Standalone app | `C:\Program Files\Ethernauta\Ethernauta.exe` plus a Start Menu entry |
| `LICENSE`, `THIRD_PARTY_NOTICES.md` | `C:\Program Files\Ethernauta\` (always) |

Both components are selectable; the uninstaller removes everything it installed. The installer is NOT code
signed yet, so Windows SmartScreen will warn on first run: click "More info", then "Run anyway". Signing is a
later step (the marked spot is in `scripts/build-installer.ps1`). The source-code URL shown in the installer is
`SourceUrl` at the top of `installer/Ethernauta.iss`. The `AppId` GUID in that file must never change.

## Roadmap

1. One voice (done).
2. Six independent voices (done).
3. Autotune / harmonic tuning (slice 1 done: shared root, modes, glide).
4. Choirs (slice 1 done: triads from the shared root; slice 2 done: more chord types, 3- or 4-note chords filling voices in order; slice 3 done: slow per-member drift; timbre/formants and linking later). Chord Tone slice 2 of 3 done: a free voice follows one note of a chord. Chord feedback slice 3 of 3 done: per-voice chord role badges (chords and free voices). Per-chord root done: each chord can follow the global root or use its own note.
5. Linking voices to replicate one voice's setup (slice 1 done: one-way links of the per-voice sound and tuning settings; offsets and chains deliberately out of scope).
6. Release hardening: pluginval level 10 in CI, CPU budget test, license decision (done: AGPL-3.0-or-later), Windows installer (done: Inno Setup, VST3 + Standalone, unsigned). Still open: code signing, macOS/AU.

Testing status (what is covered and what is pending) is tracked in `.claude/skills/juce-plugin-testing/SKILL.md`.

## License

Copyright (C) 2026 Ethernauta contributors. Licensed under the GNU Affero General Public License,
version 3 or (at your option) any later version (see [LICENSE](LICENSE)). The plugin build links JUCE
under its AGPLv3 option; third-party components and their licenses are listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
