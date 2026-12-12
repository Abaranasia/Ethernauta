# Per-chord root Specification

## Purpose

Each chord (Chord 1, Chord 2) MAY follow the global root or hold its own absolute root note.

## Requirements

### Requirement: Parameters and ordering

The plugin MUST append `choir1_root` and `choir2_root` at indices 74 and 75, range 11..96, default 11. Value 11 MUST mean "Follow" (displayed as plain "Follow"); other values MUST display as MIDI notes like the global root. Existing IDs and indices 0..73 MUST NOT change.

#### Scenario: Order and defaults
- GIVEN a freshly built layout
- WHEN parameters are enumerated
- THEN index 74 is `choir1_root`, 75 is `choir2_root`, both at 11, and 0..73 are unchanged

### Requirement: Follow is today's behaviour

When a chord is Follow, its voices MUST be bit-identical to the previous build.

#### Scenario: Default render
- GIVEN both chord roots Follow and any global root
- WHEN audio is rendered in In chord and Chord Tone modes
- THEN output equals the pre-change output sample for sample

### Requirement: Explicit chord root

A chord with root R (not Follow) MUST tune In chord and Chord Tone voices from R, absolute, regardless of the global root. Only that chord's voices MUST change.

#### Scenario: Two chords, two roots
- GIVEN global root A2, Chord 1 Follow, Chord 2 root E3
- WHEN In chord voices sound
- THEN Chord 1 voices are tuned from A2 and Chord 2 voices from E3

#### Scenario: Global root moves
- GIVEN Chord 2 root E3
- WHEN the global root changes
- THEN Chord 2 pitches are unchanged and Follow chords move

### Requirement: Chord Tone and leftover voices

Chord Tone MUST use the selected chord's root even when that chord is switched off. A leftover Choir voice (no chord slot) MUST keep global behaviour.

#### Scenario: Chord Tone on an off chord
- GIVEN Chord 2 off with root E3, a voice in Chord Tone on Chord 2
- WHEN it sounds
- THEN it is tuned from E3

#### Scenario: Leftover voice
- GIVEN more Choir voices than chord slots and a chord root set
- WHEN the extra voice sounds
- THEN its pitch ignores the chord root

### Requirement: Other modes unaffected

Free, 12-TET, Just and Degree MUST use the global root only; snap and hysteresis keys MUST NOT change.

#### Scenario: Chord roots ignored
- GIVEN chord roots set
- WHEN voices in those modes render
- THEN output equals the same render with both chords Follow

### Requirement: Sentinel and sanitising

The Follow sentinel MUST NOT reach `pitchToHz`. Stored or supplied values outside 11..96 or non-finite MUST be sanitised to a valid value (Follow, or clamped) without undefined behaviour.

#### Scenario: Bad values
- GIVEN a chord root of 11, 0, 200 or NaN
- WHEN the effective root is resolved
- THEN 11 yields the global root exactly, and the others yield a finite in-range note or Follow

### Requirement: State schema 10

State schema MUST be 10. Loading schema 9 or older MUST set both chord roots to Follow. Schema 10 MUST round-trip both values.

#### Scenario: Migration
- GIVEN saved state of schema 9 (or older)
- WHEN it is loaded
- THEN both chord roots are Follow and other parameters are preserved

#### Scenario: Round trip
- GIVEN chord roots E3 and Follow
- WHEN state is saved and reloaded
- THEN both values are restored

### Requirement: Links and glide

Chord roots MUST be global; voice links MUST NOT copy them. A chord-root change MUST glide via the existing 80 ms glide, with no new smoother.

#### Scenario: Linked voices
- GIVEN voice links enabled
- WHEN a chord root changes
- THEN all chord voices follow the single global chord root value

#### Scenario: Glide
- GIVEN a sounding chord voice
- WHEN its chord root changes
- THEN pitch glides to the new target over the existing glide time

### Requirement: Real-time safety

Resolving chord roots in `Source/core` MUST NOT allocate, lock, or throw, and the core MUST stay JUCE-free.

#### Scenario: Core guard
- GIVEN the core build
- WHEN the `core_links_no_juce` test runs
- THEN it passes

### Requirement: Editor row

The editor MUST show a new row under the chord row with "Chord 1 root" and "Chord 2 root" sliders, each with a Follow position, bound to the parameters. README MUST document the feature.

#### Scenario: Controls exist
- GIVEN the editor is created
- WHEN its components are inspected
- THEN both sliders exist, are bound, and show "Follow" at the minimum

## Out of scope

Pitch-knob readout, per-chord transpose, link semantics.
