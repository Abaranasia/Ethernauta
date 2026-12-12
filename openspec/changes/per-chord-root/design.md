# Design: Per-chord root

## Technical Approach

Option (a) from the proposal. Each chord gets one sentinel-based parameter (`choir1_root`, `choir2_root`, 11..96, 11 = Follow). The core gains `VoiceTuning::chordRootNote[2]` and a pure helper, `resolveChordRootHz`. Only the Choir and ChordTone branches of `TuningEngine::targetHz` use it. The `targetHz` and `setRoot` signatures stay unchanged. Follow returns `rootHz_` unchanged, so the default path runs the same float expression as before.

## Architecture Decisions

| Topic | Choice | Rejected | Rationale |
|---|---|---|---|
| Helper input | Stored note as `double` | Pre-mapped `int`, or a separate follow flag | The core owns all sanitising (NaN, range), so it is testable in Catch2. The message thread can pass a raw parameter value (for the future readout). |
| Sentinel | Core constants `kChordRootFollow = 11`, `kMinChordRootNote = 12`, `kMaxChordRootNote = 96`. `ParameterLayout.h` uses `static_assert` to tie them to `kPitchMinNote - 1` and `kPitchMaxNote`. | A core sentinel of -1 with plugin remapping | Plugin and core use the same number, so `processBlock` and the future readout need no mapping. |
| JUCE type | `AudioParameterInt` with `AudioParameterIntAttributes().withStringFromValueFunction(...).withValueFromStringFunction(...)` | `AudioParameterFloat` with step 1 (`ParameterLayout.cpp:41-45`), or `AudioParameterChoice` with 86 names | **Verified** at `JUCE/modules/juce_audio_processors_headless/utilities/juce_AudioParameterInt.h:44` and `:77-82` (local JUCE 9.0.1; CI pins 9.0.0, `cmake/JucePin.cmake:3`, and the attributes API predates both). It is discrete for hosts, and `v<N>_octave` already uses `AudioParameterInt` (`ParameterLayout.cpp:103`). |
| Value text | 11 -> `"Follow"`. Other values -> `noteText(float(v))`, e.g. `"52.00 (E3)"`, the same as root. Parse: `"Follow"` (case-insensitive) -> 11, otherwise `getIntValue()`, which the parameter then clamps. | `"Follow (A2)"` | Decided. A live global note needs listener plumbing (out of scope). |
| Scope in core | Choir (`TuningEngine.cpp:154`) and ChordTone (`:162`) only | Applying it to all modes | Product decision. Degree, Just and 12-TET (and their snap keys) stay relative to the global root. |
| Links | The chord roots are set after `resolveLinkedSettings`, like `choirChords` (`PluginProcessor.cpp:123-126`) | Per-voice copying | Chords are global. |
| Smoothing | None. Reuse the `DroneVoice` 80 ms glide. | A root smoother | The glide already covers any target change. |
| `watchedParameterIds` | **Not** extended (this deviates from the proposal) | Adding the root IDs | No current UI derives from the chord roots: the badges show the chord and member only. The follow-up readout adds the IDs. Adding them now only causes extra refreshes. |
| Editor | A new 34 px row under the chord row | A narrower Drift slider | The chord row already uses 950 of 960 px (`PluginEditor.cpp:170`). |

## Interfaces / Contracts

`Choir.h`, after `chordToneRatio` (~:106). `pitchToHz` is already reachable through `Tuning.h` -> `VoiceParams.h`.

```cpp
inline constexpr int kChordRootFollow = 11, kMinChordRootNote = 12, kMaxChordRootNote = 96;
// Effective root of one chord. NaN or below 11.5 -> globalRootHz returned unchanged (Follow).
// Above 96 -> 96. Otherwise rounded to a whole note. Pure, noexcept, allocation-free, any thread.
inline double resolveChordRootHz(double chordRootNote, double globalRootHz) noexcept {
    if (!(chordRootNote >= static_cast<double>(kMinChordRootNote) - 0.5)) return globalRootHz;
    const double n = chordRootNote > static_cast<double>(kMaxChordRootNote)
                         ? static_cast<double>(kMaxChordRootNote) : std::floor(chordRootNote + 0.5);
    return pitchToHz(static_cast<float>(n), 0.0f);
}
```

An explicit note N gives the same value as `rootHz_` when the global root is N: `setRoot` computes `pitchToHz(float(N), 0.0f)` at `TuningEngine.cpp:98`.

- `TuningEngine.h:34` adds `double chordRootNote[2] = {kChordRootFollow, kChordRootFollow};`.
- At `TuningEngine.cpp:154` and `:162`, the leading `rootHz_` becomes `resolveChordRootHz(tuning.chordRootNote[slot.choir], rootHz_)`. ChordTone uses `chordRootNote[choir]` and ignores `choirOn`. The multiplication order is unchanged.

## Data Flow

    APVTS choir{1,2}_root ──atomic load once/block──> std::array<double,2>
       ──> vt.chordRootNote[c] ──> targetHz (Choir/ChordTone) ──> resolveChordRootHz
       ──> DroneVoice::setFrequencyHz (80 ms glide)

## File Changes

| File | Change |
|---|---|
| `Source/core/include/ethernauta/Choir.h` | Constants and helper |
| `Source/core/include/ethernauta/TuningEngine.h`, `src/TuningEngine.cpp` | Field and the two call sites |
| `Source/plugin/ParameterLayout.h` | `kChoir{1,2}RootParamId` and `kChoirRootParamIds[2]`. `kChordRootParameterVersion = 10`. `kStateSchemaVersion` 9 -> 10 (with a history line). `kNumGlobalParams` 8 -> 10 (76 in total). Order comment. `static_assert`s. `addChordRootParameters` declaration. |
| `Source/plugin/ParameterLayout.cpp` | `addChordRootParameters`, appended after `addToneParameters` (:205) |
| `Source/plugin/PluginProcessor.{h,cpp}` | `choirRoot_` atomics (constructor ~:41). Per-block read near :108. Assign at :126. `resetChordRootParametersToDefaults()`. `if (savedVersion < 10)` after :189. |
| `Source/plugin/PluginEditor.{h,cpp}` | `kChordRootBarHeight = 34`. Labels, sliders and attachments (attachments declared after the sliders, after `choirOnAttachments_` at :80). Created in the chord loop (:27-43). `setSize` adds the row (:84). `resized()`: after `choirBar`, two blocks of 90 px label + 360 px slider + 20 px gap (940 px). Text box 100 px. |
| `README.md` | Feature, parameters, schema 10 |

## Migration / Rollout

`replaceState` does not reset parameters that are absent from the loaded state (`PluginProcessor.cpp:170`). For schema < 10, an explicit `resetChordRootParametersToDefaults()` therefore sets both roots to Follow.

Rollback: an older build reads the schema 10 state, finds `savedVersion` 10 (no reset branch applies), and the APVTS ignores the unknown `choir*_root` entries, so its chords follow the global root. If that build saves, it writes schema 9. Reopening that state in this build resets the roots to Follow. This is consistent and safe.

## Testing Strategy (strict TDD, RED first, core before plugin)

| File | Cases |
|---|---|
| `tests/test_choir.cpp` | Helper: 11, 0, -inf and NaN return `globalRootHz` unchanged. 12, 52 and 96 equal `pitchToHz(n, 0)`. 200 and +inf -> 96. 52.4 -> 52. Callable in a non-audio context. |
| `tests/test_tuning.cpp` | Follow equals the previous output exactly for Choir and ChordTone. Chord 1 Follow with Chord 2 E3 sound on different roots. An explicit root does not move when `setRoot` changes. Free, 12-TET, Just and Degree ignore `chordRootNote`. ChordTone of an off chord uses that chord's root. A leftover Choir voice stays Free. |
| `tests/test_tuning_voice.cpp` | A chord-root change glides (not a step). |
| `tests/test_chord_role.cpp` | Role output is unchanged by chord roots (regression). |
| `tests/plugin/test_plugin_params.cpp` | Order test: append `choir1_root`, `choir2_root`. `kTotalParams == 76` (:188, :286). Indices 74 and 75. Range, default 11, `"Follow"` text, parse. Editor: two sliders with range 11..96, clear of siblings, bound, `getTextFromValue(11) == "Follow"`. |
| `tests/plugin/test_plugin_state.cpp` | Schema 9 -> Follow (based on the :509 template). Round-trip of E3 and Follow. Replace the hard-coded `== 9` (:156, :233, :273, :309, :344, :385, :506, :546) with `kStateSchemaVersion`. |
| `tests/plugin/test_plugin_audio.cpp` | Default output equals explicit Follow, bit-identical. Two chords on two roots. Block-size determinism. |

**clang -Werror** (`-Wall -Wextra -Wpedantic`, `cmake/EthernautaWarnings.cmake`): use explicit `static_cast<double>` on the int constants. Index `std::array` with `std::size_t`. `std::lround` only on clamped values. MSVC does not catch these, so the Linux CI is the gate.

## Threat Matrix

N/A. The change has no routing, shell, subprocess, VCS/PR automation, executable classification or process integration.

## Open Questions

None blocking. The new editor row has not been checked visually; pluginval in CI covers the parameter automation.
