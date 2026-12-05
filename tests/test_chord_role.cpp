#include <ethernauta/ChordRole.h>

#include <catch2/catch_test_macros.hpp>

namespace et = ethernauta;
using Kind = et::VoiceChordRole::Kind;
using et::ChoirChord;
using et::TuningMode;

namespace {
et::VoiceChordRole role(int voice, TuningMode mode, ChoirChord c1 = ChoirChord::Major, ChoirChord c2 = ChoirChord::Major,
                        bool on1 = true, bool on2 = true, int toneChoir = 0, int toneNote = 0)
{
    return et::describeVoiceChordRole(voice, mode, c1, c2, on1, on2, toneChoir, toneNote);
}
} // namespace

TEST_CASE("Choir voices report their chord and member in a 3+3 layout", "[chordrole]")
{
    for (int v = 0; v < 6; ++v) {
        const auto r = role(v, TuningMode::Choir);
        CHECK(r.kind == Kind::Member);
        CHECK(r.choir == v / 3);
        CHECK(r.note == v % 3);
        CHECK_FALSE(r.chordIsOff);
    }
}

TEST_CASE("Choir voices follow the in-order fill in a 4+2 layout and leftovers are Free", "[chordrole]")
{
    // Maj7 (4) + Major (3): choir 2 only fits two voices.
    const int expectChoir[6] = {0, 0, 0, 0, 1, 1};
    const int expectNote[6] = {0, 1, 2, 3, 0, 1};
    for (int v = 0; v < 6; ++v) {
        const auto r = role(v, TuningMode::Choir, ChoirChord::Maj7, ChoirChord::Major);
        CHECK(r.kind == Kind::Member);
        CHECK(r.choir == expectChoir[v]);
        CHECK(r.note == expectNote[v]);
    }
    // Maj7 with choir 2 off: voices 4 and 5 are in no chord.
    for (int v = 4; v < 6; ++v) {
        const auto r = role(v, TuningMode::Choir, ChoirChord::Maj7, ChoirChord::Major, true, false);
        CHECK(r.kind == Kind::Free);
        CHECK(r.choir == -1);
    }
}

TEST_CASE("A switched-off chord takes no voices, so the other chord fills from voice 1", "[chordrole]")
{
    const auto first = role(0, TuningMode::Choir, ChoirChord::Major, ChoirChord::Minor, false, true);
    CHECK(first.kind == Kind::Member);
    CHECK(first.choir == 1);
    CHECK(first.note == 0);
    CHECK(role(3, TuningMode::Choir, ChoirChord::Major, ChoirChord::Minor, false, true).kind == Kind::Free);
    for (int v = 0; v < 6; ++v) CHECK(role(v, TuningMode::Choir, ChoirChord::Major, ChoirChord::Major, false, false).kind == Kind::Free);
}

TEST_CASE("Chord Tone voices follow a chosen note of a chord", "[chordrole]")
{
    const auto r = role(5, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Maj7, true, true, 1, 3);
    CHECK(r.kind == Kind::FollowsNote);
    CHECK(r.choir == 1);
    CHECK(r.note == 3);
    CHECK_FALSE(r.chordIsOff);
    // The voice's own position is irrelevant for Chord Tone.
    CHECK(role(0, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Maj7, true, true, 1, 3).note == 3);
}

TEST_CASE("A Chord Tone note past the chord size shows the effective root note", "[chordrole]")
{
    const auto r = role(0, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Major, true, true, 0, 3);
    CHECK(r.kind == Kind::FollowsNote);
    CHECK(r.note == 0);
    CHECK(role(0, TuningMode::ChordTone, ChoirChord::Maj7, ChoirChord::Major, true, true, 0, 3).note == 3);
    CHECK(role(0, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Major, true, true, 0, 2).note == 2);
}

TEST_CASE("A Chord Tone voice keeps following a chord that is switched off", "[chordrole]")
{
    const auto r = role(2, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Major, false, true, 0, 1);
    CHECK(r.kind == Kind::FollowsNote);
    CHECK(r.choir == 0);
    CHECK(r.note == 1);
    CHECK(r.chordIsOff);
    CHECK_FALSE(role(2, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Major, false, true, 1, 1).chordIsOff);
    CHECK(role(2, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Major, true, false, 1, 1).chordIsOff);
}

TEST_CASE("Other tuning modes are Free", "[chordrole]")
{
    for (const auto mode : {TuningMode::Free, TuningMode::EqualTempered, TuningMode::Just, TuningMode::Degree}) {
        for (int v = 0; v < 6; ++v) {
            const auto r = role(v, mode);
            CHECK(r.kind == Kind::Free);
            CHECK(r.choir == -1);
            CHECK(r.note == 0);
            CHECK_FALSE(r.chordIsOff);
        }
    }
}

TEST_CASE("Out-of-range inputs are sanitised", "[chordrole]")
{
    // Out-of-range voices are in no chord.
    CHECK(role(-1, TuningMode::Choir).kind == Kind::Free);
    CHECK(role(6, TuningMode::Choir).kind == Kind::Free);
    // An out-of-range tone choir counts as choir 1; a negative note as the root.
    const auto a = role(0, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Maj7, true, true, 7, 3);
    CHECK(a.choir == 0);
    CHECK(a.note == 0); // Major has no note 4 -> root
    const auto b = role(0, TuningMode::ChordTone, ChoirChord::Major, ChoirChord::Major, true, true, -3, -2);
    CHECK(b.choir == 0);
    CHECK(b.note == 0);
    // An out-of-range chord counts as Major (3 notes).
    const auto c = role(0, TuningMode::ChordTone, static_cast<ChoirChord>(99), ChoirChord::Major, true, true, 0, 3);
    CHECK(c.note == 0);
    CHECK(role(3, TuningMode::Choir, static_cast<ChoirChord>(-1), ChoirChord::Major).choir == 1);
    // An out-of-range tuning mode is Free.
    CHECK(role(0, static_cast<TuningMode>(42)).kind == Kind::Free);
}
