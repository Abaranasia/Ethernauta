# Pitch knob readout Specification

## Purpose

In structural tuning modes the engine ignores the stored pitch. The pitch knob MUST instead show the note the voice actually plays and be locked. Audio, parameters and state are unchanged.

## Requirements

### Requirement: Single structural target function

Core MUST expose a pure `structuralTargetHz(voice, VoiceTuning, rootHz)` returning the nominal Hz for Degree, In chord in an active slot, and Chord Tone, and 0 for every other case (Free, 12-TET, Just, In chord in no slot). `TuningEngine::targetHz` and the editor's VoicePanel MUST both use it. The engine result MUST be bit-identical to the previous per-mode formulas (same operand order, exact `==`). The root-note-to-Hz conversion MUST be shared by `setRoot` and the editor.

#### Scenario: Engine bit-identity
- GIVEN every structural mode, slot, degree, octave, tone note, chord type and chord root (Follow and explicit)
- WHEN `targetHz` is compared with the old formulas
- THEN results are exactly equal

#### Scenario: Non-structural cases
- GIVEN Free, 12-TET, Just, or In chord in no slot
- WHEN `structuralTargetHz` is called
- THEN it returns 0

### Requirement: hzToMidiNote

`Tuning.h` MUST provide `hzToMidiNote(double)` as the inverse of `pitchToHz`. It MUST be finite for any input, and the knob value MUST be clamped to the pitch range ends.

#### Scenario: Round trip
- GIVEN a note N in the pitch range
- WHEN `hzToMidiNote(pitchToHz(N, 0))` is evaluated
- THEN it equals N within float tolerance

#### Scenario: Range ends
- GIVEN a target above note 96 or below the range minimum
- WHEN the readout is set
- THEN the knob shows the nearest range end and the tooltip shows the exact Hz

### Requirement: Readout modes

When a voice's effective tuning (after link resolution) is In chord with the voice in an ACTIVE chord slot, Chord Tone, or Degree, the pitch knob MUST be disabled and its value set with `dontSendNotification` to `hzToMidiNote(structuralTargetHz(...))`, rendering e.g. "55.87 (A3)". The readout MUST be the nominal note (no drift, no glide) and the knob MUST carry an exact-Hz tooltip.

#### Scenario: Degree
- GIVEN root A2 (110 Hz), Degree fifth, octave 0
- WHEN the panel refreshes
- THEN the knob is disabled and shows the note of 165 Hz

#### Scenario: In chord slot
- GIVEN Chord 1 on with a chord type, voice 2 in slot member 2, Chord 1 Follow
- WHEN the panel refreshes
- THEN the knob shows the note of root x member ratio x octave

#### Scenario: Chord Tone, Note 4 of a triad
- GIVEN Chord Tone, tone note 4, a triad
- WHEN the panel refreshes
- THEN the knob shows the chord root note (plus octave)

#### Scenario: Chord Tone on a switched-off chord
- GIVEN Chord 2 off, Chord Tone on Chord 2
- WHEN the panel refreshes
- THEN the knob is disabled and shows the Chord 2 tone note

#### Scenario: Chord roots
- GIVEN Chord 1 Follow, Chord 2 root E3, global root A2
- WHEN voices on each chord refresh
- THEN Chord 1 readouts derive from A2 and Chord 2 readouts from E3

### Requirement: Non-readout modes stay editable

In Free, 12-TET and Just the knob MUST stay enabled and show the stored pitch. A leftover In chord voice in no active slot MUST stay enabled and editable.

#### Scenario: Leftover voice
- GIVEN more In chord voices than active slots
- WHEN the extra voice refreshes
- THEN its knob is enabled and shows its stored pitch

#### Scenario: Free, 12-TET, Just
- GIVEN a voice in any of these modes (not linked)
- WHEN it refreshes
- THEN the knob is enabled and shows its stored pitch

### Requirement: Link followers

A linked follower MUST use the source's tuning, tone chord/note, degree and octave, with the follower's OWN voice index for chord-slot resolution. Existing link locking MUST be preserved.

#### Scenario: Follower of a Chord Tone source
- GIVEN voice 3 linked to a source in Chord Tone
- WHEN voice 3 refreshes
- THEN its knob is disabled and shows the source's tone note

#### Scenario: Follower slot
- GIVEN a source In chord and a follower in a different slot
- WHEN the follower refreshes
- THEN it shows its own slot's note

### Requirement: Stored pitch is never written and is restored

The readout MUST NOT write the stored pitch parameter. When the voice leaves readout mode, the knob MUST show and re-enable the stored pitch. Host automation of the stored pitch while in readout mode MUST NOT replace the readout.

#### Scenario: Leaving readout
- GIVEN a stored pitch P and a voice in readout mode
- WHEN the tuning changes to Free
- THEN the knob is enabled and shows P, and the parameter still equals P

#### Scenario: Automation
- GIVEN a voice in readout mode
- WHEN the host changes the stored pitch
- THEN after the refresh the knob still shows the readout; leaving readout shows the new stored value

### Requirement: Degree selector gating

The Degree selector MUST be enabled only when the effective tuning is Degree and the voice is not a locked follower.

#### Scenario: Default Free
- GIVEN a voice at default Free tuning
- WHEN it refreshes
- THEN the Degree selector is disabled (the two old plugin tests pinning enabled change deliberately)

#### Scenario: Follower
- GIVEN a linked follower whose source is Degree
- WHEN it refreshes
- THEN its Degree selector stays disabled

### Requirement: Refresh triggers

The readout MUST refresh when any of these change: voice tuning, degree, octave, tone chord, tone note, link; either chord type; either chord toggle; the global root; either chord root. The root and chord-root parameter IDs MUST be added to the editor's watched IDs.

#### Scenario: Each trigger
- GIVEN a voice in readout mode
- WHEN each trigger is changed in turn
- THEN the knob text updates to the new note after the async refresh

### Requirement: Thread safety and no behaviour change

The editor MUST compute the readout on the message thread from APVTS values and pure core functions, and MUST NOT call the engine or touch audio-thread state. The core MUST stay JUCE-free and real-time safe. No parameters, state or schema change; audio output MUST be unchanged.

#### Scenario: Guards
- GIVEN the build
- WHEN `core_links_no_juce` and existing render tests run
- THEN they pass unchanged; parameter count and state schema are unchanged

## Out of scope

Live frequency meter, drift or glide display, audio-path changes.
