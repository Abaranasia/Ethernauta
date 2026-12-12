#include <ethernauta/TuningEngine.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace et = ethernauta;
using Catch::Approx;
using et::ChoirChord;
using et::TuningMode;
using et::VoiceTuning;

namespace {

constexpr double kFollow = static_cast<double>(et::kChordRootFollow);
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kFreeHz = 123.0;

template <typename T>
T clampTo(T v, T lo, T hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// The per-mode formulas exactly as TuningEngine::targetHz wrote them before the structuralTargetHz
// extraction (same clamps, same operand order). The tests compare with exact ==.
double oldDegree(double rootHz, int degree, int octave)
{
    const int o = clampTo(octave, et::kMinOctaveOffset, et::kMaxOctaveOffset);
    const auto& d = et::kJustTable[clampTo(degree, 0, et::kNumJustDegrees - 1)];
    return rootHz * d.ratio() * std::exp2(static_cast<double>(o));
}

double oldChoir(double rootHz, const VoiceTuning& t, std::size_t chord, int member)
{
    const int o = clampTo(t.octave, et::kMinOctaveOffset, et::kMaxOctaveOffset);
    return et::resolveChordRootHz(t.chordRootNote[chord], rootHz) * et::choirRatio(t.choirChords[chord], member)
           * std::exp2(static_cast<double>(o));
}

double oldChordTone(double rootHz, const VoiceTuning& t)
{
    const int o = clampTo(t.octave, et::kMinOctaveOffset, et::kMaxOctaveOffset);
    const std::size_t choir = t.toneChoir == 1 ? 1u : 0u;
    return et::resolveChordRootHz(t.chordRootNote[choir], rootHz) * et::chordToneRatio(t.choirChords[choir], t.toneNote)
           * std::exp2(static_cast<double>(o));
}

const double kChordRoots[4] = {kFollow, 52.0, 200.0, kNaN};
const int kOctaves[4] = {-9, -1, 0, 3};

} // namespace

// ---- CHARACTERIZATION (written before the targetHz refactor; they pass on the unchanged code) ----------

TEST_CASE("targetHz Degree equals the old formula bit for bit (characterization)", "[voicetarget]")
{
    for (const double rootNote : {45.0, 61.3}) {
        et::TuningEngine e;
        e.setRoot(rootNote);
        for (int degree = -1; degree <= 40; ++degree) {
            for (int octave = -9; octave <= 9; ++octave) {
                VoiceTuning t;
                t.mode = TuningMode::Degree;
                t.degree = degree;
                t.octave = octave;
                REQUIRE(e.targetHz(2, t, kFreeHz) == oldDegree(e.rootHz(), degree, octave));
            }
        }
    }
}

TEST_CASE("targetHz Degree outside the voice range returns the free pitch (characterization)", "[voicetarget]")
{
    et::TuningEngine e;
    VoiceTuning t;
    t.mode = TuningMode::Degree;
    t.degree = 10;
    CHECK(e.targetHz(-1, t, kFreeHz) == kFreeHz);
    CHECK(e.targetHz(et::TuningEngine::kMaxVoices, t, kFreeHz) == kFreeHz);
}

TEST_CASE("targetHz In chord equals the old formula bit for bit, leftovers play the free pitch (characterization)",
          "[voicetarget]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    int slotsSeen = 0;
    int leftoversSeen = 0;
    for (int c1 = 0; c1 < et::kNumChoirChords; ++c1) {
        for (const bool on1 : {false, true}) {
            for (const bool on2 : {false, true}) {
                for (int voice = 0; voice < 8; ++voice) {
                    for (const double cr0 : kChordRoots) {
                        for (const double cr1 : kChordRoots) {
                            for (const int octave : kOctaves) {
                                VoiceTuning t;
                                t.mode = TuningMode::Choir;
                                t.choirChords[0] = static_cast<ChoirChord>(c1);
                                t.choirChords[1] = static_cast<ChoirChord>((c1 + 3) % et::kNumChoirChords);
                                t.choirOn[0] = on1;
                                t.choirOn[1] = on2;
                                t.chordRootNote[0] = cr0;
                                t.chordRootNote[1] = cr1;
                                t.octave = octave;
                                const auto slot = et::resolveChoirSlot(t.choirChords[0], t.choirChords[1], voice, on1, on2);
                                const double expected =
                                    slot.inChoir() ? oldChoir(e.rootHz(), t, static_cast<std::size_t>(slot.choir), slot.member)
                                                   : kFreeHz;
                                REQUIRE(e.targetHz(voice, t, kFreeHz) == expected);
                                if (slot.inChoir()) ++slotsSeen; else ++leftoversSeen;
                            }
                        }
                    }
                }
            }
        }
    }
    CHECK(slotsSeen > 0);
    CHECK(leftoversSeen > 0);
}

TEST_CASE("targetHz Chord Tone equals the old formula bit for bit (characterization)", "[voicetarget]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    for (int chord = 0; chord < et::kNumChoirChords; ++chord) {
        for (const int toneChoir : {-1, 0, 1, 7}) {
            for (const int toneNote : {-1, 0, 1, 2, 3, 4, 9}) {
                for (const bool on : {false, true}) {
                    for (const double cr0 : kChordRoots) {
                        for (const double cr1 : kChordRoots) {
                            for (const int octave : kOctaves) {
                                VoiceTuning t;
                                t.mode = TuningMode::ChordTone;
                                t.choirChords[0] = static_cast<ChoirChord>(chord);
                                t.choirChords[1] = static_cast<ChoirChord>((chord + 5) % et::kNumChoirChords);
                                t.choirOn[0] = on;
                                t.choirOn[1] = on;
                                t.toneChoir = toneChoir;
                                t.toneNote = toneNote;
                                t.chordRootNote[0] = cr0;
                                t.chordRootNote[1] = cr1;
                                t.octave = octave;
                                REQUIRE(e.targetHz(3, t, kFreeHz) == oldChordTone(e.rootHz(), t));
                            }
                        }
                    }
                }
            }
        }
    }
}

namespace {

struct Interrupter {
    const char* name;
    VoiceTuning tuning;
};

std::vector<Interrupter> interrupters()
{
    std::vector<Interrupter> list;
    VoiceTuning degree;
    degree.mode = TuningMode::Degree;
    degree.degree = 10;
    list.push_back({"Degree", degree});

    VoiceTuning slot;
    slot.mode = TuningMode::Choir; // voice 0 is in chord 1 (on by default)
    list.push_back({"Choir slot", slot});

    VoiceTuning tone;
    tone.mode = TuningMode::ChordTone;
    tone.toneNote = 2;
    list.push_back({"Chord Tone", tone});

    VoiceTuning leftover;
    leftover.mode = TuningMode::Choir;
    leftover.choirOn[0] = false;
    leftover.choirOn[1] = false; // in no chord: plays like Free
    list.push_back({"leftover Choir (Free)", leftover});

    VoiceTuning free;
    free.mode = TuningMode::Free;
    list.push_back({"Free", free});
    return list;
}

VoiceTuning snapTuning(TuningMode mode)
{
    VoiceTuning t;
    t.mode = mode;
    t.snapHysteresisCents = 50.0; // wide, so a held key is visibly held at the probe pitch
    return t;
}

// Cents above the root where the voice first sits (key 0) and where it is probed afterwards. The probe is
// nearest to key 1 but inside the hysteresis, so a held key keeps key 0 and a dropped key picks key 1.
double holdCents() { return 40.0; }
double probeCents(TuningMode mode) { return mode == TuningMode::Just ? 60.0 : 51.0; }
double keyZeroHz(const et::TuningEngine& e) { return e.rootHz(); }
double keyOneHz(TuningMode mode, const et::TuningEngine& e)
{
    return mode == TuningMode::Just ? e.rootHz() * (16.0 / 15.0) : e.rootHz() * std::exp2(1.0 / 12.0);
}

} // namespace

TEST_CASE("The snap memory survives only while the voice stays in its snapping mode (characterization)", "[voicetarget]")
{
    for (const TuningMode source : {TuningMode::Just, TuningMode::EqualTempered}) {
        const double hold = et::centsToRatio(holdCents());
        const double probe = et::centsToRatio(probeCents(source));
        SECTION(source == TuningMode::Just ? "Just control: a held key stays held" : "12-TET control: a held key stays held")
        {
            et::TuningEngine e;
            e.setRoot(45.0);
            const VoiceTuning t = snapTuning(source);
            (void)e.targetHz(0, t, e.rootHz() * hold);
            CHECK(e.targetHz(0, t, e.rootHz() * probe) == Approx(keyZeroHz(e)).epsilon(1e-12));
        }
        SECTION(source == TuningMode::Just ? "Just: another voice's modes leave the memory alone"
                                           : "12-TET: another voice's modes leave the memory alone")
        {
            et::TuningEngine e;
            e.setRoot(45.0);
            const VoiceTuning t = snapTuning(source);
            (void)e.targetHz(0, t, e.rootHz() * hold);
            for (const auto& i : interrupters()) (void)e.targetHz(1, i.tuning, kFreeHz);
            CHECK(e.targetHz(0, t, e.rootHz() * probe) == Approx(keyZeroHz(e)).epsilon(1e-12));
        }
        for (const auto& i : interrupters()) {
            SECTION(std::string(source == TuningMode::Just ? "Just" : "12-TET") + " -> " + i.name + " -> back drops the key")
            {
                et::TuningEngine e;
                e.setRoot(45.0);
                const VoiceTuning t = snapTuning(source);
                (void)e.targetHz(0, t, e.rootHz() * hold);
                (void)e.targetHz(0, i.tuning, kFreeHz);
                CHECK(e.targetHz(0, t, e.rootHz() * probe) == Approx(keyOneHz(source, e)).epsilon(1e-12));
            }
        }
        SECTION(source == TuningMode::Just ? "Just -> 12-TET -> Just drops the key" : "12-TET -> Just -> 12-TET drops the key")
        {
            et::TuningEngine e;
            e.setRoot(45.0);
            const VoiceTuning t = snapTuning(source);
            const VoiceTuning other = snapTuning(source == TuningMode::Just ? TuningMode::EqualTempered : TuningMode::Just);
            (void)e.targetHz(0, t, e.rootHz() * hold);
            (void)e.targetHz(0, other, e.rootHz() * hold);
            CHECK(e.targetHz(0, t, e.rootHz() * probe) == Approx(keyOneHz(source, e)).epsilon(1e-12));
        }
    }
}

// ---- RED-first tests for the new core functions ------------------------------------------------------------

TEST_CASE("hzToMidiNote inverts midiNoteToHz and pitchToHz", "[voicetarget]")
{
    CHECK(et::hzToMidiNote(440.0) == 69.0);
    CHECK(et::hzToMidiNote(880.0) == Approx(81.0).margin(1e-9));
    CHECK(et::hzToMidiNote(220.0) == Approx(57.0).margin(1e-9));
    for (const double note : {12.0, 33.5, 45.0, 61.0, 69.0, 96.0}) {
        CHECK(et::hzToMidiNote(et::midiNoteToHz(note)) == Approx(note).margin(1e-9));
        CHECK(et::hzToMidiNote(et::pitchToHz(static_cast<float>(note), 0.0f)) == Approx(note).margin(1e-6));
    }
}

TEST_CASE("hzToMidiNote is finite for any input", "[voicetarget]")
{
    const double inf = std::numeric_limits<double>::infinity();
    CHECK(et::hzToMidiNote(0.0) == 0.0);
    CHECK(et::hzToMidiNote(-5.0) == 0.0);
    CHECK(et::hzToMidiNote(-inf) == 0.0);
    CHECK(et::hzToMidiNote(kNaN) == 0.0);
    CHECK(std::isfinite(et::hzToMidiNote(inf)));
    CHECK(et::hzToMidiNote(inf) >= et::hzToMidiNote(1.0e300));
    CHECK(et::hzToMidiNote(inf) > 1000.0); // a finite upper bound, not 0
    const double tiny = std::numeric_limits<double>::denorm_min();
    CHECK(std::isfinite(et::hzToMidiNote(tiny)));
    CHECK(et::hzToMidiNote(tiny) < -10000.0); // monotone: far below the lowest note
}

TEST_CASE("rootNoteToHz equals what setRoot stores", "[voicetarget]")
{
    const double inf = std::numeric_limits<double>::infinity();
    for (const double note : {kNaN, inf, -inf, -5.0, 200.0, 45.0, 45.5, 0.0, 127.0}) {
        for (const double cents : {0.0, 37.0, -100.0, 250.0, kNaN}) {
            et::TuningEngine e;
            e.setRoot(note, cents);
            CHECK(et::TuningEngine::rootNoteToHz(note, cents) == e.rootHz());
        }
        et::TuningEngine e;
        e.setRoot(note);
        CHECK(et::TuningEngine::rootNoteToHz(note) == e.rootHz()); // default cents = 0
    }
    CHECK(et::TuningEngine::rootNoteToHz(45.0) == 110.0); // A2
}

TEST_CASE("structuralTargetHz Degree matches the formula, clamping degree and octave", "[voicetarget]")
{
    for (const double root : {110.0, 97.3}) {
        for (int degree = -1; degree <= 40; ++degree) {
            for (int octave = -9; octave <= 9; ++octave) {
                VoiceTuning t;
                t.mode = TuningMode::Degree;
                t.degree = degree;
                t.octave = octave;
                REQUIRE(et::structuralTargetHz(2, t, root) == oldDegree(root, degree, octave));
            }
        }
    }
    VoiceTuning fifth;
    fifth.mode = TuningMode::Degree;
    fifth.degree = 10; // 3/2
    CHECK(et::structuralTargetHz(0, fifth, 110.0) == 165.0); // spec: root A2, fifth, octave 0
    fifth.octave = 9;                                        // clamps to +3
    CHECK(et::structuralTargetHz(0, fifth, 110.0) == 165.0 * 8.0);
    fifth.octave = -9;                                       // clamps to -3
    CHECK(et::structuralTargetHz(0, fifth, 110.0) == 165.0 / 8.0);
    fifth.degree = 40;                                       // clamps to the last degree (partial 16)
    fifth.octave = 0;
    CHECK(et::structuralTargetHz(0, fifth, 110.0) == 110.0 * 16.0);
    fifth.degree = -1;                                       // clamps to the unison
    CHECK(et::structuralTargetHz(0, fifth, 110.0) == 110.0);
}

TEST_CASE("structuralTargetHz In chord matches the formula for slots and is 0 for leftovers", "[voicetarget]")
{
    const double root = 110.0;
    int slots = 0;
    int leftovers = 0;
    for (int c1 = 0; c1 < et::kNumChoirChords; ++c1) {
        for (const bool on1 : {false, true}) {
            for (const bool on2 : {false, true}) {
                for (int voice = 0; voice < 8; ++voice) {
                    for (const double cr0 : kChordRoots) {
                        for (const double cr1 : kChordRoots) {
                            for (const int octave : kOctaves) {
                                VoiceTuning t;
                                t.mode = TuningMode::Choir;
                                t.choirChords[0] = static_cast<ChoirChord>(c1);
                                t.choirChords[1] = static_cast<ChoirChord>((c1 + 3) % et::kNumChoirChords);
                                t.choirOn[0] = on1;
                                t.choirOn[1] = on2;
                                t.chordRootNote[0] = cr0;
                                t.chordRootNote[1] = cr1;
                                t.octave = octave;
                                const auto slot = et::resolveChoirSlot(t.choirChords[0], t.choirChords[1], voice, on1, on2);
                                const double expected =
                                    slot.inChoir() ? oldChoir(root, t, static_cast<std::size_t>(slot.choir), slot.member) : 0.0;
                                REQUIRE(et::structuralTargetHz(voice, t, root) == expected);
                                if (slot.inChoir()) ++slots; else ++leftovers;
                            }
                        }
                    }
                }
            }
        }
    }
    CHECK(slots > 0);
    CHECK(leftovers > 0);
}

TEST_CASE("structuralTargetHz In chord uses Follow or an absolute chord root", "[voicetarget]")
{
    VoiceTuning t;
    t.mode = TuningMode::Choir; // voice 1 is member 1 (major third) of chord 1; voice 4 is member 1 of chord 2
    CHECK(et::structuralTargetHz(1, t, 110.0) == 110.0 * 1.25);
    CHECK(et::structuralTargetHz(4, t, 110.0) == 110.0 * 1.25);
    t.chordRootNote[1] = 52.0; // E3 for chord 2 only
    CHECK(et::structuralTargetHz(1, t, 110.0) == 110.0 * 1.25);
    CHECK(et::structuralTargetHz(4, t, 110.0) == et::pitchToHz(52.0f, 0.0f) * 1.25);
}

TEST_CASE("structuralTargetHz Chord Tone follows the chord, on or off", "[voicetarget]")
{
    const double root = 110.0;
    VoiceTuning t;
    t.mode = TuningMode::ChordTone;
    t.choirChords[1] = ChoirChord::Minor;
    t.toneChoir = 1;
    t.toneNote = 1;
    t.choirOn[1] = false; // a switched-off chord keeps being followed
    CHECK(et::structuralTargetHz(0, t, root) == root * (6.0 / 5.0));
    t.choirOn[1] = true;
    CHECK(et::structuralTargetHz(0, t, root) == root * (6.0 / 5.0));
    t.octave = 2;
    CHECK(et::structuralTargetHz(0, t, root) == root * (6.0 / 5.0) * 4.0);
    t.octave = 9; // clamps to +3
    CHECK(et::structuralTargetHz(0, t, root) == root * (6.0 / 5.0) * 8.0);
}

TEST_CASE("structuralTargetHz Chord Tone note 4 of a triad is the chord root", "[voicetarget]")
{
    VoiceTuning t;
    t.mode = TuningMode::ChordTone;
    t.toneNote = 3; // note 4 (zero based): past a triad's size, resolves to the root
    CHECK(et::structuralTargetHz(0, t, 110.0) == 110.0);
    t.octave = 1;
    CHECK(et::structuralTargetHz(0, t, 110.0) == 220.0);
    t.choirChords[0] = ChoirChord::Maj7; // a seventh chord does have a fourth note
    t.octave = 0;
    CHECK(et::structuralTargetHz(0, t, 110.0) == 110.0 * (15.0 / 8.0));
    t.chordRootNote[0] = 52.0;
    CHECK(et::structuralTargetHz(0, t, 110.0) == et::pitchToHz(52.0f, 0.0f) * (15.0 / 8.0));
}

TEST_CASE("structuralTargetHz Chord Tone equals the formula over the whole grid", "[voicetarget]")
{
    const double root = 110.0;
    for (int chord = 0; chord < et::kNumChoirChords; ++chord) {
        for (const int toneChoir : {-1, 0, 1, 7}) {
            for (const int toneNote : {-1, 0, 1, 2, 3, 4, 9}) {
                for (const double cr0 : kChordRoots) {
                    for (const double cr1 : kChordRoots) {
                        for (const int octave : kOctaves) {
                            VoiceTuning t;
                            t.mode = TuningMode::ChordTone;
                            t.choirChords[0] = static_cast<ChoirChord>(chord);
                            t.choirChords[1] = static_cast<ChoirChord>((chord + 5) % et::kNumChoirChords);
                            t.toneChoir = toneChoir;
                            t.toneNote = toneNote;
                            t.chordRootNote[0] = cr0;
                            t.chordRootNote[1] = cr1;
                            t.octave = octave;
                            REQUIRE(et::structuralTargetHz(3, t, root) == oldChordTone(root, t));
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("structuralTargetHz returns 0 when there is no structural target", "[voicetarget]")
{
    VoiceTuning t;
    t.degree = 10;
    t.toneNote = 2;
    for (const TuningMode mode : {TuningMode::Free, TuningMode::EqualTempered, TuningMode::Just, static_cast<TuningMode>(99)}) {
        t.mode = mode;
        CHECK(et::structuralTargetHz(0, t, 110.0) == 0.0);
    }
    // In chord in no slot: both chords off, or a voice past the last chord member.
    t.mode = TuningMode::Choir;
    t.choirOn[0] = false;
    t.choirOn[1] = false;
    CHECK(et::structuralTargetHz(0, t, 110.0) == 0.0);
    t.choirOn[0] = true;
    t.choirOn[1] = true;
    CHECK(et::structuralTargetHz(0, t, 110.0) > 0.0); // companion: the same voice is in a slot when the chords are on
    CHECK(et::structuralTargetHz(6, t, 110.0) == 0.0);
    // A voice outside the engine's range has no target in any structural mode.
    for (const TuningMode mode : {TuningMode::Degree, TuningMode::Choir, TuningMode::ChordTone}) {
        t.mode = mode;
        CHECK(et::structuralTargetHz(-1, t, 110.0) == 0.0);
        CHECK(et::structuralTargetHz(et::TuningEngine::kMaxVoices, t, 110.0) == 0.0);
        CHECK(et::structuralTargetHz(0, t, 110.0) > 0.0);
    }
}
