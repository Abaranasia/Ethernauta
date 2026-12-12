# Tasks: Pitch knob readout

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~520 (P1 ~150, P2 ~90, P3 ~250, P4 ~30, P5 0) |
| 400-line budget risk | Medium (above 400, inside the 800 budget) |
| Chained PRs recommended | No |
| Suggested split | Single PR; commit order P1 -> P2 -> P3 -> P4 |
| Delivery strategy | single-pr (review budget 800) |
| Chain strategy | pending (not needed) |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: pending
400-line budget risk: Medium

Fallback if the diff passes 800: core (P1) as PR 1, plugin+editor+docs (P2-P4) as PR 2.

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Core `structuralTargetHz`, `hzToMidiNote`, `rootNoteToHz`, targetHz refactor | PR 1 | `ctest --test-dir build -C Release -R "voice_target|tuning|choir|chord_role|no_juce"` | Catch2 exact-equality tests | Source/core + tests/ |
| 2 | Plugin helpers, editor readout, docs | PR 1 | `cmake --build build-plugin --target ethernauta_plugin_tests` then run it | pluginval in CI; manual editor check | Source/plugin + tests/plugin + README |

## Phase 1: Core (strict TDD: RED -> see fail for the right reason -> GREEN -> see pass)

- [x] 1.1 RED `tests/test_voice_target.cpp` (register in `tests/CMakeLists.txt` after test_chord_role.cpp ~:39): `hzToMidiNote` round trip (A4=69, 0 for hz<=0/NaN). Fails: symbol missing.
- [x] 1.2 GREEN `Source/core/include/ethernauta/Tuning.h`: `hzToMidiNote` = 69+12*log2(hz/440).
- [x] 1.3 RED same file: `TuningEngine::rootNoteToHz(n, cents)` == old `setRoot` result exactly (`==`).
- [x] 1.4 GREEN `TuningEngine.{h,cpp}`: static `rootNoteToHz` (old body :96-100); `setRoot` delegates.
- [x] 1.5 RED `structuralTargetHz` per mode with hand formulas (Degree `root*ratio*exp2(oct)`; In chord `resolveChordRootHz(chordRootNote[c],root)*choirRatio*exp2`; Chord Tone same with `chordToneRatio`): Degree clamp, octave clamp +-3 (TuningEngine.h:14-15); Follow vs absolute chord root; Chord Tone on a switched-off chord; note 4 of a triad == root; leftover In-chord, Free/12-TET/Just, out-of-range voice -> 0.0.
- [x] 1.6 GREEN `TuningEngine.{h,cpp}`: `double structuralTargetHz(int, const VoiceTuning&, double) noexcept`, reusing anon `clampTo` (clamps as :110,:116).
- [x] 1.7 RED exact `==` bit-equality vs old formula: Degree, In chord, Chord Tone, AND leftover fall-through to Free with `mem.mode=Free`.
- [x] 1.8 GREEN refactor `TuningEngine::targetHz`: after `adoptPending`, `s=structuralTargetHz(...); if(s>0){mem.mode=tuning.mode; return s;}`; Degree/Choir/ChordTone cases -> `break`.
- [x] 1.9 Confirm existing core tests unchanged and green; helper pure, noexcept, allocation-free.

## Phase 2: Plugin helpers

- [x] 2.1 RED `tests/plugin/test_plugin_params.cpp`: `makeVoiceTuning`/`chordFromRaw` mapping equals pre-extraction values; chord roots assigned AFTER link resolution.
- [x] 2.2 GREEN `Source/plugin/ParameterLayout.h`: move `makeVoiceTuning`, `ChordGlobals`, `chordFromRaw` from `PluginProcessor.cpp` ~118-135 (pure, noexcept, allocation-free).
- [x] 2.3 `PluginProcessor.cpp`: build `ChordGlobals` ONCE per block outside the voice loop; call helpers; chord roots set after link resolution; no behaviour change.

## Phase 3: Editor

- [x] 3.1 RED `test_plugin_params.cpp` (spec scenarios): readout disables knob with expected value; stored parameter untouched; restore on leaving readout; host automation of stored pitch keeps readout; refresh on root / chord type / chord toggle / chord root change; slot vs leftover; follower of Chord Tone source and of Degree source (Degree selector stays disabled); Degree selector enabled only when effective tuning is Degree and voice not a locked follower; RANGE ENDS: root/octave pushing note above 96 or below 12 clamps knob, tooltip shows exact Hz.
- [x] 3.2 Update two pins deliberately at ~802-804 and ~872-874 (Degree disabled at default Free; drop `c.degree` assertion).
- [x] 3.3 GREEN `VoicePanel.{h,cpp}`: `refreshPitchReadout` after link push; settings from `shown` voice, follower's OWN voiceIndex_ for slot; root via `rootNoteToHz`; `setEnabled(false)` + `setValue(..., dontSendNotification)`; `pitchShowsReadout_`/`readoutValue_`; exact-Hz tooltip; restore stored pitch on exit.
- [x] 3.4 GREEN `pitch_.onValueChange` guard: if `pitchShowsReadout_` and value != `readoutValue_`, synchronously reset the knob to `readoutValue_` with `dontSendNotification` and repaint (non-recursive: never `sendNotification`, so no re-entry flag). Replaces the first callAsync/SafePointer version after verify W1. Tests: late `setValue(stale, sendNotificationSync)` is corrected at once; outside readout a push is accepted.
- [x] 3.5 GREEN `degree_` enabled only when `!locked && mode==Degree`.
- [x] 3.6 GREEN `PluginEditor.cpp`: `watchedParameterIds` gains `kRootParamId` and `kChoirRootParamIds`.

## Phase 4: Docs

- [x] 4.1 `README.md` ~:55 reword; add readout note (locked knob shows played note, exact Hz tooltip). Fix `VoicePanel.h:71-72` comment.

## Phase 5: Verification

- [x] 5.1 Core `ctest --test-dir build -C Release` incl. `core_links_no_juce` green.
- [x] 5.2 Build and run `ethernauta_plugin_tests` explicitly in `build-plugin`.
- [x] 5.3 Hand clang -Werror checklist over diff: float/double conversions (`static_cast`), unused vars, shadowing, `size_t` indices (no local clang; CI is the gate).
- [ ] 5.4 MANUAL (user, not done by the automatic run; the app was NOT launched):
  - Tooltip: hover the disabled pitch knob in a readout mode and confirm the exact-Hz tooltip shows (a disabled slider may not show one).
  - Legibility: the dimmed (disabled) knob and its note text are readable.
  - Text fit: the default 80x20 text box shows "61.00 (C#4)" and "55.87 (A3)" without truncation.
  - JUCE attachment ordering: after host automation of the stored pitch, and when changing the tuning, root or chord, the knob never flashes or stays on the stored pitch (the synchronous `onValueChange` guard corrects any push, whatever the ordering; covered by the plugin tests, so this item is a visual spot check only).

Notes (batch 2): The guard is synchronous, so the earlier public test seam `reassertPitchReadout` is gone. The hand clang `-Werror` checklist (5.3) was done over the whole diff; Linux CI remains the gate.
