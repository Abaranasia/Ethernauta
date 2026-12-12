# Tasks: Per-chord root

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~700-780 (P1 ~280, P2 ~230, P3 ~130, P4 ~35, P5 0) |
| 400-line budget risk | Medium (above 400, inside the 800 budget) |
| Chained PRs recommended | No |
| Suggested split | Single PR; commit order P1 -> P2 -> P3 -> P4 |
| Delivery strategy | single-pr (review budget 800) |
| Chain strategy | pending (not needed) |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: pending
400-line budget risk: Medium

Fallback if the diff passes 800: split core (P1) as PR 1, plugin+editor+docs (P2-P4) as PR 2.

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Core helper + TuningEngine | PR 1 | `ctest --test-dir build -C Release -R "choir|tuning|chord_role|no_juce"` | Catch2 render tests | Source/core + Tests/test_*.cpp |
| 2 | Params, processor, state, editor, docs | PR 1 | `cmake --build build-plugin --target ethernauta_plugin_tests` then run it | pluginval in CI | Source/plugin + Tests/plugin + README |

## Phase 1: Core (strict TDD: RED -> see fail -> GREEN -> see pass)

- [x] 1.1 RED `Tests/test_choir.cpp`: `resolveChordRootHz` boundaries 11, 11.49 (-> global unchanged), 11.5, 12, 96, 96.4, 200, +inf (-> 96), NaN, -inf (-> global unchanged), 52.4 (-> 52), 0; 12/52/96 == `pitchToHz(n,0)`; callable off the audio thread. Build fails/red.
- [x] 1.2 GREEN `Source/core/include/ethernauta/Choir.h` (after `chordToneRatio` ~:106): `kChordRootFollow/kMinChordRootNote/kMaxChordRootNote` + `resolveChordRootHz` (noexcept, `static_cast<double>` on constants).
- [x] 1.3 RED `Tests/test_tuning.cpp`: Follow bit-identical for Choir and ChordTone; two chords on two roots (global A2, C1 Follow, C2 E3); absolute root unaffected by `setRoot` change; ChordTone on an off chord uses its root; leftover Choir voice stays Free/global; Free, 12-TET, Just, Degree ignore `chordRootNote` (snap keys unchanged).
- [x] 1.4 GREEN `TuningEngine.h:34` add `double chordRootNote[2] = {kChordRootFollow, kChordRootFollow};`; `TuningEngine.cpp:154` and `:162` use `resolveChordRootHz(tuning.chordRootNote[slot.choir], rootHz_)`, same multiplication order. Index with `std::size_t` if needed.
- [x] 1.5 RED+GREEN `Tests/test_tuning_voice.cpp`: chord-root change glides (not a step) via the 80 ms glide.
- [x] 1.6 RED+GREEN `Tests/test_chord_role.cpp`: role output unchanged by chord roots (regression).
- [x] 1.7 Linked-voices test: with links on, a follower does NOT copy chord roots (single global value, spec "Linked voices"). Lives in `Tests/plugin/test_plugin_audio.cpp` or core tuning test as feasible.
- [x] 1.8 Real-time safety note: helper is pure, noexcept, allocation-free; confirm `core_links_no_juce` stays green (run in 5.1).
- [x] 1.9 Block-size bit-identical test (core render at two block sizes with a chord root set).

## Phase 2: Plugin

- [x] 2.1 RED `Tests/plugin/test_plugin_params.cpp`: append order `choir1_root`, `choir2_root` at indices 74/75; range 11..96, default 11; text 11 -> "Follow", others `noteText`; parse "Follow" (case-insensitive) -> 11. Update `kTotalParams == 74` at :188 and :286, and `getParameters().size() == 74` at :189 and :257 (verified with rg) -> 76.
- [x] 2.2 GREEN `Source/plugin/ParameterLayout.h/.cpp`: `kChoir{1,2}RootParamId`, `kChoirRootParamIds[2]`, `kChordRootParameterVersion = 10`, `kStateSchemaVersion` 9 -> 10 (+ history line), `kNumGlobalParams` 8 -> 10, order comment, `static_assert`s tying sentinel to `kPitchMinNote - 1` / `kPitchMaxNote`; `addChordRootParameters` (`AudioParameterInt` + `AudioParameterIntAttributes`) after `addToneParameters` (:205).
- [x] 2.3 RED `Tests/plugin/test_plugin_state.cpp`: schema 9 -> both Follow, others preserved (template ~:509); round-trip E3 + Follow. Replace `== 9` at :149 (`CHECK(ep::kStateSchemaVersion == 9)`), :156, :233, :273, :309, :344, :385, :506, :546 with `ep::kStateSchemaVersion` (leave :504 `choir1_chord == 9.0f` untouched).
- [x] 2.4 GREEN `PluginProcessor.{h,cpp}`: `choirRoot_` atomics (ctor ~:41); read once per block (~:108); assign `vt.chordRootNote[c]` AFTER link resolution (~:126, with `choirChords`); `resetChordRootParametersToDefaults()`; `if (savedVersion < 10)` after :189.
- [x] 2.5 RED+GREEN `Tests/plugin/test_plugin_audio.cpp`: default == explicit Follow bit-identical; two chords on two roots; block-size determinism.

## Phase 3: Editor

- [x] 3.1 RED `test_plugin_params.cpp` editor tests: two sliders range 11..96, clear of siblings, bound, `getTextFromValue(11) == "Follow"`; editor height includes the new row.
- [x] 3.2 GREEN `PluginEditor.{h,cpp}`: `kChordRootBarHeight = 34`; labels/sliders created in chord loop (:27-43); attachments declared AFTER sliders (after `choirOnAttachments_` ~:80); `setSize` adds row (~:84); `resized()` row under `choirBar` (90 px label + 360 px slider + 20 px gap x2, text box 100 px). Do not extend `watchedParameterIds`.

## Phase 4: Docs

- [x] 4.1 `README.md`: parameter list 76, schema 10, chord root section (Follow semantics, In chord/Chord Tone only), editor row, roadmap line.

## Phase 5: Verification

- [x] 5.1 Full core `ctest --test-dir build -C Release` (incl. `core_links_no_juce`).
- [x] 5.2 Build and run `ethernauta_plugin_tests` explicitly in `build-plugin`.
- [x] 5.3 Note: Release CPU test result (real-time budget unchanged).
- [x] 5.4 clang -Werror checklist (no local clang; CI is the gate): `static_cast<double>` on int constants, `std::size_t` indices, no unused locals, `std::lround` only on clamped values.
- [x] 5.5 Note: JUCE 9.0.1 local vs 9.0.0 CI pin (`cmake/JucePin.cmake:3`); `AudioParameterIntAttributes` use is confirmed only by CI.
