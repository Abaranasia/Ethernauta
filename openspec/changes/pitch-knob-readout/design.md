# Design: Pitch knob readout in structural tuning modes

## Technical Approach

Exploration option 3. The core gets one pure function, `structuralTargetHz`, that computes the frequency for Degree, In chord (in a slot) and Chord Tone. `TuningEngine::targetHz` delegates to it, and `VoicePanel` calls it on the message thread from APVTS values. The UI never touches the engine. Three small helpers keep the two callers identical:
- `TuningEngine::rootNoteToHz`, taken from `setRoot`;
- `hzToMidiNote`;
- plugin-side `makeVoiceTuning`, taken from `processBlock`.

The knob shows the note through `setValue(..., dontSendNotification)`. The attachment's `noteText` renders it (`ParameterLayout.cpp:32-36`).

## Architecture Decisions

| Topic | Choice | Rejected | Rationale |
|---|---|---|---|
| Shared math | `structuralTargetHz` in `TuningEngine.h`, defined in `TuningEngine.cpp` (it reuses the anonymous `clampTo`, :18) | UI copies the formulas; UI asks the engine | Display and audio cannot drift apart. `rootHz_` and `memory_` are audio-thread only (`TuningEngine.h:73,118`). |
| No-target result | Returns `0.0` for Free, EqualTempered, Just, an In chord voice in no slot (including an out-of-range voice) and an unknown mode | `std::optional<double>` | The engine's targets are always > 0 (`TuningEngine.h:84`). Callers test `hz > 0.0`. This matches the proposal. |
| Engine delegation | Before the `switch` (`TuningEngine.cpp:113`): `if (s > 0.0) { mem.mode = tuning.mode; return s; }`. The Degree, Choir and ChordTone cases become `break` (Choir already breaks for a leftover voice, :153). | Calling it inside each case | One call. `mem.mode` side effects are the same: the three structural modes set `mem.mode = mode` (:115,155,165), a leftover voice sets Free (:174). `adoptPending` still runs first (:105). |
| Root Hz | `static double TuningEngine::rootNoteToHz(double midiNote, double cents = 0.0) noexcept` holds the current body of `setRoot` (:96-100). `setRoot` becomes `rootHz_ = rootNoteToHz(...)`. | A free function | Same clamp and NaN-to-A2 path. The UI passes the plain `root` value, as `processBlock` does (`PluginProcessor.cpp:79`). |
| Effective tuning | `ethernauta::plugin::makeVoiceTuning(const LinkedVoiceSettings&, const ChordGlobals&, double snapHysteresisCents) noexcept` in `ParameterLayout.h`. It holds the body of `PluginProcessor.cpp:118-135`, and `processBlock` calls it. | VoicePanel copies the clamps | A single mapping from raw values to `VoiceTuning`. It is pure and allocation-free, so it is safe on the audio thread. |
| Link resolution | The panel builds the settings from the `shown` voice: the source when linked (`VoicePanel.cpp:154`, resolved by the editor with `resolveLinkSource`, the same as `resolveLinkedSettings`). It calls `structuralTargetHz` with its own `voiceIndex_`. | The source's index | The chord slot is always the follower's own position, as for the badge (`VoicePanel.cpp:189-190`). A Chord Tone source gives the same note on the follower (Chord Tone has no slot). |
| Global inputs | The panel reads `root`, both `choir{n}_root`, both chords and both toggles from APVTS raw values. The editor only watches them. | New `showLinkSource` arguments | The panel already reads globals this way (`refreshChordBadge`, :194-196). The public API is unchanged. |
| Enable rules | `pitch_` is enabled when `!locked && !readout`. `degree_` is enabled when `!locked && mode == Degree` (the precedent is `toneActive`, :159). | Leaving Degree always enabled | The engine reads `degree` only in Degree (:114-117). |
| Readout flag | `pitchShowsReadout_` and `readoutValue_`. When readout ends, the stored pitch of `shown` is pushed back with `dontSendNotification`. | Writing the parameter | Same pattern as `linkLocked_` (:164-179). The stored pitch is never written. |
| Stale attachment push | (1) The existing async `refreshLinks` re-asserts the readout (`PluginEditor.cpp:128-135`). (2) A SYNCHRONOUS `pitch_.onValueChange` guard: while `pitchShowsReadout_` is set and the knob value differs from `readoutValue_`, it immediately calls `pitch_.setValue(readoutValue_, dontSendNotification)` and repaints. It never uses `sendNotification`. No re-entry flag is needed: `dontSendNotification` does not call `onValueChange` or the attachment. | Relying only on the async update; the guard merely resetting `readoutValue_` (superseded by task 3.4) | Verified in the JUCE 9.0.0 source: `SliderParameterAttachment::setValue` pushes with `slider.setValue(v, sendNotificationSync)` (`juce_ParameterAttachments.cpp:183-187`); `Slider::Pimpl::setValue` -> `triggerChangeMessage` -> `handleAsyncUpdate` runs the slider listeners (the attachment's own, `ignoreCallbacks` set) and THEN `owner.onValueChange` (`juce_Slider.cpp:237,351-374`), all synchronously. So the guard runs after every push, whatever the ordering against the editor's refresh, and the knob is already correct when `setValue` returns. No async lifetime (SafePointer) risk and nothing to pump in tests (the plugin build has no modal dispatch loop). A push of an equal value is a no-op in `Slider::setValue` (`juce_Slider.cpp:218`), so nothing needs correcting then. |
| Text box | Keep the default 80x20 box | Widening it | The same format already fits: `editor.png` shows "61.00 (C#4)". The user verifies readability while disabled (manual item). |
| Out-of-range note | The slider clamps to 12..96 (`ParameterLayout.h:173-174`). The tooltip shows the exact note and Hz. | Clamping in the core | `hzToMidiNote` stays a pure inverse. |

## Data Flow

    APVTS change (root, chord roots, chords, toggles, voice params)
      -> EthernautaEditor::parameterChanged -> refreshLinks (sync on the message thread) + triggerAsyncUpdate
      -> VoicePanel::showLinkSource(apvts, source)
           settings(shown) -> makeVoiceTuning -> structuralTargetHz(voiceIndex_, vt, rootNoteToHz(root))
           hz > 0 ? disable + setValue(hzToMidiNote(hz)) + tooltip : restore the stored pitch if the flag is set
    Audio: processBlock -> makeVoiceTuning -> targetHz -> structuralTargetHz (same function)

The order inside `showLinkSource` is: the enable loop, the tone and Degree gating, the badge, the link value push (:167-178), and finally the readout, so the readout wins for followers.

## Interfaces / Contracts

```cpp
// TuningEngine.h, after VoiceTuning. Pure, noexcept, any thread. 0.0 = no structural target.
double structuralTargetHz(int voice, const VoiceTuning& tuning, double rootHz) noexcept;
// Tuning.h. Inverse of midiNoteToHz (hzToMidiNote(midiNoteToHz(n)) == n within double tolerance). Finite for ANY
// input: 0.0 for hz that is not positive or is NaN (including -inf); a positive hz is first limited to the normal
// double range, so +inf and denormals give a finite, monotone note.
inline double hzToMidiNote(double hz) noexcept;

// ParameterLayout.h (plugin, pure, noexcept, allocation-free, any thread).
// The block-wide chord inputs, shared by every voice; built ONCE per block from the raw parameter values.
struct ChordGlobals {
    ethernauta::ChoirChord chords[kNumChoirs];  // chord type per choir (already clamped to a valid ChoirChord)
    bool on[kNumChoirs];                        // chord switched on (an off chord takes no voices)
    double roots[kNumChoirs];                   // raw chord-root parameter; 11 = Follow; the core sanitises it
};                                              // defaults: Major, on, Follow (kChordRootFollow)
// A chord parameter's raw value as a ChoirChord: lround, then clamped to 0..kNumChoirChords-1.
ethernauta::ChoirChord chordFromRaw(float raw) noexcept;
// The effective VoiceTuning: `s` = settings AFTER link resolution, `g` = chord globals. The chord arrays are taken
// from `g`, never from `s`, so a follower never copies a source's chord values (the signature enforces it).
ethernauta::VoiceTuning makeVoiceTuning(const ethernauta::LinkedVoiceSettings& s, const ChordGlobals& g,
                                        double snapHysteresisCents) noexcept;
```

`processBlock` and `VoicePanel::refreshPitchReadout` both build the tuning this way. The editor passes `0.0` as the hysteresis (the structural modes ignore it) and never calls the engine.

Each mode keeps its operand order exactly:
- Degree: `rootHz * d.ratio() * std::exp2(double(octave))`.
- Choir: `resolveChordRootHz(chordRootNote[chord], rootHz) * choirRatio(...) * exp2`.
- ChordTone: the same, with `chordToneRatio` and `toneChoir == 1 ? 1 : 0`.

The octave and degree clamps are the same as `TuningEngine.cpp:110,116`.

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/ethernauta/Tuning.h` | Modify | Adds `hzToMidiNote` |
| `Source/core/include/ethernauta/TuningEngine.h` | Modify | Adds the `structuralTargetHz` declaration and `rootNoteToHz`; updates the doc comment |
| `Source/core/src/TuningEngine.cpp` | Modify | Defines both functions; `setRoot` and `targetHz` delegate |
| `Source/plugin/ParameterLayout.h` | Modify | Adds `ChordGlobals`, `chordFromRaw` and `makeVoiceTuning` |
| `Source/plugin/PluginProcessor.cpp` | Modify | `processBlock` uses them (no change in behaviour) |
| `Source/plugin/VoicePanel.h/.cpp` | Modify | Adds the flag and cache, `refreshPitchReadout`, the synchronous `onValueChange` guard and Degree gating; rewrites the comment at :71-72 |
| `Source/plugin/PluginEditor.cpp` | Modify | `watchedParameterIds` adds `kRootParamId` and `kChoirRootParamIds[c]` |
| `tests/test_voice_target.cpp` | Create | Core tests |
| `tests/CMakeLists.txt` | Modify | Registers the new file after `test_chord_role.cpp` (:39) |
| `tests/plugin/test_plugin_params.cpp` | Modify | Updates the pins at :802-804 and :872-874 (Degree disabled while Free); adds the readout tests |
| `README.md` | Modify | Rewrites :55 and adds the readout note |

## Testing Strategy (strict TDD, RED first)

| Layer | Tests |
|---|---|
| Core `test_voice_target.cpp` | Hand formulas per mode, checked with `==`, for `structuralTargetHz` and for `targetHz` after `setRoot`. Cases cover: every degree and octave in -3..3; clamps at degree 40 and -1 and octave ±9; Follow vs absolute chord root; both slots and chord toggles; a leftover voice returns 0 while `targetHz` returns `freeHz`; Chord Tone on an off chord; Note 4 of a triad returns the root; Free, 12-TET and Just return 0. Also: hysteresis and snap memory are unchanged after a structural/Just sequence (the existing `test_snap` and `test_tuning_voice` stay green); `rootNoteToHz` equals `rootHz()` for NaN, ±inf, -5, 200 and 45; the `hzToMidiNote(midiNoteToHz(n))` round trip; `hzToMidiNote(0 or NaN) == 0`. |
| Plugin `test_plugin_params.cpp` | Disabled knob with the expected value (`Approx(...).margin(0.006)`) for Degree, In chord (slot) and Chord Tone. The stored pitch is untouched (CountingListener count is 0). The stored pitch comes back when switching to Free. Root, chord root, chord type and chord toggle changes refresh the readout. A slot voice vs a leftover voice (both toggles off). A linked follower whose source is In chord gets the follower's own slot, and one whose source is Chord Tone gets the same note. Degree is enabled only in Degree. Writing the stored pitch while in readout keeps the readout. The tooltip contains the Hz. `makeVoiceTuning` clamps match the old mapping. |

## Threat Matrix

N/A. There is no routing, shell, subprocess, VCS/PR automation, executable-file classification or process-integration boundary.

## Clang -Werror Pitfalls

- Use explicit `static_cast<double>` for float atomics and `static_cast<std::size_t>` for array indices.
- `-Wswitch-enum` (JUCE flags): list every `TuningMode` case.
- `-Wshadow`: do not name locals `hz`/`note` where members exist; do not shadow the lambda `plain`.
- No unused variables after removing the `octave` uses.
- `-Wfloat-equal` is not enabled. Exact `==` in tests is intended.

## Migration / Rollout

No migration is required: there are no new parameters, no state change and no schema bump.

## Size Forecast

About 520 changed lines (core about 60, plugin about 140, tests about 300, docs about 20). This is under the 800 budget, so it ships as one PR. Batch 1 (core and helpers) alone was about 800 changed lines because of a 468-line new test file, so the work is committed in two batches, each with its own review budget.

## Open Questions

- [ ] The user must check visually that the disabled knob is readable and the tooltip shows on a disabled slider. Neither can be checked in the automatic run.
