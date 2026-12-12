# Exploration: per-chord-root

> Copied faithfully from Engram observation #816 (`sdd/per-chord-root/explore`). The explorer had no file-write tool.

## Root consumers (`TuningEngine.cpp` `targetHz`)

- Degree (line 115), Just (118/132/134), 12-TET (137/147; keyHz 55-62) -> keep the GLOBAL root.
- Choir (154, `chord[slot.choir]`) and ChordTone (162, `chord[toneChoir]`, keeps following an OFF chord) -> use the chord's root.
- A leftover Choir voice falls to Free (151 break -> 168): no root involved.
- `resolveChoirSlot` (`Choir.h:84`) is positional and has no root.
- Hysteresis/snap keys exist only in Just/12-TET, relative to the global root; Choir/ChordTone hold no snap key.
- Drift is additive cents and independent (`PluginProcessor.cpp:135`).
- `ChordRole.h:24` has no root.
- Links: `resolveLinkedSettings` copies per-voice fields only; chords/toggles/hysteresis are global (`PluginProcessor.cpp:84-126`).
- `processBlock`: `setRoot` per block (line 77).
- Glide: `DroneVoice` `kGlideSeconds` 0.08 (`DroneVoice.h:64`) glides any target change while sounding, so a chord-root change glides for free. No root smoother exists.

## State / layout

- `kStateSchemaVersion` 9 (`ParameterLayout.h:36`).
- `setStateInformation` (163-191) does an explicit `reset*ToDefaults` per missing schema (`replaceState` does not reset absent params).
- 74 params, indices 0..73 (tone 62..73); `kNumGlobalParams` 8 -> 10; `kTotalParams`. Next free indices: 74, 75.
- Root is `AudioParameterFloat` 12..96, step 1, default 45 (`ParameterLayout.cpp:39-46`).

## Options

- (a) Two int params `choir1_root` / `choir2_root`, range [11..96], 11 = Follow (default), custom string via `AudioParameterIntAttributes` (verify in pinned JUCE 9). **Recommended.** Variant: `AudioParameterChoice` of 86 note names.
- (b) bool follow + int per chord (4 params, no sentinel, more surface).
- (c) Semitone offset -24..+24, default 0 (no sentinel, but cannot express "Chord 2 on E").

## Core API

- Add `VoiceTuning::chordRootNote[2]` (follow default), parallel to `choirChords` / `choirOn`.
- Pure helper `resolveChordRootNote` / `...Hz` in `Choir.h`, reusable by the follow-up pitch display.
- `targetHz` / `setRoot` signatures unchanged.
- Follow must equal `rootHz_` exactly (bit-identical defaults).

## Tests to extend

- Core: `test_choir.cpp`, `test_tuning.cpp`, `test_snap.cpp`, `test_tuning_voice.cpp`, `test_chord_role.cpp`, `test_voice_link.cpp`.
- Plugin: `test_plugin_audio.cpp` (248, 270, 293, 376, 394, 415-541); `test_plugin_params.cpp` (order test 25-69, indices 161, `kTotalParams` line 30, editor 433+/501+); `test_plugin_state.cpp` (migration template 359/509, round-trip 389/550).

## Editor

- Root slider `PluginEditor.cpp:10-16`, layout 159-160.
- Chord row 163-172 is nearly full (950 of 960 px): needs a new row or a narrower Drift slider.
- `kChoirBarHeight` `PluginEditor.h:27`, `setSize` line 85. Never visually reviewed.
- Add the new IDs to `watchedParameterIds`.

## Recommendation

Option (a). Slices: core TDD -> params (74, 75, schema 10, `resetChordRootParametersToDefaults`, version hint 10) -> editor + docs.

Risks: index append-only, sentinel never reaching `pitchToHz`, clang -Werror (`size_t` casts), editor layout.
