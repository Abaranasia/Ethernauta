#pragma once
#include <ethernauta/Choir.h>
#include <ethernauta/DriftLfo.h>
#include <ethernauta/MasterVolume.h>
#include <ethernauta/TuningEngine.h>
#include <ethernauta/VoiceLink.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace ethernauta::plugin {

// Number of independent drone voices: the single source of truth for the parameter layout, the
// processor's voice array and the editor's panels.
inline constexpr int kNumVoices = 6;

// Default pitch (MIDI note) per voice: an open A-major stack above A2 (A2 E3 A3 C#4 E4 A4), so all
// six voices latched together form a consonant chord. Voice 1 equals VoiceParams{}.midiNote (45).
// Changing the entry of a shipped voice changes only its default, never its ID or range.
inline constexpr float kDefaultPitchNotes[] = {45.0f, 52.0f, 57.0f, 61.0f, 64.0f, 69.0f};
static_assert(sizeof(kDefaultPitchNotes) / sizeof(float) == kNumVoices, "one default pitch per voice");
inline constexpr float defaultPitchNote(int voiceIndex) noexcept { return kDefaultPitchNotes[voiceIndex]; }

// Gain parameter range (dB). The lower bound is the core's mute floor; the upper bound stays below
// the core's own maximum.
inline constexpr float kGainParamMaxDb = 6.0f;

// Bump when the saved state layout changes, and add a migration branch in setStateInformation.
// 1: four parameters per voice. 2: tuning engine (global "root", per-voice tuning/degree/octave).
// 3: snap controls (per-voice "snap" strength, global "snap_hysteresis").
// 4: choir tuning (extra "Choir" tuning choice, global "choir1_chord" and "choir2_chord").
// 5: choir member drift (global "choir_drift").
// 6: master volume (global "master_gain").
// 7: voice linking (per-voice "link" choice).
// 8: chord on/off toggles (global "choir1_on" and "choir2_on").
// 9: Chord Tone tuning (extra "Chord Tone" tuning choice, per-voice "tonechord" and "tonenote").
// 10: per-chord roots (globals "choir1_root" and "choir2_root", 11 = Follow the global root).
inline constexpr int kStateSchemaVersion = 10;

// Version hint attached to every parameter. Parameter IDs are stable strings and must never change
// once shipped (hosts store automation against them).
inline constexpr int kParameterVersion = 1;
// Parameters added after the first release carry a higher hint (used by AU hosts).
inline constexpr int kTuningParameterVersion = 2;
inline constexpr int kSnapParameterVersion = 3;
inline constexpr int kChoirParameterVersion = 4;
inline constexpr int kDriftParameterVersion = 5;
inline constexpr int kMasterParameterVersion = 6;
inline constexpr int kLinkParameterVersion = 7;
inline constexpr int kChoirOnParameterVersion = 8;
inline constexpr int kToneParameterVersion = 9;
inline constexpr int kChordRootParameterVersion = 10;

enum class VoiceParam { Wave, Latch, Gain, Pitch, Tuning, Degree, Octave, Snap, Link, ToneChord, ToneNote };

// Parameter counts. Host automation may address parameters by index, so the layout order is
// append-only: [wave, latch, gain, pitch] for voices 1..N (the original layout), then
// [tuning, degree, octave] for voices 1..N, then the global [root], then [snap] for voices 1..N and
// the global [snap_hysteresis], then the globals [choir1_chord, choir2_chord], then [choir_drift], then
// [master_gain], then [link] for voices 1..N, then the globals [choir1_on, choir2_on], then [tonechord, tonenote] voice by voice
// for voices 1..N, then the globals [choir1_root, choir2_root]. New parameters go at the end, never in between,
// and existing ones are never reordered.
inline constexpr int kNumBaseVoiceParams = 4;   // wave, latch, gain, pitch
inline constexpr int kNumTuningVoiceParams = 3; // tuning, degree, octave
inline constexpr int kNumSnapVoiceParams = 1;   // snap
inline constexpr int kNumLinkVoiceParams = 1;   // link
inline constexpr int kNumToneVoiceParams = 2;   // tonechord, tonenote
inline constexpr int kNumVoiceParams = kNumBaseVoiceParams + kNumTuningVoiceParams + kNumSnapVoiceParams
                                       + kNumLinkVoiceParams + kNumToneVoiceParams;
inline constexpr int kNumGlobalParams = 10;     // root, snap_hysteresis, choir1_chord, choir2_chord, choir_drift, master_gain, choir1_on, choir2_on, choir1_root, choir2_root
inline constexpr int kTotalParams = kNumVoices * kNumVoiceParams + kNumGlobalParams;

// Stable parameter ID for a zero-based voice index: "v1_wave", "v1_latch", "v1_gain", "v1_pitch",
// "v1_tuning", "v1_degree", "v1_octave", "v1_snap", "v1_link", "v1_tonechord", "v1_tonenote", ...
std::string parameterId(int voiceIndex, VoiceParam which);

// Global tuning root (MIDI note, whole notes, same range as the voice pitch).
inline constexpr const char* kRootParamId = "root";
inline constexpr float kRootDefaultNote = 45.0f; // A2 = 110 Hz

// Global snap hysteresis for every voice's Just snapping, in cents (see VoiceTuning). The default is
// the core's kDefaultSnapHysteresisCents.
inline constexpr const char* kSnapHysteresisParamId = "snap_hysteresis";
inline constexpr float kSnapHysteresisMaxCents = 50.0f;

// Choir chord per choir (a choir is a chord tuned from the shared root; chords fill the voices in order,
// see ethernauta::resolveChoirSlot: two triads = voices 1-3 and 4-6). Choices follow
// ethernauta::ChoirChord (append-only), default Major. A voice follows its choir's chord only while its
// tuning is set to Choir (the last "v{n}_tuning" choice) and it sits inside a chord slot.
inline constexpr const char* kChoir1ChordParamId = "choir1_chord";
inline constexpr const char* kChoir2ChordParamId = "choir2_chord";
inline constexpr int kNumChoirs = 2;
static_assert(kNumVoices == ethernauta::kChoirVoices, "the chords are laid over every voice");
// Chord parameter ID per choir; the choir of a voice comes from ethernauta::resolveChoirSlot.
inline constexpr const char* kChoirChordParamIds[kNumChoirs] = {kChoir1ChordParamId, kChoir2ChordParamId};

// Chord on/off per choir (bool, default on). An off chord takes zero voices: the remaining chord fills the
// voices from the start (see ethernauta::resolveChoirSlot), and a Choir-tuned voice in no chord plays like Free.
inline constexpr const char* kChoir1OnParamId = "choir1_on";
inline constexpr const char* kChoir2OnParamId = "choir2_on";
inline constexpr const char* kChoirOnParamIds[kNumChoirs] = {kChoir1OnParamId, kChoir2OnParamId};

// Per-chord root (int, 11..96, default 11 = Follow): "choir1_root" and "choir2_root". 11 (ethernauta::kChordRootFollow)
// means the chord is tuned from the global root, exactly as before; 12..96 is an absolute MIDI note root for that
// chord, used by Choir and Chord Tone voices only (see ethernauta::resolveChordRootHz). Global: voice links never
// copy it. Displayed as "Follow" at 11 and like the global root otherwise (e.g. "52.00 (E3)").
inline constexpr const char* kChoir1RootParamId = "choir1_root";
inline constexpr const char* kChoir2RootParamId = "choir2_root";
inline constexpr const char* kChoirRootParamIds[kNumChoirs] = {kChoir1RootParamId, kChoir2RootParamId};

// Choir member drift depth in cents (0..ethernauta::kMaxDriftCents, default 0 = off). Global: every
// voice whose tuning is Choir drifts by up to +-depth cents (see DriftLfo); other tuning modes never drift.
inline constexpr const char* kChoirDriftParamId = "choir_drift";
inline constexpr float kChoirDriftMaxCents = static_cast<float>(ethernauta::kMaxDriftCents);
inline constexpr float kChoirDriftDefaultCents = 0.0f;

// Master volume in dB (kMasterMinDb..kMasterMaxDb = -60..0, default 0 = unity). Applied after the tanh
// master stage, so the output stays within [-1, 1] at every setting; at the minimum it is exactly muted.
inline constexpr const char* kMasterGainParamId = "master_gain";
inline constexpr float kMasterGainDefaultDb = 0.0f;

// Voice link choice per voice ("v{n}_link"): choice 0 = None (default), choice k = follow voice k. The
// list is the same for every voice; a voice selecting itself is treated as None (see VoiceLink.h), so the
// choice list stays stable. A follower copies wave, gain, pitch, tuning, degree, octave and snap from its
// source; it never copies its latch.
inline constexpr int kNumLinkChoices = kNumVoices + 1;
inline juce::StringArray voiceLinkNames()
{
    juce::StringArray names;
    names.add("None");
    for (int v = 1; v <= kNumVoices; ++v) names.add("V" + juce::String(v));
    return names;
}

// Display names of the chord choices, in ethernauta::ChoirChord order (shared by the parameter layout
// and the editor's selectors).
inline constexpr const char* kChoirChordNames[ethernauta::kNumChoirChords] = {
    "Major", "Minor", "Septimal Minor", "Supermajor", "Sus2", "Sus4", "Maj7", "Min7", "Dom7", "Add9"};
inline juce::StringArray choirChordNames()
{
    juce::StringArray names;
    for (const char* n : kChoirChordNames) names.add(n);
    return names;
}

// Chord Tone tuning (the last "v{n}_tuning" choice, index kTuningChordToneIndex): a free voice plays one note
// of a chord, shifted by its octave. "v{n}_tonechord" picks the choir (Chord 1 or Chord 2, default Chord 1) and
// "v{n}_tonenote" the note (Note 1 = the root, default, up to Note 4). A note past the chord's size resolves to
// the root. The voice follows the choir's current chord type live and keeps following it when that choir is off.
inline constexpr int kTuningChordToneIndex = static_cast<int>(ethernauta::TuningMode::ChordTone);
inline constexpr int kNumToneChordChoices = kNumChoirs;
inline constexpr int kNumToneNoteChoices = ethernauta::kMaxChoirSize;
inline juce::StringArray toneChordNames()
{
    juce::StringArray names;
    for (int c = 1; c <= kNumToneChordChoices; ++c) names.add("Chord " + juce::String(c));
    return names;
}
inline juce::StringArray toneNoteNames()
{
    juce::StringArray names;
    for (int n = 1; n <= kNumToneNoteChoices; ++n) names.add("Note " + juce::String(n));
    return names;
}

// Display names of the per-voice tuning modes, in ethernauta::TuningMode order (append-only; shared by the
// parameter layout and the voice panel).
inline juce::StringArray tuningModeNames()
{
    return juce::StringArray{"Free", "12-TET", "Just", "Degree", "In chord", "Chord Tone"};
}

// UI/automation range of the pitch parameter (MIDI notes); the core accepts a wider range.
inline constexpr float kPitchMinNote = 12.0f;
inline constexpr float kPitchMaxNote = 96.0f;

// The chord-root sentinel and range are the core's constants; tie them to the pitch range so they cannot drift.
static_assert(ethernauta::kChordRootFollow == static_cast<int>(kPitchMinNote) - 1,
              "Follow sits one below the lowest chord root");
static_assert(ethernauta::kMinChordRootNote == static_cast<int>(kPitchMinNote), "chord roots share the pitch range");
static_assert(ethernauta::kMaxChordRootNote == static_cast<int>(kPitchMaxNote), "chord roots share the pitch range");

// ChordGlobals: the block-wide chord inputs of the tuning, shared by every voice (a voice's own chord role
// comes from its position, see ethernauta::resolveChoirSlot). Built ONCE per block from the raw parameter values.
//   chords  the chord type of each choir (already clamped to a valid ChoirChord)
//   on      whether each chord is switched on (an off chord takes no voices)
//   roots   each chord's raw root parameter, a MIDI note; ethernauta::kChordRootFollow (11) = Follow the global
//           root. Not sanitised here: the core does that (ethernauta::resolveChordRootHz).
struct ChordGlobals {
    ethernauta::ChoirChord chords[kNumChoirs] = {ethernauta::ChoirChord::Major, ethernauta::ChoirChord::Major};
    bool on[kNumChoirs] = {true, true};
    double roots[kNumChoirs] = {static_cast<double>(ethernauta::kChordRootFollow),
                                static_cast<double>(ethernauta::kChordRootFollow)};
};

// A chord parameter's raw value as a ChoirChord: rounded, then clamped to the valid chords. Pure, noexcept,
// allocation-free, any thread.
inline ethernauta::ChoirChord chordFromRaw(float raw) noexcept
{
    return static_cast<ethernauta::ChoirChord>(
        std::clamp(static_cast<int>(std::lround(raw)), 0, ethernauta::kNumChoirChords - 1));
}

// The effective VoiceTuning of one voice: `s` is the voice's settings AFTER link resolution (a follower holds
// its source's values), `g` the shared chord globals, `snapHysteresisCents` the global Just hysteresis. The
// chord globals are assigned from `g`, never from `s`, so a follower never copies them. Pure, noexcept,
// allocation-free, any thread: processBlock and the editor's readout both use it.
inline ethernauta::VoiceTuning makeVoiceTuning(const ethernauta::LinkedVoiceSettings& s, const ChordGlobals& g,
                                               double snapHysteresisCents) noexcept
{
    ethernauta::VoiceTuning vt;
    vt.mode = static_cast<ethernauta::TuningMode>(
        std::clamp(static_cast<int>(std::lround(s.tuning)), 0, ethernauta::kNumTuningModes - 1));
    vt.degree = static_cast<int>(std::lround(s.degree));
    vt.octave = static_cast<int>(std::lround(s.octave));
    vt.snapStrength = static_cast<double>(s.snap);
    // Chord Tone only: which choir's chord and which note (a note past the chord's size resolves to the root).
    vt.toneChoir = std::clamp(static_cast<int>(std::lround(s.toneChord)), 0, kNumChoirs - 1);
    vt.toneNote = std::clamp(static_cast<int>(std::lround(s.toneNote)), 0, kNumToneNoteChoices - 1);
    vt.snapHysteresisCents = snapHysteresisCents;
    // Both chords are global; chords fill the voices in order (only used in Choir mode).
    // The chord roots are global too: taken from `g`, never from `s`, so a follower never copies them.
    for (int c = 0; c < kNumChoirs; ++c) {
        vt.choirChords[c] = g.chords[c];
        vt.choirOn[c] = g.on[c];
        vt.chordRootNote[c] = g.roots[c];
    }
    return vt;
}

// Appends the tuning root, the first global parameter.
void addGlobalParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the snap parameters (one strength per voice, then the global hysteresis). They come after
// the tuning globals so no earlier parameter index moves.
void addSnapParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the two choir chord parameters (after the snap parameters, so no earlier index moves).
void addChoirParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the choir drift depth (after the choir chords, so no earlier index moves).
void addDriftParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the master volume (after the choir drift, so no earlier index moves).
void addMasterParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the voice link choice of every voice (after the master volume, so no earlier index moves).
void addLinkParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the two chord on/off toggles (after the voice links, so no earlier index moves).
void addChoirOnParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the Chord Tone choices of every voice (after the chord toggles, so no earlier index moves).
void addToneParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the two per-chord roots (after Chord Tone, so no earlier index moves): indices 74 and 75.
void addChordRootParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout);

// Appends the original four parameters of one voice (wave, latch, gain, pitch).
void addVoiceBaseParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout, int voiceIndex);

// Appends the tuning parameters of one voice (tuning, degree, octave).
void addVoiceTuningParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout, int voiceIndex);

// Builds the layout in the append-only order documented at kNumBaseVoiceParams.
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace ethernauta::plugin
