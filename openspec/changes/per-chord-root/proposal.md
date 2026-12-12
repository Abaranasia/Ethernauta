# Proposal: Per-chord root

## Intent

Today, Chord 1 and Chord 2 share the global `root`. A user cannot hold two chords on different roots at the same time (for example Chord 1 on A and Chord 2 on E). This change gives each chord an optional root of its own and keeps existing presets bit-identical.

## Scope

### In Scope
- Core: a `VoiceTuning::chordRootNote[2]` field (default: follow) and a pure, RT-safe helper that resolves a chord's effective root (written test-first).
- Only the **In chord** (Choir) and **Chord Tone** modes use the chord's root. Chord Tone uses the chosen chord's root even when that chord is off (user decision 2).
- Plugin: appended params `choir1_root` (index 74) and `choir2_root` (index 75), range 11..96, where 11 = "Follow global root" is the default. State schema 9 -> 10 with an explicit default reset for older state.
- Editor controls for both chord roots, plus README docs.

### Out of Scope
- Pitch-knob readout or disabling it in chord modes. This is a follow-up change that reuses the pure helper on the message thread.
- Free, 12-TET, Just and Degree keep the global root. Snap/hysteresis keys stay unchanged.
- Chord links stay global. No per-chord transpose or offset semantics.

## Capabilities

### New Capabilities
- `per-chord-root`: each chord can follow the global root or set its own root note. Covers which tuning modes use it, migration and defaults.

### Modified Capabilities
- None (`openspec/specs/` is empty).

## Approach

Option (a) from the exploration: one sentinel-based param per chord. `targetHz` and `setRoot` signatures stay unchanged. Choir and ChordTone resolve `chord[i]` against `resolveChordRootHz(...)`, which returns `rootHz_` exactly when the chord follows. Changing a chord root glides through the existing 80 ms `DroneVoice` glide. Build order:
1. Core helper and field.
2. Plugin params, `processBlock`, migration.
3. Editor and docs.

## Affected Areas

| Area | Impact | Description |
|------|--------|-------------|
| `Source/core/Choir.h`, `TuningEngine.{h,cpp}` | Modified | Field, helper, Choir/ChordTone root |
| `Source/plugin/ParameterLayout.{h,cpp}` | Modified | IDs, indices 74/75, schema 10, `kNumGlobalParams` 8 -> 10 |
| `Source/plugin/PluginProcessor.cpp` | Modified | Read params, state reset for schema < 10 |
| `Source/plugin/PluginEditor.{h,cpp}` | Modified | Controls, layout, `watchedParameterIds` |
| `tests/`, `tests/plugin/` | Modified | Core, params order, state migration, audio |
| `README.md` | Modified | Docs |

## Risks

| Risk | Likelihood | Mitigation |
|------|------------|------------|
| Index or order drift | Low | Append only; the order test pins 74/75 |
| Sentinel 11 reaches `pitchToHz` | Med | The helper maps the sentinel to the global root; core test covers the boundary |
| Old state loads with stale chord roots | Med | `resetChordRootParametersToDefaults` for schema < 10, with a migration test |
| `AudioParameterIntAttributes` unverified in pinned JUCE 9 | Med | Fallback: `AudioParameterFloat` with step 1 and `withStringFromValueFunction`, which `root` already uses |
| clang -Werror misses on MSVC | Med | Explicit `size_t` casts; Linux CI is the gate |
| Chord row is full (950/960 px) | High | New row (proposed default) or a narrower Drift slider; needs a visual check |

## Rollback Plan

Revert the change commit(s). Schema 10 state loaded by an older build should ignore the unknown `choir*_root` entries, so the chords follow the global root. The design phase must confirm this against `setStateInformation`.

## Dependencies

- None beyond the pinned JUCE.

## Success Criteria

- [ ] Default and old presets render bit-identical audio (tested).
- [ ] Chord 1 and Chord 2 sound on different roots at the same time; Chord Tone follows an off chord's root.
- [ ] Free/12-TET/Just/Degree are unaffected by chord roots.
- [ ] Param order test, migration test and CI (clang -Werror, pluginval) pass.

## Changed-line forecast

About 550 lines (core ~150 incl. tests, plugin ~280 incl. tests, editor ~80, docs ~30). This is under the 800-line budget, so it fits one PR.

## Proposal question round

Assumptions that need user review:
1. **Editor placement**: proposed default is a new row under the chord row (window grows by one row) instead of shrinking Drift. Accept?
2. **Absolute semantics**: a set chord root stays put when the global root moves (it does not transpose with it). Correct?
3. **Follow label**: show "Follow" or "Follow (A2)" (the live global note)?
4. **Range**: the same 12..96 as the global root. Enough?
