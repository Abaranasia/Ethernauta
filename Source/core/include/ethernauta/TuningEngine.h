#pragma once
#include <ethernauta/Choir.h>
#include <ethernauta/JustSnap.h>
#include <ethernauta/Tuning.h>

#include <atomic>

namespace ethernauta {

// Order matches the plugin's "v{n}_tuning" choice indices; do not reorder.
enum class TuningMode { Free = 0, EqualTempered = 1, Just = 2, Degree = 3, Choir = 4, ChordTone = 5 };
inline constexpr int kNumTuningModes = 6;

inline constexpr int kMinOctaveOffset = -3;
inline constexpr int kMaxOctaveOffset = 3;

struct VoiceTuning {
    TuningMode mode = TuningMode::Free;
    int degree = 0; // index into kJustTable (Degree mode only)
    int octave = 0; // octaves added to the tuned result (all modes except Free)
    // Just mode only. 1 = full snap (default, the original behaviour), 0 = the voice's own pitch,
    // linear in cents in between. Clamped to [0, 1]; NaN counts as 0.
    double snapStrength = 1.0;
    // Just mode only. A voice leaves its grid point only once another is closer by more than this.
    double snapHysteresisCents = kDefaultSnapHysteresisCents;
    // Choir mode only: the chord of each choir (global, same for every voice). Chords fill the voices in
    // order (see resolveChoirSlot in Choir.h); a Choir-tuned voice in no chord plays like Free.
    ChoirChord choirChords[2] = {ChoirChord::Major, ChoirChord::Major};
    // Whether each choir is switched on (global). An off choir takes no voices (see resolveChoirSlot).
    bool choirOn[2] = {true, true};
    // ChordTone mode only: which choir's chord the voice follows (0 = choir 1, 1 = choir 2; anything else
    // counts as choir 1) and which note of it (0 = root). A note past the chord's size resolves to the root.
    int toneChoir = 0;
    int toneNote = 0;
    // Choir and ChordTone only: the root of each chord (global, same for every voice), a MIDI note. The
    // default, kChordRootFollow, means the chord uses the engine's global root, exactly as before. Any other
    // value is an absolute root that does not move with setRoot(); see resolveChordRootHz() in Choir.h for
    // the sanitising. Free, EqualTempered, Just and Degree ignore it.
    double chordRootNote[2] = {static_cast<double>(kChordRootFollow), static_cast<double>(kChordRootFollow)};
};

// The nominal frequency of a voice in a structural mode: Degree, Choir (in a chord slot) or ChordTone. Returns
// 0.0 - "no structural target" - for Free, EqualTempered, Just, a Choir voice in no chord slot, an unknown mode
// and a voice outside [0, TuningEngine::kMaxVoices). A real structural target is never 0, so callers test
// `hz > 0.0`. Pure (no drift, no glide, no snap memory), noexcept, allocation-free, JUCE-free, any thread:
// TuningEngine::targetHz() and the editor's readout both use it, so they cannot drift apart. `rootHz` is the
// global root; the octave and degree are clamped here exactly as targetHz() always did.
double structuralTargetHz(int voice, const VoiceTuning& tuning, double rootHz) noexcept;

// Computes each voice's target frequency from ONE shared root, never neighbour to neighbour, so
// intervals cannot accumulate comma drift. Allocation-free; call from the audio thread only
// (setSnapCandidates() is the one exception: message thread, see below).
//
//   Free           the voice's own frequency, unchanged
//   EqualTempered  nearest 12-TET semitone relative to the root, octave kept
//   Just           nearest snap candidate (default: the octave-reduced just scale) relative to the
//                  root, octave kept, pulled with snapStrength; see JustSnap.h
//   Degree         root * ratio(degree) * 2^octave; ignores the voice's own frequency
//   Choir          root * choirRatio(chord, member) * 2^octave, where the chord and member come from
//                  resolveChoirSlot(choirChords[0], choirChords[1], voice, choirOn[0], choirOn[1]) (see Choir.h); ignores the
//                  voice's own frequency. A voice in no chord falls back to Free (its own frequency).
//   ChordTone      root * chordToneRatio(choirChords[toneChoir], toneNote) * 2^octave; ignores the voice's own
//                  frequency, its slot and the chord on/off flags (it keeps following an off chord).
//
// Snapping has hysteresis: a voice leaves its current grid point only once another point is more than
// the hysteresis closer (kHysteresisCents for 12-TET; VoiceTuning::snapHysteresisCents for Just),
// so jitter around a midpoint cannot flap the target. The memory is per voice and cleared when the voice leaves the snapping modes.
class TuningEngine {
public:
    static constexpr int kMaxVoices = 16;
    static constexpr double kHysteresisCents = 3.0; // 12-TET only; independent of the Just default

    void reset() noexcept;
    // Root as a MIDI note plus cents (pitchToHz conventions). Non-finite input is replaced by A2.
    void setRoot(double midiNote, double cents = 0.0) noexcept;
    // The frequency setRoot() stores for a note and cents (same clamping, non-finite note -> A2, non-finite
    // cents -> 0). Pure, so the editor can show the root without touching the engine.
    static double rootNoteToHz(double midiNote, double cents = 0.0) noexcept;
    // Publishes the Just-mode candidate set (default: the just scale). Wait-free, allocation-free.
    //
    // Thread contract (exactly one thread in each role):
    //   message thread  setSnapCandidates()                         (single writer)
    //   audio thread    targetHz(), reset(), snapCandidates()       (single reader; owns memory_)
    // setRoot() and rootHz() are plain, unsynchronised state and stay audio-thread (or pre-start) only.
    // The set takes effect at the audio thread's next targetHz()/reset() call: that call adopts the
    // latest published set and clears every voice's snap memory, once per adopted set (sets published
    // twice before the audio thread runs are coalesced, only the last is adopted). The setter never
    // touches memory_. With a single thread doing both, "set, then next targetHz()" behaves as before.
    void setSnapCandidates(const SnapCandidates& candidates) noexcept;
    // The set the audio thread currently uses (the last adopted one). Audio thread only; it does not
    // yet reflect a set published but not adopted.
    const SnapCandidates& snapCandidates() const noexcept { return slots_[readIdx_]; }
    double rootHz() const noexcept { return rootHz_; }

    // `freeHz` is the voice's own pitch. The result is always finite and positive.
    double targetHz(int voice, const VoiceTuning& tuning, double freeHz) noexcept;

private:
    struct Memory {
        TuningMode mode = TuningMode::Free;
        long long key = 0; // grid point index, valid when mode is a snapping mode
    };

    // Adopts a pending published set, if any, and clears all voice memory. Audio thread only.
    void adoptPending() noexcept;

    // Triple buffer. Of the three slots, one is owned by the reader (readIdx_), one by the writer
    // (writeIdx_), and one sits in the mailbox (mailbox_ low bits). Each side writes only to the slot
    // it owns, so a slot is never read and written at once and no copy is ever torn. Chosen over a
    // seqlock because the reader must never retry or see a half-written set, and over a mutex or
    // spinlock because the audio side must stay wait-free; the cost is two spare 530-byte slots.
    // A set is never copied on the audio thread: adopting is an index swap.
    static constexpr int kDirty = 4; // mailbox_ flag: the mailbox slot holds an unadopted publication
    static constexpr int kIdxMask = 3;
    static_assert(std::atomic<int>::is_always_lock_free, "the handoff must be lock-free");

    static SnapCandidates defaultCandidates() noexcept
    {
        SnapCandidates c;
        c.setJustScale();
        return c;
    }

    double rootHz_ = 110.0;
    SnapCandidates slots_[3] = {defaultCandidates(), defaultCandidates(), defaultCandidates()};
    int readIdx_ = 0;  // audio thread only
    int writeIdx_ = 1; // message thread only
    std::atomic<int> mailbox_{2}; // slot index, plus kDirty when freshly published
    Memory memory_[kMaxVoices];   // audio thread only
};

} // namespace ethernauta
