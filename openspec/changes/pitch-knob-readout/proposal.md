# Proposal: Pitch knob readout in structural tuning modes

## Intent

In In chord, Chord Tone and Degree the engine ignores the pitch knob, yet the knob stays editable and shows a stale stored pitch (screenshot-confirmed on Chord Tone voices). Users cannot tell which note a voice plays. The knob should lock and show the note the chord or degree actually produces.

## Scope

### In Scope
- Core: pure `structuralTargetHz(voice, VoiceTuning, rootHz)` (0 when not structural), a static root-note-to-Hz shared with `setRoot`, and `hzToMidiNote` in `Tuning.h`. `TuningEngine::targetHz` uses it, bit-identically.
- Editor: when the EFFECTIVE tuning (after links) is In chord in an active slot, Chord Tone or Degree, the pitch knob is disabled and shows the played note, plus an exact-Hz tooltip. The stored pitch is restored on exit.
- Degree selector enabled only when the effective tuning is Degree.
- Refresh on global root and both chord-root changes.
- Tests (core exact-equality, plugin readout/enable/restore; two Degree-enabled pins change deliberately), README and comment updates.

### Out of Scope
- Audio-path behaviour, new parameters, state/schema changes.
- Live per-voice frequency meter; showing drift or glide.

## Capabilities

### New Capabilities
- `pitch-knob-readout`: which modes lock the pitch knob, what it shows, link resolution, restore rules, Degree selector gating.

### Modified Capabilities
- None (`openspec/specs/` is empty).

## Approach

Exploration option 3: one pure core function for engine and UI, so display and audio share the same formula. The UI computes it on the message thread from APVTS values and never calls the engine (`rootHz_` is audio-thread only). Display via `pitch_.setValue(hzToMidiNote(hz), dontSendNotification)`, so the attachment's existing `noteText` renders `55.87 (A3)`. A `pitchShowsReadout_` flag mirrors `linkLocked_`. Followers use the source's settings with their own voice index.

## Affected Areas

| Area | Impact | Description |
|------|--------|-------------|
| `Source/core/include/.../Tuning.h`, `TuningEngine.{h,cpp}` | Modified | New helpers; `targetHz` refactor (`Choir.h` is not touched) |
| `Source/plugin/ParameterLayout.h`, `PluginProcessor.cpp` | Modified | `makeVoiceTuning`, `ChordGlobals`, `chordFromRaw` shared by `processBlock` and the editor |
| `Source/plugin/VoicePanel.{h,cpp}` | Modified | Readout, enable gating, flag, comment |
| `Source/plugin/PluginEditor.cpp` | Modified | `watchedParameterIds` |
| `tests/`, `tests/plugin/test_plugin_params.cpp` | Modified | New tests; pins ~802-804, ~872-874 |
| `README.md` (~55) | Modified | Docs |

## Risks

| Risk | Likelihood | Mitigation |
|------|------------|------------|
| Refactor changes audio | Low | Same multiplication order; exact `==` test vs old formula; existing render tests |
| Attachment push overwrites readout | Med | Re-assert readout in the async refresh |
| Text box (~80 px) truncates `55.87 (A3)` | Med | Decision: keep the default 80x20 box (the same format already fits: "61.00 (C#4)"); the user verifies it visually |
| Disabled knob hard to read | Med | Visual check; tooltip carries exact Hz |
| Note > 96 clamped on knob | Low | Exact-Hz tooltip |
| clang `-Werror` | Med | Explicit casts; Linux CI gates |
| UI touches engine | Low | UI uses only APVTS and pure core |

## Rollback Plan

Revert the commit(s). No state, schema or parameter change, so presets are unaffected either way.

## Dependencies

- `resolveChordRootHz` and the chord-root params from `per-chord-root`, already committed (this change lives on `feat/pitch-knob-readout`).

## Success Criteria

- [ ] Audio bit-identical (exact core test; existing tests green).
- [ ] Locked knob shows the played note in In chord (slot), Chord Tone, Degree, including linked followers.
- [ ] Free/12-TET/Just and slotless Choir keep an editable knob; stored pitch restored, never written.
- [ ] Readout follows root, chord-root, chord type/on and octave changes.
- [ ] CI (clang -Werror, pluginval) passes.

## Size forecast

About 520 changed lines for the whole change (core ~60, plugin ~140, tests ~300, docs ~20); under 800, single PR. Batch 1 alone (core and helpers) came to about 800 changed lines because its tests are a 468-line new file, so the change is committed in two batches (core and helpers, then editor and docs), each with its own review budget.

## Proposal question round

Assumptions for user review (AUTOMATIC mode):
1. Degree also locks the knob (beyond the "choir" request). Accept?
2. Readout shows the nominal note, without chord drift.
3. A slotless In chord voice stays editable (it plays its own pitch).
