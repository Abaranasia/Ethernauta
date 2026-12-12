# Exploration: pitch-knob-readout

> Source: Engram `sdd/pitch-knob-readout/explore` (observation #833) plus the orchestrator brief that carried the
> explorer's full recommendation. The explorer had no file-write tool; this file records its findings faithfully.
> Line references were spot-checked against HEAD 18e9338 (then on branch `feat/per-chord-root`; per-chord-root is
> committed and the change now lives on `feat/pitch-knob-readout`).

## User request

"When a voice is in choir, just disable [the pitch knob] and update the note automatically depending on the
selected chord." Screenshot-confirmed: Chord Tone voices show stale stored pitches on the knob.

## Current state

- `TuningEngine::targetHz` (`Source/core/src/TuningEngine.cpp:103-176`) ignores `freeHz` in three modes:
  - Degree (114-118): `rootHz_ * d.ratio() * 2^octave`.
  - Choir in an active slot (151-161): `resolveChordRootHz(chordRootNote[chord], rootHz_) * choirRatio(...) * 2^octave`.
    A Choir voice in no slot falls through to Free (plays its own pitch).
  - ChordTone (162-170): `resolveChordRootHz(chordRootNote[choir], rootHz_) * chordToneRatio(...) * 2^octave`.
- `rootHz_` is set by `TuningEngine::setRoot` (94-101) and lives on the audio thread only. The UI cannot read it.
- `VoicePanel::showLinkSource` (`Source/plugin/VoicePanel.cpp:145-180`) disables waveform/tuning/degree/octave/
  snap/gain/pitch only while linked. The pitch knob is never disabled by tuning mode, and the Degree combo is
  never disabled by tuning mode even though the engine reads `degree` only in Degree (TuningEngine.cpp:114-117).
- Tone Chord/Note are already enabled only in Chord Tone (VoicePanel.cpp:159-161): precedent for mode gating.
- The pitch parameter text comes from the `SliderAttachment`, which installs the parameter's
  `textFromValueFunction` (`noteText`, ParameterLayout.cpp:32-36), so `setValue(x, dontSendNotification)` already
  renders e.g. `55.87 (A3)`. Do not override the attachment's text function.
- `linkLocked_` (VoicePanel.h:62) is the precedent for "display-only override, restore stored value on exit".
- `EthernautaEditor::watchedParameterIds` (PluginEditor.cpp:103) drives `refreshLinks()` via the APVTS listener
  and `AsyncUpdater`. It does not watch the global root or the chord-root params today.
- Comments/docs that state the old rule: `VoicePanel.h:71-72` and `README.md:55`
  ("The pitch dial stays enabled in every mode").
- Tests that pin Degree enabled at default Free tuning: `tests/plugin/test_plugin_params.cpp` ~802-804 and ~872-874.

## Options considered

1. **UI re-implements the formulas.** Fast, but duplicates core math; drift between UI and audio is likely.
2. **UI asks the engine for the current target.** Rejected: `rootHz_` and snap memory are audio-thread state;
   the UI must never call the engine.
3. **(Recommended) One pure core function shared by engine and UI.**
   `structuralTargetHz(voice, const VoiceTuning&, rootHz)` returns the Hz for Degree, in-slot Choir and ChordTone,
   and 0 for every other case (Free, 12-TET, Just, Choir in no slot). `TuningEngine::targetHz` calls it for those
   three modes (and keeps its own `mem.mode` bookkeeping); the UI calls it on the message thread.

## Recommended approach (details)

- Core (JUCE-free, RT-safe, test-first):
  - `structuralTargetHz` in the Choir/Tuning core; refactor `targetHz` to use it. Must stay bit-identical:
    keep the same multiplication order; add an exact `==` test against the old formula over all modes, slots,
    degrees, octaves, chord roots.
  - A static root-note-to-Hz conversion shared by `setRoot` and the UI (same clamp and `pitchToHz` path).
  - `hzToMidiNote(double hz)` in `Tuning.h` (inverse of `pitchToHz`).
- Plugin (message thread only):
  - Resolve the voice's EFFECTIVE tuning after links: a linked follower uses the source's tuning settings with
    the follower's own voice index (its own chord slot), like `refreshChordBadge`.
  - Readout mode = effective tuning is In chord in an active slot, Chord Tone, or Degree. Then: disable the pitch
    knob and `setValue(hzToMidiNote(hz), dontSendNotification)`. Never write the stored pitch parameter.
  - Free/12-TET/Just and a leftover Choir voice in no slot keep the knob enabled and editable.
  - Degree selector enabled only when the effective tuning is Degree (and the voice is not linked).
  - Add `pitchShowsReadout_` (like `linkLocked_`) so the stored pitch is restored on leaving readout mode.
  - `watchedParameterIds` gains `kRootParamId` and both `kChoirRootParamIds`.
  - An exact-Hz tooltip on the knob mitigates the clamp at note 96 (pitch range).
- Tests: the two Degree-enabled pins change deliberately; new plugin tests for readout/enable/restore.
- Docs: README line ~55 and VoicePanel.h:71-72 comment.

## Risks noted by the explorer

- Engine refactor must be bit-identical (exact test).
- Attachment pushes (host automation of the stored pitch) can overwrite the readout; re-assert on the async
  refresh.
- Pitch text box is ~80 px; `55.87 (A3)` may truncate. Decision: keep the default 80x20 box; the user verifies it visually.
- Disabled knob legibility (JUCE dims disabled components).
- clang `-Werror` on Linux CI (MSVC misses warnings).
- Displayed note excludes Choir drift and glide (nominal target only).

## Out of scope

Audio-path behaviour changes, new parameters, state changes (no schema bump), a per-voice live frequency meter.

## Forecast

Originally about 400 changed lines; revised to about 520 for the whole change (batch 1 alone was about 800 because
its tests are a 468-line new file). Still under the 800-line budget as a single PR; committed in two batches.
