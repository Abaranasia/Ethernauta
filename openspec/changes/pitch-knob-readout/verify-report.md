# Verification Report: pitch-knob-readout (batch 2, uncommitted working tree on top of 8692316)

Mode: hybrid, Strict TDD. Verdict: PASS WITH WARNINGS (0 CRITICAL, 3 WARNING, 4 SUGGESTION). 5.4 manual items remain for the user.

## Evidence (re-run, not trusted from apply)
| Command | Exit | Result |
|---|---|---|
| `cmake --build build --config Debug` | 0 | ethernauta_core + ethernauta_tests built |
| `ctest --test-dir build -C Debug` | 0 | 234/234 passed, incl. core_links_no_juce |
| `cmake -S . -B build-plugin -DETHERNAUTA_BUILD_PLUGIN=ON` + build EthernautaPluginTests | 0 / 0 | built, no MSVC warnings in recompiled VoicePanel.cpp / PluginProcessor.cpp |
| `ctest --test-dir build-plugin -C Debug` | 0 | 338 total, 337 passed, 1 skipped (CPU budget, Release only) |
| `EthernautaPluginTests.exe "[readout]"` | 0 | 10 test cases, 99 assertions, all pass |
Apply claims confirmed (core 234, plugin 338/337/1, 474 changed lines = 424+ / 50-, incl. openspec docs; 355 changed lines in Source+tests+README).
Apply said 11 new [readout] cases; there are 10 (WARNING W3, cosmetic).

## Completeness
22/23 tasks ticked; 5.4 (MANUAL, user) unticked by design, matches the notes. 5.1 text says Release; verified in Debug (the CPU-budget test is Release-only and skipped).

## Spec compliance matrix (test: tests/plugin/test_plugin_params.cpp unless noted)
| Requirement / scenario | Test | Result |
|---|---|---|
| Single structural fn / Engine bit-identity | tests/test_voice_target.cpp "targetHz Degree/In chord/Chord Tone equals the old formula bit for bit", "...outside the voice range" | PASS |
| Non-structural cases (Free/12-TET/Just/no slot -> 0) | "structuralTargetHz returns 0 when there is no structural target", "...In chord ... 0 for leftovers" | PASS |
| rootNoteToHz shared with setRoot | "rootNoteToHz equals what setRoot stores" | PASS |
| hzToMidiNote round trip / finite | "hzToMidiNote inverts..." / "is finite for any input" | PASS |
| Range ends (knob clamps, tooltip exact Hz) | "The readout clamps the knob to the pitch range..." | PASS |
| Readout: Degree (165 Hz) | "Degree tuning locks the pitch knob..." | PASS |
| Readout: In chord slot | "In chord voices read out the note of their own slot..." | PASS |
| Readout: Chord Tone note 4 of a triad | "Chord Tone reads out its note..." | PASS |
| Readout: Chord Tone on a switched-off chord | same test | PASS |
| Readout: chord roots Follow vs E3 | "In chord voices read out..." + Chord Tone test | PASS |
| Leftover voice enabled, stored pitch | "An In chord voice in no active slot keeps its knob enabled..." | PASS |
| Free / 12-TET / Just enabled, stored pitch | Free only (Degree test expectStored, link-panel pin ~l.800); 12-TET and Just pitch-enabled not asserted | RESOLVED after verify: characterization test for Free, 12-TET and Just (W2) |
| Follower of Chord Tone source | "A follower reads out the note of its source's tuning..." | PASS |
| Follower slot (own slot) | same test (c1 member 2, c2 member 3) | PASS |
| Leaving readout restores stored pitch, param unchanged | "Host automation..." + Degree test (CountingListener 0) | PASS |
| Automation keeps readout | "Host automation of the stored pitch keeps the readout..." | PASS |
| Degree selector: default Free disabled; follower disabled | pins at ~808/879 + "The Degree selector is enabled only in Degree..." + follower test | PASS |
| Refresh triggers: tuning, degree, octave, tone chord/note, link, chord type, toggle, root, chord root | Degree, Chord Tone, follower, "The readout refreshes when the root, a chord type..." | PASS |
| Watched IDs include root and chord roots | covered indirectly by the refresh test (fails if not watched) | PASS |
| No audio-thread access / guards | core_links_no_juce, existing render tests, state tests, editor code review | PASS |
| Guard (task 3.4) posts re-assert | "A stale push ... re-assert step" calls reassertPitchReadout directly; the onValueChange gate / callAsync post is not exercised | PARTIAL (W1) |
Uncovered: callAsync dispatch itself (needs a message loop; manual 5.4), 12-TET/Just knob enabled.

## Design adherence
- Task 3.4 guard present: onValueChange lambda checks pitchShowsReadout_/reassertPending_/value != readoutValue_, sets reassertPending_, posts callAsync with a SafePointer (checked != nullptr), reassertPitchReadout resets the flag, uses dontSendNotification and repaints. Never sendNotification, so no recursion.
- Editor never calls the engine (only the static pure TuningEngine::rootNoteToHz, VoicePanel.cpp:222) and never writes the pitch parameter: no setValueNotifyingHost / begin/endChangeGesture in VoicePanel or PluginEditor; every pitch_.setValue uses dontSendNotification (l.194, 230, 236, 247). Tests: pitch listener count 0.
- Readout runs last in showLinkSource; follower uses its OWN voiceIndex_; degree_ gating; watched IDs added. All as designed.

## CRITICAL item 4: PluginProcessor.cpp inChord change
Before: resolveChoirSlot(chordGlobals.chords[0], chordGlobals.chords[1], i, chordGlobals.on[0], chordGlobals.on[1]).inChoir().
After: same call with vt.choirChords[0..1], vt.choirOn[0..1]. makeVoiceTuning (ParameterLayout.h:225-229) copies vt.choirChords[c]=g.chords[c], vt.choirOn[c]=g.on[c] for c in 0..kNumChoirs-1 (=2, array size 2), no other write. Same values, same types, same arguments => behaviour identical. Render/drift tests cover it: mutating the line to `|| true` makes "A leftover Choir voice has no drift" (test_plugin_audio.cpp:603) fail. PASS.

## Line endings
`git diff HEAD --stat` and `--ignore-space-at-eol --stat` are identical (10 files, 424+/50-): no whole-file or EOL-only churn. Index is LF, working tree CRLF (text=auto, `git ls-files --eol`: i/lf w/crlf, not mixed) for all changed source files, incl. tests/plugin/test_plugin_params.cpp. Only the CRLF-conversion warnings on four openspec md files.

## Clang -Werror review (no local clang, read diff)
- CI clang job builds with ETHERNAUTA_BUILD_PLUGIN=OFF (core+tests only); plugin sources and plugin tests are compiled only by MSVC in CI, with JUCE flags and no first-party -Werror (Source/plugin/CMakeLists.txt:34, tests/plugin/CMakeLists.txt:13). No batch-2 file enters the clang -Werror job.
- Changed lines: no unused locals/captures (`plain` lambda used; `[safe]` used), no shadowing of members (members end in `_`), explicit static_casts for float->double, int loop indices on fixed arrays, `<cmath>` added in tests, includes present.
- Exact `pitch_.getValue() == readoutValue_` (VoicePanel.cpp:150): first-party flags lack -Wfloat-equal (cmake/EthernautaWarnings.cmake), true. But JUCE's recommended CLANG flags (JUCEHelperTargets.cmake:76) include -Wfloat-equal, -Wshadow-all, -Wconversion; it would only warn if the plugin were ever built with clang (S2). Both operands are the same stored double, so the comparison is sound.

## Assertion quality / tautologies
No tautologies, no ghost loops (the mode loop iterates a fixed non-empty list). Weak spots: (1) stale-push test still passes with the guard body emptied (mutation d2), W1; (2) the second `onValueChange()` call "must not break anything" has no assertion; (3) "A follower takes its source's tuning but the chord globals" (pre-existing, comment-only edit) cannot fail by construction since the signature takes globals only from g (S3).

## Mutation spot-check (each restored; sha256 of `git diff HEAD` identical before/after: 600b3167...603c)
| Mutation | Result |
|---|---|
| (a) readout ignores Chord Tone (`&& mode != ChordTone`) | KILLED: 2 cases fail (Chord Tone test l.1319/1320; follower of Chord Tone source) |
| (b) Degree selector always `!locked` | KILLED: 3 cases (pins ~808, ~879, "Degree selector is enabled only in Degree" l.1547) |
| (c) follower uses source voice index (`shownVoice`) | KILLED: 1 case (follower test, expectReadout l.1320) |
| (d) delete the re-assert setValue in reassertPitchReadout | KILLED: stale-push test (l.1320 expectReadout) |
| (d2, extra) empty the onValueChange guard (`return;`) | SURVIVED: all pass (W1) |
| (e, extra) processor inChord forced true | KILLED: test_plugin_audio.cpp:603 "A leftover Choir voice has no drift" |
Final rebuild after restore: 134 passed, 1 skipped (same as baseline).

## Issues
CRITICAL: none.
WARNING
- W1 (RESOLVED: guard made synchronous and covered; the empty-body mutation now fails) tests/plugin/test_plugin_params.cpp ~l.1456-1472: the guard's trigger path (VoicePanel.cpp:149-156) is untested; emptying the lambda passes. The gate cannot be pumped in the plugin build; either expose a seam that reports a re-assert is pending, or rely on manual 5.4.
- W2 (RESOLVED: characterization test added) spec "Free, 12-TET, Just": only Free asserts the knob enabled and shows stored pitch; add 12-TET and Just (cheap).
- W3 apply-progress says 11 new [readout] cases; real count is 10 (cosmetic, 338 total is right).
SUGGESTION
- S1 (RESOLVED: seam and callAsync/SafePointer removed) VoicePanel::reassertPitchReadout public as a test seam: justified (JUCE_MODAL_LOOPS_PERMITTED=0, callAsync cannot be pumped), documented in VoicePanel.h and tasks notes; acceptable. Could be made private with a friend/test accessor.
- S2 Note that JUCE's clang flags include -Wfloat-equal; the design line "not enabled" holds only for first-party flags.
- S3 The follower-chord-globals test is not falsifiable; consider dropping or reframing.
- S4 tasks.md 5.1 says -C Release; Debug was used here; Release CPU test remains skipped locally.

## Manual items remaining (task 5.4, user)
1. Hover the disabled pitch knob in a readout mode: does the exact-Hz tooltip show (a disabled slider may not)?
2. Legibility of the dimmed knob and its note text.
3. Text fit: "61.00 (C#4)" and "55.87 (A3)" in the 80x20 box.
4. JUCE attachment ordering: after host automation of the stored pitch, and after changing tuning/root/chord, the knob never flashes or stays on the stored pitch (the callAsync re-assert cannot be pumped by the tests).
