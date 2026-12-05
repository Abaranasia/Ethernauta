#include <ethernauta/Choir.h>
#include <ethernauta/Tuning.h>
#include <ethernauta/TuningEngine.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>

namespace et = ethernauta;
using Catch::Approx;

namespace {

// The chord table, written out literally (num/den) so it does not depend on the code under test.
struct Lit {
    int num, den;
};
constexpr int kNumChords = 10;
constexpr int kExpectedSize[kNumChords] = {3, 3, 3, 3, 3, 3, 4, 4, 4, 4};
constexpr Lit kExpected[kNumChords][4] = {
    {{1, 1}, {5, 4}, {3, 2}, {1, 1}},   // Major
    {{1, 1}, {6, 5}, {3, 2}, {1, 1}},   // Minor
    {{1, 1}, {7, 6}, {3, 2}, {1, 1}},   // Septimal minor
    {{1, 1}, {9, 7}, {3, 2}, {1, 1}},   // Supermajor
    {{1, 1}, {9, 8}, {3, 2}, {1, 1}},   // Sus2
    {{1, 1}, {4, 3}, {3, 2}, {1, 1}},   // Sus4
    {{1, 1}, {5, 4}, {3, 2}, {15, 8}},  // Maj7
    {{1, 1}, {6, 5}, {3, 2}, {9, 5}},   // Min7
    {{1, 1}, {5, 4}, {3, 2}, {7, 4}},   // Dom7 (harmonic seventh)
    {{1, 1}, {5, 4}, {3, 2}, {9, 4}},   // Add9
};

constexpr et::ChoirChord kChords[kNumChords] = {
    et::ChoirChord::Major, et::ChoirChord::Minor, et::ChoirChord::SeptimalMinor, et::ChoirChord::Supermajor,
    et::ChoirChord::Sus2,  et::ChoirChord::Sus4,  et::ChoirChord::Maj7,          et::ChoirChord::Min7,
    et::ChoirChord::Dom7,  et::ChoirChord::Add9};

constexpr et::ChoirChord kMajor = et::ChoirChord::Major;

double expectedRatio(int chord, int member)
{
    return static_cast<double>(kExpected[chord][member].num) / static_cast<double>(kExpected[chord][member].den);
}

et::VoiceTuning choir(et::ChoirChord chord, int octave = 0)
{
    et::VoiceTuning t;
    t.mode = et::TuningMode::Choir;
    t.choirChords[0] = chord;
    t.choirChords[1] = chord;
    t.octave = octave;
    return t;
}

} // namespace

TEST_CASE("Choir: frozen enum values and counts", "[choir]")
{
    STATIC_REQUIRE(et::kMaxChoirSize == 4);
    STATIC_REQUIRE(et::kChoirVoices == 6);
    STATIC_REQUIRE(et::kNumChoirChords == 10);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Major) == 0);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Minor) == 1);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::SeptimalMinor) == 2);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Supermajor) == 3);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Sus2) == 4);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Sus4) == 5);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Maj7) == 6);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Min7) == 7);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Dom7) == 8);
    STATIC_REQUIRE(static_cast<int>(et::ChoirChord::Add9) == 9);
    // Choir is appended after the existing modes; their values never change.
    STATIC_REQUIRE(static_cast<int>(et::TuningMode::Free) == 0);
    STATIC_REQUIRE(static_cast<int>(et::TuningMode::EqualTempered) == 1);
    STATIC_REQUIRE(static_cast<int>(et::TuningMode::Just) == 2);
    STATIC_REQUIRE(static_cast<int>(et::TuningMode::Degree) == 3);
    STATIC_REQUIRE(static_cast<int>(et::TuningMode::Choir) == 4);
    STATIC_REQUIRE(et::kNumTuningModes == 5);
}

TEST_CASE("Choir: exact ratios per chord and member", "[choir]")
{
    for (int c = 0; c < kNumChords; ++c)
        for (int m = 0; m < kExpectedSize[c]; ++m) {
            INFO("chord " << c << " member " << m);
            CHECK(et::choirRatio(kChords[c], m) == expectedRatio(c, m)); // exact: same num/den division
        }
}

TEST_CASE("Choir: chord sizes (existing chords stay triads, the new sevenths and add9 have four notes)", "[choir]")
{
    for (int c = 0; c < kNumChords; ++c) {
        INFO("chord " << c);
        CHECK(et::choirSize(kChords[c]) == kExpectedSize[c]);
    }
    STATIC_REQUIRE(et::choirSize(et::ChoirChord::Major) == 3);
    STATIC_REQUIRE(et::choirSize(et::ChoirChord::Dom7) == 4);
    // Out-of-range chord counts as Major (3 notes).
    CHECK(et::choirSize(static_cast<et::ChoirChord>(99)) == 3);
    CHECK(et::choirSize(static_cast<et::ChoirChord>(-1)) == 3);
    CHECK(et::choirSize(static_cast<et::ChoirChord>(std::numeric_limits<int>::min())) == 3);
}

TEST_CASE("Choir: the seventh of Dom7 is the harmonic seventh and Maj7 is the just major seventh", "[choir]")
{
    CHECK(et::choirCents(et::ChoirChord::Dom7, 3) == Approx(968.8259064691).margin(1e-6));
    CHECK(et::choirCents(et::ChoirChord::Maj7, 3) == Approx(1088.2687).margin(1e-3));
    CHECK(et::choirCents(et::ChoirChord::Sus4, 1) == Approx(498.0449991347).margin(1e-6));
}

TEST_CASE("Choir: cents match 1200*log2(ratio)", "[choir]")
{
    for (int c = 0; c < kNumChords; ++c)
        for (int m = 0; m < kExpectedSize[c]; ++m) {
            INFO("chord " << c << " member " << m);
            const double want = 1200.0 * std::log2(expectedRatio(c, m));
            CHECK(et::choirCents(kChords[c], m) == Approx(want).margin(1e-9));
        }
    CHECK(et::choirCents(et::ChoirChord::Major, 1) == Approx(386.313713865).margin(1e-6));
    CHECK(et::choirCents(et::ChoirChord::Major, 0) == 0.0);
}

TEST_CASE("Choir: out-of-range chord or member falls back to a safe value", "[choir]")
{
    // Out-of-range chord -> Major; out-of-range member -> the root (1/1).
    const auto badChord = static_cast<et::ChoirChord>(99);
    const auto negChord = static_cast<et::ChoirChord>(-1);
    for (int m = 0; m < 3; ++m) {
        CHECK(et::choirRatio(badChord, m) == expectedRatio(0, m));
        CHECK(et::choirRatio(negChord, m) == expectedRatio(0, m));
    }
    for (const int badMember : {-1, 4, 99, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()})
        for (int c = 0; c < kNumChords; ++c) {
            INFO("member " << badMember);
            CHECK(et::choirRatio(kChords[c], badMember) == 1.0);
            CHECK(et::choirCents(kChords[c], badMember) == 0.0);
        }
    // Member 3 does not exist in a triad: the root (1/1), not a stale table cell.
    for (int c = 0; c < 6; ++c) CHECK(et::choirRatio(kChords[c], 3) == 1.0);
    CHECK(std::isfinite(et::choirCents(badChord, 7)));
}

TEST_CASE("Choir mode: two triads map voices to members 0,1,2,0,1,2", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const double root = e.rootHz();
    const int member[6] = {0, 1, 2, 0, 1, 2};
    for (int v = 0; v < 6; ++v) {
        INFO("voice " << v);
        CHECK(e.targetHz(v, choir(et::ChoirChord::Major), 12345.0)
              == Approx(root * expectedRatio(0, member[v])).epsilon(1e-12));
    }
}

TEST_CASE("Choir mode: every chord at several roots and octaves", "[choir][engine]")
{
    et::TuningEngine e;
    for (const double note : {24.0, 45.0, 52.0, 60.0, 81.0}) {
        e.setRoot(note);
        const double root = 440.0 * std::exp2((note - 69.0) / 12.0);
        for (int c = 0; c < kNumChords; ++c)
            for (int oct = -3; oct <= 3; ++oct)
                // Both choirs use the same chord here, so choir 2 starts at voice kExpectedSize[c].
                for (int v = 0; v < 2 * kExpectedSize[c] && v < et::kChoirVoices; ++v) {
                    INFO("root " << note << " chord " << c << " octave " << oct << " voice " << v);
                    const int member = v % kExpectedSize[c];
                    const double want = root * expectedRatio(c, member) * std::exp2(static_cast<double>(oct));
                    CHECK(e.targetHz(v, choir(kChords[c], oct), 777.0) == Approx(want).epsilon(1e-12));
                }
    }
}

TEST_CASE("Choir mode: octave is clamped like the other modes", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const double root = e.rootHz();
    CHECK(e.targetHz(0, choir(et::ChoirChord::Major, 99), 100.0) == Approx(root * 8.0).epsilon(1e-12));
    CHECK(e.targetHz(0, choir(et::ChoirChord::Major, -99), 100.0) == Approx(root / 8.0).epsilon(1e-12));
}

TEST_CASE("Choir mode ignores the voice's own pitch", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const double a = e.targetHz(1, choir(et::ChoirChord::Minor), 55.0);
    const double b = e.targetHz(1, choir(et::ChoirChord::Minor), 3000.0);
    const double c = e.targetHz(1, choir(et::ChoirChord::Minor), std::numeric_limits<double>::quiet_NaN());
    CHECK(a == b);
    CHECK(a == c);
    CHECK(a == Approx(e.rootHz() * 6.0 / 5.0).epsilon(1e-12));
}

TEST_CASE("Choir mode: a root change retunes the whole choir", "[choir][engine]")
{
    et::TuningEngine e;
    for (const double note : {45.0, 50.0, 40.0}) {
        e.setRoot(note);
        for (int v = 0; v < 3; ++v)
            CHECK(e.targetHz(v, choir(et::ChoirChord::Supermajor), 200.0)
                  == Approx(e.rootHz() * expectedRatio(3, v)).epsilon(1e-12));
    }
}

TEST_CASE("Choir mode: members form the right intervals against the shared root", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(57.0);
    for (int c = 0; c < 6; ++c) { // the triads
        const double r = e.targetHz(0, choir(kChords[c]), 1.0);
        const double third = e.targetHz(1, choir(kChords[c]), 1.0);
        const double fifth = e.targetHz(2, choir(kChords[c]), 1.0);
        INFO("chord " << c);
        CHECK(r == Approx(e.rootHz()).epsilon(1e-12));
        CHECK(third / r == Approx(static_cast<double>(kExpected[c][1].num) / kExpected[c][1].den).epsilon(1e-12));
        CHECK(fifth / r == Approx(1.5).epsilon(1e-12));
        // Third-to-fifth interval follows from the same root, with no accumulated drift.
        CHECK(fifth / third
              == Approx(1.5 / (static_cast<double>(kExpected[c][1].num) / kExpected[c][1].den)).epsilon(1e-12));
    }
    // Spot check of the literal intervals from the design.
    CHECK(e.targetHz(1, choir(et::ChoirChord::Major), 1.0) / e.rootHz() == Approx(1.25).epsilon(1e-12));
    CHECK(e.targetHz(1, choir(et::ChoirChord::Minor), 1.0) / e.rootHz() == Approx(1.2).epsilon(1e-12));
}

TEST_CASE("Choir mode: out-of-range voice, chord and member are safe", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const auto t = choir(et::ChoirChord::Major);
    CHECK(e.targetHz(-1, t, 321.0) == 321.0);
    CHECK(e.targetHz(et::TuningEngine::kMaxVoices, t, 321.0) == 321.0);
    CHECK(e.targetHz(-1, t, -5.0) > 0.0);

    auto bad = choir(static_cast<et::ChoirChord>(99));
    CHECK(e.targetHz(1, bad, 1.0) == Approx(e.rootHz() * 1.25).epsilon(1e-12));
    bad = choir(static_cast<et::ChoirChord>(-7));
    CHECK(e.targetHz(2, bad, 1.0) == Approx(e.rootHz() * 1.5).epsilon(1e-12));

    // Every voice slot up to kMaxVoices stays finite and positive. Two Major triads fill voices 0-5; a
    // Choir-tuned voice outside both chords falls back to its own (free) pitch.
    for (int v = 0; v < et::TuningEngine::kMaxVoices; ++v) {
        const double hz = e.targetHz(v, t, 100.0);
        CHECK(std::isfinite(hz));
        CHECK(hz > 0.0);
        if (v < 6)
            CHECK(hz == Approx(e.rootHz() * expectedRatio(0, v % 3)).epsilon(1e-12));
        else
            CHECK(hz == 100.0);
    }
}

TEST_CASE("Choir mode does not disturb the other modes", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const double root = e.rootHz();

    et::VoiceTuning degree;
    degree.mode = et::TuningMode::Degree;
    degree.degree = 10; // 3/2
    degree.choirChords[0] = et::ChoirChord::Supermajor; // must be ignored outside Choir mode
    CHECK(e.targetHz(1, degree, 999.0) == Approx(root * 1.5).epsilon(1e-12));

    et::VoiceTuning freeT;
    CHECK(e.targetHz(0, freeT, 432.1) == 432.1);
    (void)e.targetHz(0, choir(et::ChoirChord::Major), 432.1);
    CHECK(e.targetHz(0, freeT, 432.1) == 432.1);
}

TEST_CASE("Choir mode drops the Just snap memory: a stale key is not held across a Choir call", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const double root = e.rootHz();

    // Grid points written from first principles: 10/9 is 1200*log2(10/9) = 182.4037 cents and 9/8 is
    // 1200*log2(9/8) = 203.9100 cents, so their midpoint is 193.1568 cents. Default hysteresis is 3 cents.
    const double mid = 193.1568;
    auto inputHz = [&](double cents) { return root * std::exp2(cents / 1200.0); };

    et::VoiceTuning just;
    just.mode = et::TuningMode::Just;
    just.snapStrength = 1.0;
    just.snapHysteresisCents = 3.0;

    // Seed the voice's Just memory on 10/9 (1 cent below the midpoint, no prior state).
    CHECK(e.targetHz(2, just, inputHz(mid - 1.0)) == Approx(root * 10.0 / 9.0).epsilon(1e-12));
    // A Choir call on the same voice in between (its own pitch is ignored).
    CHECK(e.targetHz(2, choir(et::ChoirChord::Major), 1.0) == Approx(root * 1.5).epsilon(1e-12));
    // 1 cent above the midpoint: 9/8 is only 2 cents closer, inside the 3-cent hysteresis. A stale 10/9
    // key would be kept; a fresh selection (the Choir call reset the memory) picks the nearest, 9/8.
    CHECK(e.targetHz(2, just, inputHz(mid + 1.0)) == Approx(root * 9.0 / 8.0).epsilon(1e-12));

    // Control: without a Choir call in between, the same input is held on 10/9 by hysteresis.
    et::TuningEngine held;
    held.setRoot(45.0);
    (void)held.targetHz(2, just, inputHz(mid - 1.0));
    CHECK(held.targetHz(2, just, inputHz(mid + 1.0)) == Approx(root * 10.0 / 9.0).epsilon(1e-12));
}

// ---- Chords fill voices in order ---------------------------------------------------------------------

namespace {
et::VoiceTuning choirPair(et::ChoirChord c1, et::ChoirChord c2, int octave = 0)
{
    et::VoiceTuning t;
    t.mode = et::TuningMode::Choir;
    t.choirChords[0] = c1;
    t.choirChords[1] = c2;
    t.octave = octave;
    return t;
}
} // namespace

TEST_CASE("Choir resolver: two triads give voices 0-2 and 3-5, identical to voice % 3", "[choir][resolver]")
{
    for (const auto c1 : kChords)
        for (const auto c2 : kChords) {
            if (et::choirSize(c1) != 3 || et::choirSize(c2) != 3) continue;
            for (int v = 0; v < 6; ++v) {
                const auto s = et::resolveChoirSlot(c1, c2, v);
                INFO("voice " << v);
                CHECK(s.choir == v / 3);
                CHECK(s.member == v % 3);
            }
        }
}

TEST_CASE("Choir resolver: 4+2 style layouts fill in order", "[choir][resolver]")
{
    // Maj7 (4) then Major (3): voices 0-3 = choir 1, voices 4-5 = choir 2 members 0-1 (member 2 truncated).
    const int choirOf[6] = {0, 0, 0, 0, 1, 1};
    const int memberOf[6] = {0, 1, 2, 3, 0, 1};
    for (int v = 0; v < 6; ++v) {
        const auto s = et::resolveChoirSlot(et::ChoirChord::Maj7, et::ChoirChord::Major, v);
        INFO("voice " << v);
        CHECK(s.choir == choirOf[v]);
        CHECK(s.member == memberOf[v]);
    }
}

TEST_CASE("Choir resolver: Major+Dom7 and Dom7+Add9 are truncated to the six voices", "[choir][resolver]")
{
    // Major (3) + Dom7 (4) = 7 > 6: choir 2 holds members 0..2 only (its fourth member does not fit).
    const int choirOf[6] = {0, 0, 0, 1, 1, 1};
    const int memberOf[6] = {0, 1, 2, 0, 1, 2};
    for (int v = 0; v < 6; ++v) {
        const auto s = et::resolveChoirSlot(et::ChoirChord::Major, et::ChoirChord::Dom7, v);
        CHECK(s.choir == choirOf[v]);
        CHECK(s.member == memberOf[v]);
    }
    // Dom7 + Add9 = 8 > 6: choir 1 takes 0-3, choir 2 only members 0-1 at voices 4-5.
    CHECK(et::resolveChoirSlot(et::ChoirChord::Dom7, et::ChoirChord::Add9, 3).choir == 0);
    CHECK(et::resolveChoirSlot(et::ChoirChord::Dom7, et::ChoirChord::Add9, 3).member == 3);
    CHECK(et::resolveChoirSlot(et::ChoirChord::Dom7, et::ChoirChord::Add9, 4).choir == 1);
    CHECK(et::resolveChoirSlot(et::ChoirChord::Dom7, et::ChoirChord::Add9, 4).member == 0);
    CHECK(et::resolveChoirSlot(et::ChoirChord::Dom7, et::ChoirChord::Add9, 5).choir == 1);
    CHECK(et::resolveChoirSlot(et::ChoirChord::Dom7, et::ChoirChord::Add9, 5).member == 1);
}

TEST_CASE("Choir resolver: voices past both chords are in no choir", "[choir][resolver]")
{
    // Sus2 (3) + Sus2 (3) fills all six voices; nothing is left over and out-of-range voices are none.
    for (const int v : {-1, 6, 7, 99, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()}) {
        const auto s = et::resolveChoirSlot(et::ChoirChord::Sus2, et::ChoirChord::Sus2, v);
        INFO("voice " << v);
        CHECK(s.choir == -1);
        CHECK(s.member == 0);
        CHECK_FALSE(s.inChoir());
    }
    CHECK(et::resolveChoirSlot(et::ChoirChord::Major, et::ChoirChord::Major, 5).inChoir());
    // Out-of-range chords sanitise to Major (3 notes).
    const auto s = et::resolveChoirSlot(static_cast<et::ChoirChord>(99), static_cast<et::ChoirChord>(-3), 4);
    CHECK(s.choir == 1);
    CHECK(s.member == 1);
}

TEST_CASE("Choir resolver is constexpr", "[choir][resolver]")
{
    STATIC_REQUIRE(et::resolveChoirSlot(et::ChoirChord::Maj7, et::ChoirChord::Major, 4).choir == 1);
    STATIC_REQUIRE(et::resolveChoirSlot(et::ChoirChord::Maj7, et::ChoirChord::Major, 3).member == 3);
}

TEST_CASE("Choir mode: a four-note chord fills voices 0-3 and the second chord follows", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const double root = e.rootHz();
    // Dom7 in choir 1 (voices 0-3), Minor in choir 2 (voices 4-5 and the truncated fifth).
    const auto t = choirPair(et::ChoirChord::Dom7, et::ChoirChord::Minor);
    const double want[6] = {root, root * 5.0 / 4.0, root * 3.0 / 2.0, root * 7.0 / 4.0, root, root * 6.0 / 5.0};
    for (int v = 0; v < 6; ++v) {
        INFO("voice " << v);
        CHECK(e.targetHz(v, t, 12345.0) == Approx(want[v]).epsilon(1e-12));
    }
}

TEST_CASE("Choir mode: a Choir voice outside every chord plays its own pitch like Free", "[choir][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    // Two triads: voices 6.. are in no chord. Octave is ignored exactly as in Free mode.
    const auto t = choirPair(et::ChoirChord::Major, et::ChoirChord::Major, 2);
    CHECK(e.targetHz(6, t, 321.5) == 321.5);
    CHECK(e.targetHz(9, t, 55.0) == 55.0);
    CHECK(e.targetHz(6, t, std::numeric_limits<double>::quiet_NaN()) > 0.0);
    // Its snap memory is cleared as for Free: a later Just call starts fresh.
    et::VoiceTuning free_;
    CHECK(e.targetHz(6, free_, 321.5) == 321.5);
}

TEST_CASE("Choir mode: the resolver ignores the per-voice tuning of other voices", "[choir][engine]")
{
    // Positions depend only on the chords, so a Free voice 1 does not shift voice 2 to member 0.
    et::TuningEngine e;
    e.setRoot(45.0);
    et::VoiceTuning freeT;
    CHECK(e.targetHz(1, freeT, 200.0) == 200.0);
    CHECK(e.targetHz(2, choirPair(et::ChoirChord::Major, et::ChoirChord::Major), 1.0)
          == Approx(e.rootHz() * 1.5).epsilon(1e-12));
}

// ---- Chord on/off: an off chord takes zero voices ----------------------------------------------------

TEST_CASE("Choir resolver: both chords on is identical to the default arguments", "[choir][resolver][toggle]")
{
    for (const auto c1 : kChords)
        for (const auto c2 : kChords)
            for (int v = -1; v <= 7; ++v) {
                const auto a = et::resolveChoirSlot(c1, c2, v);
                const auto b = et::resolveChoirSlot(c1, c2, v, true, true);
                CHECK(a.choir == b.choir);
                CHECK(a.member == b.member);
            }
}

TEST_CASE("Choir resolver: an off choir 1 lets choir 2 start at voice 0", "[choir][resolver][toggle]")
{
    // Maj7 off, Dom7 on: Dom7 takes voices 0-3 (members 0-3); voices 4-5 are in no chord.
    for (int v = 0; v < 6; ++v) {
        const auto s = et::resolveChoirSlot(et::ChoirChord::Maj7, et::ChoirChord::Dom7, v, false, true);
        INFO("voice " << v);
        if (v < 4) {
            CHECK(s.choir == 1);
            CHECK(s.member == v);
        } else {
            CHECK_FALSE(s.inChoir());
        }
    }
}

TEST_CASE("Choir resolver: an off choir 2 leaves the voices after choir 1 in no chord", "[choir][resolver][toggle]")
{
    // Dom7 on (voices 0-3), Major off: voices 4 and 5 are leftover.
    for (int v = 0; v < 6; ++v) {
        const auto s = et::resolveChoirSlot(et::ChoirChord::Dom7, et::ChoirChord::Major, v, true, false);
        INFO("voice " << v);
        if (v < 4) {
            CHECK(s.choir == 0);
            CHECK(s.member == v);
        } else {
            CHECK_FALSE(s.inChoir());
            CHECK(s.member == 0);
        }
    }
}

TEST_CASE("Choir resolver: both chords off leaves every voice in no chord", "[choir][resolver][toggle]")
{
    for (int v = -1; v <= 7; ++v) CHECK_FALSE(et::resolveChoirSlot(et::ChoirChord::Major, et::ChoirChord::Maj7, v, false, false).inChoir());
    STATIC_REQUIRE(et::resolveChoirSlot(et::ChoirChord::Major, et::ChoirChord::Major, 0, false, true).choir == 1);
}

TEST_CASE("Choir mode: the engine honours the chord on flags", "[choir][engine][toggle]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const double root = e.rootHz();
    auto t = choirPair(et::ChoirChord::Major, et::ChoirChord::Minor);
    SECTION("default flags are both on")
    {
        CHECK(t.choirOn[0]);
        CHECK(t.choirOn[1]);
    }
    SECTION("choir 1 off: choir 2 (Minor) takes voices 0-2, the rest play their own pitch")
    {
        t.choirOn[0] = false;
        const double want[3] = {root, root * 6.0 / 5.0, root * 3.0 / 2.0};
        for (int v = 0; v < 3; ++v) CHECK(e.targetHz(v, t, 12345.0) == Approx(want[v]).epsilon(1e-12));
        for (int v = 3; v < 6; ++v) CHECK(e.targetHz(v, t, 200.0 + v) == 200.0 + v);
    }
    SECTION("choir 2 off: voices 3-5 fall back to Free, octave ignored")
    {
        t.choirOn[1] = false;
        t.octave = 1;
        CHECK(e.targetHz(0, t, 1.0) == Approx(root * 2.0).epsilon(1e-12));
        CHECK(e.targetHz(3, t, 321.5) == 321.5);
        CHECK(e.targetHz(5, t, 99.0) == 99.0);
    }
    SECTION("both off: every Choir voice plays its own pitch")
    {
        t.choirOn[0] = false;
        t.choirOn[1] = false;
        for (int v = 0; v < 6; ++v) CHECK(e.targetHz(v, t, 150.0 + v) == 150.0 + v);
    }
}
