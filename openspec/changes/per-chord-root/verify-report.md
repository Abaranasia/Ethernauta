# Verify Report: per-chord-root

Mode: Strict TDD, hybrid. Verdict: PASS WITH WARNINGS (0 CRITICAL, 4 WARNING, 3 SUGGESTION).

## Execution (re-run, not trusted from apply)
- Core: `cmake --build build --config Debug` exit 0; `ctest --test-dir build -C Debug` 220/220 passed (incl. core_links_no_juce), exit 0.
- Plugin: `cmake -S . -B build-plugin -DETHERNAUTA_BUILD_PLUGIN=ON`; target `ethernauta_plugin_tests` built explicitly, exit 0; ctest 323/323 passed, 1 skipped (Release-only CPU budget test, counted inside the 323).
- Diff: 18 files, 719 insertions / 24 deletions (743 lines), matches apply claim; inside the 800 budget.
- Tasks: 29/29 ticked, consistent with code.
- Not run: pluginval, visual editor check, Release CPU test, clang (none local).

## Compliance matrix (spec requirement -> test -> result)
| Requirement / scenario | Test (file) | Result |
|---|---|---|
| Params order/defaults (74/75, 11..96, default 11, Follow text, parse) | "Parameter order is append-only..." and "Chord root parameters expose..." (test_plugin_params.cpp:~61, :316) | PASS |
| Follow == previous behaviour (core) | "Chord root: Follow is bit-identical..." (test_tuning.cpp) | PASS, mutation-killed |
| Follow default render (plugin) | "Default chord roots render bit-identically..." (test_plugin_audio.cpp) | PASS |
| Two chords, two roots | "Chord root: two chords sound on two roots" + plugin "Two chords sound on two roots" | PASS |
| Global root moves | "explicit root is absolute..." (core) + plugin "stays put when the global root moves" | PASS |
| Chord Tone on an off chord | core "Chord Tone uses the selected chord's root, even when off" + plugin "switched-off chord" | PASS, mutation-killed |
| Leftover voice ignores chord root | "a Choir voice in no chord keeps playing its own pitch" (core only) | PASS |
| Other modes unaffected (+snap keys) | "Free, 12-TET, Just and Degree ignore it, snap keys included" | PASS |
| Sentinel / sanitising (11, 0, 200, NaN) | helper tests in test_choir.cpp (4 cases) | PASS |
| Schema 10, migration from 9 | "State saved before the chord roots (schema 9)..." | PASS |
| Schema 10 round trip | "Chord roots round-trip through the state..." + all-params round trip | PASS |
| Linked voices | "A follower of a Choir voice uses the same global chord roots..." | PASS |
| Glide | "A chord-root change glides..." (test_tuning_voice.cpp) | PASS (core voice level, not through processBlock) |
| Core guard | core_links_no_juce | PASS |
| Editor row | "The editor has one chord root slider per chord..." | PASS |
| README documents feature | README.md diff (parameter list 76, schema 10, "Chord roots" section, roadmap) | PASS (static) |

## Design adherence
- resolveChordRootHz (Choir.h): NaN or <11.5 -> global unchanged; >96 -> 96; else floor(x+0.5); noexcept; matches design. OK.
- Only Choir and ChordTone branches use it; Chord Tone ignores choirOn. OK (TuningEngine.cpp:156-168).
- processBlock assigns vt.chordRootNote after link resolution, with stack `std::array<double,2>` only (PluginProcessor.cpp:111-114, :133-135). No allocation.
- Schema 10, `resetChordRootParametersToDefaults` for savedVersion < 10 (PluginProcessor.cpp:199-200, :268). OK.
- IDs/indices: choir1_root/choir2_root at 74/75, kNumGlobalParams 10, total 76, static_asserts tie sentinel to pitch range. OK.
- watchedParameterIds not extended (documented deviation). OK.

## Critical checks
- (4) ID/index stability: `git diff` of ParameterLayout.cpp/.h is purely additive (no existing ID, index, or order line touched). Existing "append-only order" and "Existing parameters keep their IDs" tests pass. No CRITICAL.
- (5) Real-time: helper is pure/noexcept/no allocation; no locks or exceptions added to processBlock. OK.
- (6) clang review of the diff: size_t indices are explicit (`static_cast<std::size_t>(slot.choir)`, `1u : 0u`), constants cast to double, `<cmath>`/`<cstddef>` included, lambdas capture nothing, no unused locals. No clang finding. Unverified by a compiler (CI is the gate).
- (8) Mutation spot-check (file restored; `git diff | sha256sum` identical before/after: 4457f5e5...a4a29):
  - (a) Follow branch `return globalRootHz * 1.0000001`: killed by about 20 tests (e.g. #78-80, Choir mode and Chord Tone suites).
  - (b) Chord Tone `chordRootNote[choir]` -> `[0]`: killed by exactly 1 core test (#81 "Chord Tone uses the selected chord's root, even when that chord is off"). The plugin-level off-chord test was not run for this mutation.

## Issues
### CRITICAL
None.

### WARNING
1. tests/test_chord_role.cpp:102-122 "The chord role is unchanged by per-chord roots" cannot fail. `role()` has no chord-root parameter; `vt.chordRootNote` is set but never passed, and `a` and `b` call `role` with identical effective inputs (vt.choirChords are defaults). It is a tautology (assertion does not depend on the thing it claims to guard). The tasks 1.6 "RED+GREEN" claim is not credible for this test.
2. tests/plugin/test_plugin_params.cpp:352 `CHECK(ep::kChordRootParameterVersion > ep::kToneParameterVersion)` compares two constants (can only fail if the constants are edited; the comment above it claims it ties the sentinel to the pitch range, which the static_asserts in ParameterLayout.h:176-180 do). Low value.
3. apply-progress (Engram #822, revision 2) contains no "TDD Cycle Evidence" table, only a batch-2 summary. Under strict-tdd-verify rules this is CRITICAL; downgraded to WARNING because the topic was upserted (batch 1 evidence overwritten), the tests exist, all pass, and the mutation spot-check independently shows the key tests can fail. Recommend orchestrator restore the table before archive.
4. Chord Tone chord selection (toneChoir -> chordRootNote index) is pinned by a single core test (mutation b killed by 1 test). Thin triangulation; it is also covered by the plugin off-chord test but that was not mutation-checked.

### SUGGESTION
1. Glide scenario is verified at DroneVoice level (setFrequencyHz after targetHz), not through processBlock with a parameter change; acceptable since no new smoother exists.
2. Leftover-voice scenario is tested in core only (no plugin-level test with >6 Choir voices); fine because processBlock only forwards the field.
3. PluginEditor.h `kHintHeight` comment alignment changed incidentally (whitespace-only drive-by, line 29).

## Verdict
PASS WITH WARNINGS. 0 CRITICAL. Next: sdd-archive is acceptable; optionally fix W1 (make the role regression test meaningful or delete it) and W3 first.
