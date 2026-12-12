#pragma once
#include <ethernauta/Tuning.h>

#include <cmath>

namespace ethernauta {

// A choir is a musical chord: a group of voices tuned together from the ONE shared root (never
// neighbour to neighbour, so intervals cannot accumulate comma drift). Member 0 is the root. The number
// of members comes from the chord (3 for the triads, 4 for the sevenths and add9, at most kMaxChoirSize).
inline constexpr int kMaxChoirSize = 4;
// Number of voices the chords are laid over (zero-based voices 0..kChoirVoices-1).
inline constexpr int kChoirVoices = 6;

// The chord a choir sings. The order is a stable contract (stored in presets and automation):
// entries may only be appended.
enum class ChoirChord : int {
    Major = 0,
    Minor = 1,
    SeptimalMinor = 2,
    Supermajor = 3,
    Sus2 = 4,
    Sus4 = 5,
    Maj7 = 6,
    Min7 = 7,
    Dom7 = 8,
    Add9 = 9
};
inline constexpr int kNumChoirChords = 10;

namespace detail {
struct ChoirRatio {
    int num;
    int den;
};
// [chord][member]: exact just ratios above the root. Cells past a chord's size are unused (1/1).
inline constexpr ChoirRatio kChoirTable[kNumChoirChords][kMaxChoirSize] = {
    {{1, 1}, {5, 4}, {3, 2}, {1, 1}},  // Major          1  5/4 3/2
    {{1, 1}, {6, 5}, {3, 2}, {1, 1}},  // Minor          1  6/5 3/2
    {{1, 1}, {7, 6}, {3, 2}, {1, 1}},  // SeptimalMinor  1  7/6 3/2
    {{1, 1}, {9, 7}, {3, 2}, {1, 1}},  // Supermajor     1  9/7 3/2
    {{1, 1}, {9, 8}, {3, 2}, {1, 1}},  // Sus2           1  9/8 3/2
    {{1, 1}, {4, 3}, {3, 2}, {1, 1}},  // Sus4           1  4/3 3/2
    {{1, 1}, {5, 4}, {3, 2}, {15, 8}}, // Maj7           1  5/4 3/2 15/8
    {{1, 1}, {6, 5}, {3, 2}, {9, 5}},  // Min7           1  6/5 3/2 9/5
    {{1, 1}, {5, 4}, {3, 2}, {7, 4}},  // Dom7           1  5/4 3/2 7/4 (harmonic seventh)
    {{1, 1}, {5, 4}, {3, 2}, {9, 4}},  // Add9           1  5/4 3/2 9/4
};
inline constexpr int kChoirSizes[kNumChoirChords] = {3, 3, 3, 3, 3, 3, 4, 4, 4, 4};
// Appending a chord to the enum, the ratio table or the size array without the others must not compile.
static_assert(sizeof(kChoirSizes) / sizeof(kChoirSizes[0]) == kNumChoirChords, "one size per chord");
static_assert(sizeof(kChoirTable) / sizeof(kChoirTable[0]) == kNumChoirChords, "one ratio row per chord");
static_assert(static_cast<int>(ChoirChord::Add9) + 1 == kNumChoirChords, "the last enum entry closes the chord list");

constexpr int sanitizedChord(ChoirChord chord) noexcept
{
    const int c = static_cast<int>(chord);
    return (c >= 0 && c < kNumChoirChords) ? c : 0; // an out-of-range chord counts as Major
}
constexpr const ChoirRatio& choirEntry(ChoirChord chord, int member) noexcept
{
    const int ci = sanitizedChord(chord);
    // An out-of-range member (including one past the chord's size) counts as the root (1/1).
    const int mi = (member >= 0 && member < kChoirSizes[ci]) ? member : 0;
    return kChoirTable[ci][mi];
}
} // namespace detail

// Number of members (voices) of a chord: 3 or 4. Out-of-range chord -> Major (3). Pure, noexcept.
inline constexpr int choirSize(ChoirChord chord) noexcept { return detail::kChoirSizes[detail::sanitizedChord(chord)]; }

// Where a voice sits among the two choirs. choir is 0 or 1, or -1 when the voice is in no chord.
struct ChoirSlot {
    int choir = -1;
    int member = 0;
    constexpr bool inChoir() const noexcept { return choir >= 0; }
};

// Chords fill the voices in order: choir 1 takes voices 0..n1-1 (n1 = choirSize(chord1)), choir 2 takes the
// next n2 voices, and every later voice is in no chord. Only voices below kChoirVoices exist, so a choir 2
// that does not fit is truncated (its missing members simply do not exist). Two triads give 0-2 and 3-5.
// A choir that is switched off (choir1On / choir2On false) takes ZERO voices, so the fill skips it: with
// choir 1 off, choir 2 starts at voice 0; with both off no voice is in a chord. Both default to on, which
// gives exactly the layout without the flags. The position depends only on the chords and flags, never on
// any voice's tuning mode. Pure, noexcept.
constexpr ChoirSlot resolveChoirSlot(ChoirChord chord1, ChoirChord chord2, int voice, bool choir1On = true,
                                     bool choir2On = true) noexcept
{
    if (voice < 0 || voice >= kChoirVoices) return {};
    const int n1 = choir1On ? choirSize(chord1) : 0;
    const int n2 = choir2On ? choirSize(chord2) : 0;
    if (voice < n1) return {0, voice};
    if (voice < n1 + n2) return {1, voice - n1};
    return {};
}

// Ratio of a member above the root, as an exact num/den division. Out-of-range chord -> Major,
// out-of-range member -> member 0 (ratio 1). Pure, allocation-free, noexcept.
inline constexpr double choirRatio(ChoirChord chord, int member) noexcept
{
    const auto& e = detail::choirEntry(chord, member);
    return static_cast<double>(e.num) / static_cast<double>(e.den);
}

// Ratio above the root of note `note` (0 = root) of `chord`, for a free voice tuned to one chord tone
// (TuningMode::ChordTone). Same sanitising contract as choirRatio(): an out-of-range chord counts as Major and
// a note past the chord's size (or negative) resolves to the root (1/1). Pure, allocation-free, noexcept.
inline constexpr double chordToneRatio(ChoirChord chord, int note) noexcept { return choirRatio(chord, note); }

// Per-chord root. A chord's root parameter holds a MIDI note; kChordRootFollow (one below the lowest note,
// kMinChordRootNote) is the "Follow the global root" sentinel and must never reach pitchToHz().
inline constexpr int kChordRootFollow = 11;
inline constexpr int kMinChordRootNote = 12;
inline constexpr int kMaxChordRootNote = 96;

// Effective root of one chord. Follow (anything below 11.5, including NaN and -inf) returns globalRootHz
// unchanged, bit for bit. Above kMaxChordRootNote counts as kMaxChordRootNote; otherwise the value is rounded
// to a whole note and converted like the global root (pitchToHz(note, 0)). Pure, allocation-free, noexcept,
// callable from any thread.
inline double resolveChordRootHz(double chordRootNote, double globalRootHz) noexcept
{
    // `!(x >= lo)` is also true for NaN, so a NaN chord root counts as Follow.
    if (!(chordRootNote >= static_cast<double>(kMinChordRootNote) - 0.5)) return globalRootHz;
    const double n = chordRootNote > static_cast<double>(kMaxChordRootNote)
                         ? static_cast<double>(kMaxChordRootNote)
                         : std::floor(chordRootNote + 0.5);
    return pitchToHz(static_cast<float>(n), 0.0f);
}

// The same interval in cents (1200 * log2(ratio)); same sanitising as choirRatio().
inline double choirCents(ChoirChord chord, int member) noexcept { return ratioToCents(choirRatio(chord, member)); }

} // namespace ethernauta
