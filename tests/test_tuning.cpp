#include <ethernauta/Tuning.h>
#include <ethernauta/TuningEngine.h>
#include <ethernauta/VoiceParams.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <limits>

namespace et = ethernauta;
using Catch::Approx;

namespace {
double centsBetween(double a, double b) { return 1200.0 * std::log2(a / b); }

// The ratios of the research table (DRONE_RESEARCH.md 2.3), written out literally on purpose.
struct Lit {
    int num, den;
};
constexpr Lit kResearch[] = {{1, 1}, {16, 15}, {9, 8}, {10, 9}, {7, 6}, {6, 5}, {5, 4}, {9, 7}, {4, 3},
                             {7, 5}, {3, 2},   {8, 5}, {5, 3},  {7, 4}, {9, 5}, {15, 8}, {2, 1}};

et::VoiceTuning tuning(et::TuningMode m, int degree = 0, int octave = 0)
{
    et::VoiceTuning t;
    t.mode = m;
    t.degree = degree;
    t.octave = octave;
    return t;
}

// Free frequency that sits `cents` above the engine root.
double above(const et::TuningEngine& e, double cents) { return e.rootHz() * et::centsToRatio(cents); }
} // namespace

TEST_CASE("Tuning math: cents, ratio and semitones", "[tuning][math]")
{
    CHECK(et::ratioToCents(2.0) == Approx(1200.0).epsilon(1e-12));
    CHECK(et::centsToRatio(1200.0) == Approx(2.0).epsilon(1e-12));
    CHECK(et::ratioToCents(1.5) == Approx(701.955000865).epsilon(1e-9));
    CHECK(et::ratioToCents(1.0) == 0.0);
    CHECK(et::ratioToSemitones(2.0) == Approx(12.0).epsilon(1e-12));
    CHECK(et::semitonesToRatio(12.0) == Approx(2.0).epsilon(1e-12));
    CHECK(et::semitonesToRatio(-12.0) == Approx(0.5).epsilon(1e-12));
    for (const double r : {0.25, 0.8, 1.0, 1.25, 3.0, 17.0})
        CHECK(et::centsToRatio(et::ratioToCents(r)) == Approx(r).epsilon(1e-12));
}

TEST_CASE("midiNoteToHz agrees with pitchToHz", "[tuning][math]")
{
    CHECK(et::midiNoteToHz(69.0) == Approx(440.0).epsilon(1e-12));
    CHECK(et::midiNoteToHz(45.0) == Approx(110.0).epsilon(1e-12));
    for (const float note : {0.0f, 12.0f, 45.0f, 60.5f, 96.0f, 127.0f})
        CHECK(et::midiNoteToHz(note) == Approx(et::pitchToHz(note, 0.0f)).epsilon(1e-12));
}

TEST_CASE("Octave folding stays in [0, 1200) and [1, 2)", "[tuning][math]")
{
    CHECK(et::foldCents(0.0) == 0.0);
    CHECK(et::foldCents(1200.0) == 0.0);
    CHECK(et::foldCents(1201.5) == Approx(1.5).epsilon(1e-9));
    CHECK(et::foldCents(-100.0) == Approx(1100.0).epsilon(1e-12));
    CHECK(et::foldCents(-2400.0) == 0.0);
    for (const double c : {-1e-14, -1e-9, 1199.9999999999, 2399.999999999999, -3599.9999999999999}) {
        const double f = et::foldCents(c);
        INFO(c);
        CHECK(f >= 0.0);
        CHECK(f < 1200.0);
    }
    CHECK(et::foldRatio(1.0) == 1.0);
    CHECK(et::foldRatio(2.0) == 1.0);
    CHECK(et::foldRatio(3.0) == Approx(1.5).epsilon(1e-12));
    CHECK(et::foldRatio(0.75) == Approx(1.5).epsilon(1e-12));
    CHECK(et::foldRatio(5.0 / 16.0) == Approx(1.25).epsilon(1e-12));
}

TEST_CASE("Just table holds the research ratios with exact cents", "[tuning][table]")
{
    STATIC_REQUIRE(et::kNumScaleDegrees == 16);
    STATIC_REQUIRE(et::kNumJustDegrees == 33);

    // Scale part: sorted ascending, octave reduced, then the octave itself.
    for (int i = 0; i <= et::kNumScaleDegrees; ++i) {
        const auto& d = et::kJustTable[i];
        INFO(d.name);
        CHECK(std::fabs(d.cents - 1200.0 * std::log2(static_cast<double>(d.num) / d.den)) < 1e-6);
        CHECK(d.ratio() >= 1.0);
        CHECK(d.ratio() <= 2.0);
        if (i > 0) CHECK(d.cents > et::kJustTable[i - 1].cents);
    }
    CHECK(et::kJustTable[0].num == 1);
    CHECK(et::kJustTable[0].den == 1);
    CHECK(et::kJustTable[et::kNumScaleDegrees].num == 2);

    // Every research ratio is present, and nothing else is in the scale part.
    for (const auto& lit : kResearch) {
        bool found = false;
        for (int i = 0; i <= et::kNumScaleDegrees; ++i)
            found = found || (et::kJustTable[i].num == lit.num && et::kJustTable[i].den == lit.den);
        INFO(lit.num << "/" << lit.den);
        CHECK(found);
    }
    CHECK(et::kNumScaleDegrees + 1 == static_cast<int>(sizeof(kResearch) / sizeof(kResearch[0])));

    // Harmonic series partials 1..16 follow the scale part.
    for (int n = 1; n <= 16; ++n) {
        const auto& d = et::kJustTable[et::kPartialBase + n - 1];
        INFO("partial " << n);
        CHECK(d.num == n);
        CHECK(d.den == 1);
        CHECK(std::fabs(d.cents - 1200.0 * std::log2(static_cast<double>(n))) < 1e-6);
    }

    // Spot values of the research table (cents, 2 decimals).
    CHECK(et::kJustTable[6].cents == Approx(386.31).margin(0.005));  // 5/4
    CHECK(et::kJustTable[10].cents == Approx(701.96).margin(0.005)); // 3/2
    CHECK(et::kJustTable[13].cents == Approx(968.83).margin(0.005)); // 7/4
}

TEST_CASE("Free mode returns the voice's own frequency untouched", "[tuning][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    for (const double f : {27.5, 110.0, 163.7, 1234.5})
        CHECK(e.targetHz(0, tuning(et::TuningMode::Free, 5, 2), f) == f);
}

TEST_CASE("Root frequency follows pitchToHz conventions", "[tuning][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    CHECK(e.rootHz() == Approx(110.0).epsilon(1e-12));
    e.setRoot(57.0, 50.0);
    CHECK(e.rootHz() == Approx(et::pitchToHz(57.0f, 50.0f)).epsilon(1e-12));
}

TEST_CASE("12-TET snaps to the nearest semitone relative to the root", "[tuning][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.5, 12.0); // deliberately off the grid: the grid is relative to the root
    const auto t = tuning(et::TuningMode::EqualTempered);
    for (int n = -14; n <= 30; ++n) {
        const double want = e.rootHz() * std::exp2(n / 12.0);
        INFO("semitone " << n);
        CHECK(e.targetHz(0, t, above(e, 100.0 * n + 30.0)) == Approx(want).epsilon(1e-12));
        CHECK(e.targetHz(1, t, above(e, 100.0 * n - 30.0)) == Approx(want).epsilon(1e-12));
    }
}

TEST_CASE("Just mode snaps to the nearest table entry and keeps the octave", "[tuning][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const auto t = tuning(et::TuningMode::Just);
    const double root = e.rootHz();
    // 12-TET fifth (700 c) -> 3/2; 12-TET major third (400 c) -> 5/4; minor seventh (1000 c) -> 9/5.
    CHECK(e.targetHz(0, t, above(e, 700.0)) == Approx(root * 3.0 / 2.0).epsilon(1e-12));
    CHECK(e.targetHz(0, t, above(e, 400.0)) == Approx(root * 5.0 / 4.0).epsilon(1e-12));
    CHECK(e.targetHz(0, t, above(e, 1000.0)) == Approx(root * 9.0 / 5.0).epsilon(1e-12));
    // One octave up and two octaves down keep the octave.
    CHECK(e.targetHz(0, t, above(e, 700.0 + 1200.0)) == Approx(root * 3.0).epsilon(1e-12));
    CHECK(e.targetHz(0, t, above(e, 700.0 - 2400.0)) == Approx(root * 3.0 / 8.0).epsilon(1e-12));
    // The octave parameter shifts on top of the snapped result.
    CHECK(e.targetHz(0, tuning(et::TuningMode::Just, 0, 2), above(e, 700.0)) == Approx(root * 6.0).epsilon(1e-12));
    CHECK(e.targetHz(0, tuning(et::TuningMode::Just, 0, -3), above(e, 700.0)) == Approx(root * 3.0 / 16.0).epsilon(1e-12));
}

TEST_CASE("Snapping folds correctly at the octave edges", "[tuning][engine][edge]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    const auto t = tuning(et::TuningMode::Just);
    const double root = e.rootHz();
    // Just below the octave: nearer to 2/1 than to 15/8.
    CHECK(e.targetHz(0, t, above(e, 1199.9)) == Approx(root * 2.0).epsilon(1e-12));
    CHECK(e.targetHz(0, t, above(e, 1190.0)) == Approx(root * 2.0).epsilon(1e-12));
    // Just below the root: still the root.
    CHECK(e.targetHz(1, t, above(e, -10.0)) == Approx(root).epsilon(1e-12));
    // Below the midpoint to 15/8 of the octave below (-55.87 c): snaps to 15/16 of the root.
    CHECK(e.targetHz(2, t, above(e, -60.0)) == Approx(root * 15.0 / 16.0).epsilon(1e-12));
    // Exactly on grid points, including exact multiples of the octave.
    CHECK(e.targetHz(3, t, root) == Approx(root).epsilon(1e-12));
    CHECK(e.targetHz(3, t, root * 2.0) == Approx(root * 2.0).epsilon(1e-12));
    CHECK(e.targetHz(3, t, root * 0.5) == Approx(root * 0.5).epsilon(1e-12));
}

TEST_CASE("Degree mode is root * ratio * 2^octave for every table entry", "[tuning][engine]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    for (int d = 0; d < et::kNumJustDegrees; ++d)
        for (int oct = et::kMinOctaveOffset; oct <= et::kMaxOctaveOffset; ++oct) {
            const double want = e.rootHz() * et::kJustTable[d].num / et::kJustTable[d].den * std::exp2(oct);
            const double got = e.targetHz(0, tuning(et::TuningMode::Degree, d, oct), 12345.0);
            INFO("degree " << d << " octave " << oct);
            CHECK(std::fabs(centsBetween(got, want)) < 1e-6);
        }
    // Out-of-range degrees and octaves are clamped, never an out-of-bounds read.
    const double top = e.targetHz(0, tuning(et::TuningMode::Degree, 999, 99), 100.0);
    CHECK(top == Approx(e.rootHz() * 16.0 * 8.0).epsilon(1e-12));
    const double bottom = e.targetHz(0, tuning(et::TuningMode::Degree, -5, -99), 100.0);
    CHECK(bottom == Approx(e.rootHz() / 8.0).epsilon(1e-12));
}

TEST_CASE("A root change retunes every voice with exact ratios to the root", "[tuning][engine][coherence]")
{
    // A six-voice stack of Degree voices: 1/1, 3/2, 2/1, 5/4 (+1 oct), 7/4, 9/8 (+2 oct).
    const std::array<et::VoiceTuning, 6> stack = {
        tuning(et::TuningMode::Degree, 0, 0),  tuning(et::TuningMode::Degree, 10, 0),
        tuning(et::TuningMode::Degree, 16, 0), tuning(et::TuningMode::Degree, 6, 1),
        tuning(et::TuningMode::Degree, 13, 0), tuning(et::TuningMode::Degree, 3, 2)};
    const std::array<double, 6> ratio = {1.0, 3.0 / 2.0, 2.0, 5.0 / 2.0, 7.0 / 4.0, 9.0 / 2.0};

    et::TuningEngine e;
    for (const double note : {12.0, 33.3, 45.0, 60.0, 96.0, 127.0})
        for (const double cents : {-100.0, 0.0, 37.0, 100.0}) {
            e.setRoot(note, cents);
            std::array<double, 6> f{};
            for (std::size_t i = 0; i < f.size(); ++i) f[i] = e.targetHz(static_cast<int>(i), stack[i], 220.0);
            for (std::size_t i = 0; i < f.size(); ++i) {
                INFO("root " << note << " + " << cents << " voice " << i);
                CHECK(f[i] / e.rootHz() == Approx(ratio[i]).epsilon(1e-12));
                for (std::size_t j = 0; j < f.size(); ++j)
                    CHECK(f[i] / f[j] == Approx(ratio[i] / ratio[j]).epsilon(1e-12));
            }
        }
}

TEST_CASE("Snapped voices keep exact table ratios after a root change", "[tuning][engine][coherence]")
{
    const std::array<double, 6> freeHz = {110.0, 164.0, 220.0, 277.0, 330.0, 440.0};
    et::TuningEngine e;
    for (const auto mode : {et::TuningMode::Just, et::TuningMode::EqualTempered})
        for (const double note : {36.0, 45.0, 52.7, 71.0}) {
            e.setRoot(note);
            for (std::size_t i = 0; i < freeHz.size(); ++i) {
                const double f = e.targetHz(static_cast<int>(i), tuning(mode), freeHz[i]);
                const double c = et::foldCents(centsBetween(f, e.rootHz()));
                bool onGrid = false;
                if (mode == et::TuningMode::Just) {
                    for (int d = 0; d <= et::kNumScaleDegrees; ++d) // includes 2/1: fold may land on 1200
                        onGrid = onGrid || std::fabs(c - et::kJustTable[d].cents) < 1e-6;
                } else {
                    onGrid = std::fabs(c - 100.0 * std::round(c / 100.0)) < 1e-6;
                }
                INFO("mode " << static_cast<int>(mode) << " root " << note << " voice " << i << " cents " << c);
                CHECK(onGrid);
            }
        }
}

TEST_CASE("Snapping is idempotent", "[tuning][engine]")
{
    et::TuningEngine e;
    e.setRoot(47.3);
    for (const auto mode : {et::TuningMode::Just, et::TuningMode::EqualTempered})
        for (double f = 55.0; f < 3000.0; f *= 1.037) {
            const double once = e.targetHz(0, tuning(mode), f);
            const double twice = e.targetHz(0, tuning(mode), once);
            INFO("mode " << static_cast<int>(mode) << " input " << f);
            CHECK(twice == Approx(once).epsilon(1e-12));
        }
}

TEST_CASE("Hysteresis stops the target flapping around a midpoint", "[tuning][engine][hysteresis]")
{
    // Midpoint between 3/2 (701.955 c) and 8/5 (813.686 c).
    const double mid = 0.5 * (701.955000865 + 813.686286135);
    et::TuningEngine e;
    e.setRoot(45.0);
    const auto t = tuning(et::TuningMode::Just);
    const double fifth = e.rootHz() * 1.5;
    const double minorSixth = e.rootHz() * 1.6;

    REQUIRE(e.targetHz(0, t, above(e, mid - 20.0)) == Approx(fifth).epsilon(1e-12));
    // Jitter of +-0.5 cents around the midpoint never changes the decision made so far.
    int changes = 0;
    double last = fifth;
    for (int i = 0; i < 200; ++i) {
        const double f = e.targetHz(0, t, above(e, mid + ((i % 2) ? 0.5 : -0.5)));
        if (f != last) ++changes;
        last = f;
    }
    CHECK(changes == 0);
    // A clear move past the midpoint does switch ...
    CHECK(e.targetHz(0, t, above(e, mid + 5.0)) == Approx(minorSixth).epsilon(1e-12));
    // ... and the same jitter now sticks to the new target.
    changes = 0;
    last = minorSixth;
    for (int i = 0; i < 200; ++i) {
        const double f = e.targetHz(0, t, above(e, mid + ((i % 2) ? 0.5 : -0.5)));
        if (f != last) ++changes;
        last = f;
    }
    CHECK(changes == 0);
    // Moving back clearly flips it back.
    CHECK(e.targetHz(0, t, above(e, mid - 5.0)) == Approx(fifth).epsilon(1e-12));
}

TEST_CASE("Hysteresis memory is per voice and cleared on a mode change", "[tuning][engine][hysteresis]")
{
    const double mid = 0.5 * (701.955000865 + 813.686286135);
    et::TuningEngine e;
    e.setRoot(45.0);
    const auto t = tuning(et::TuningMode::Just);
    // Voice 0 settled below the midpoint, voice 1 above: same input, different (sticky) answers.
    e.targetHz(0, t, above(e, mid - 20.0));
    e.targetHz(1, t, above(e, mid + 20.0));
    const double f = above(e, mid + 0.5);
    CHECK(e.targetHz(0, t, f) == Approx(e.rootHz() * 1.5).epsilon(1e-12));
    CHECK(e.targetHz(1, t, f) == Approx(e.rootHz() * 1.6).epsilon(1e-12));
    // Leaving Just forgets the memory: re-entering decides from scratch (nearest wins).
    e.targetHz(0, tuning(et::TuningMode::Free), f);
    CHECK(e.targetHz(0, t, f) == Approx(e.rootHz() * 1.6).epsilon(1e-12));
}

TEST_CASE("12-TET hysteresis stops the target flapping around a semitone midpoint", "[tuning][engine][hysteresis]")
{
    constexpr double H = et::TuningEngine::kHysteresisCents;
    constexpr double mid = 750.0; // halfway between semitone 7 and 8 above the root
    et::TuningEngine e;
    e.setRoot(45.0);
    const auto t = tuning(et::TuningMode::EqualTempered);
    const double lower = e.rootHz() * std::exp2(7.0 / 12.0);
    const double upper = e.rootHz() * std::exp2(8.0 / 12.0);

    REQUIRE(e.targetHz(0, t, above(e, mid - 20.0)) == Approx(lower).epsilon(1e-12));
    const double jitter = 0.25 * H;
    int changes = 0;
    double last = lower;
    for (int i = 0; i < 200; ++i) {
        const double f = e.targetHz(0, t, above(e, mid + ((i % 2) ? jitter : -jitter)));
        if (f != last) ++changes;
        last = f;
    }
    CHECK(changes == 0);
    // Just inside the band it still sticks; just outside (more than H closer) it moves.
    CHECK(e.targetHz(0, t, above(e, mid + 0.45 * H)) == Approx(lower).epsilon(1e-12));
    CHECK(e.targetHz(0, t, above(e, mid + 0.55 * H)) == Approx(upper).epsilon(1e-12));
    // The same jitter now sticks to the upper point.
    changes = 0;
    last = upper;
    for (int i = 0; i < 200; ++i) {
        const double f = e.targetHz(0, t, above(e, mid + ((i % 2) ? jitter : -jitter)));
        if (f != last) ++changes;
        last = f;
    }
    CHECK(changes == 0);
    CHECK(e.targetHz(0, t, above(e, mid - H)) == Approx(lower).epsilon(1e-12));
}

TEST_CASE("12-TET with no memory picks the nearest semitone", "[tuning][engine][hysteresis]")
{
    constexpr double H = et::TuningEngine::kHysteresisCents;
    et::TuningEngine e;
    e.setRoot(45.0);
    const auto t = tuning(et::TuningMode::EqualTempered);
    // Just above the midpoint, by less than the hysteresis band: only "nearest" can decide.
    CHECK(e.targetHz(0, t, above(e, 750.0 + 0.25 * H)) == Approx(e.rootHz() * std::exp2(8.0 / 12.0)).epsilon(1e-12));
    CHECK(e.targetHz(1, t, above(e, 750.0 - 0.25 * H)) == Approx(e.rootHz() * std::exp2(7.0 / 12.0)).epsilon(1e-12));
}

TEST_CASE("12-TET memory is cleared by Free and a root change keeps the relative key", "[tuning][engine][hysteresis]")
{
    constexpr double H = et::TuningEngine::kHysteresisCents;
    constexpr double nearUpper = 750.0 + 0.25 * H;
    et::TuningEngine e;
    e.setRoot(45.0);
    const auto t = tuning(et::TuningMode::EqualTempered);
    const auto freeT = tuning(et::TuningMode::Free);

    e.targetHz(0, t, above(e, 700.0)); // settle on semitone 7
    CHECK(e.targetHz(0, t, above(e, nearUpper)) == Approx(e.rootHz() * std::exp2(7.0 / 12.0)).epsilon(1e-12));
    // Through Free the memory is forgotten: the same input now picks the nearest (semitone 8).
    e.targetHz(0, freeT, above(e, nearUpper));
    CHECK(e.targetHz(0, t, above(e, nearUpper)) == Approx(e.rootHz() * std::exp2(8.0 / 12.0)).epsilon(1e-12));

    // The key is relative to the root: after a root change the same relative input sticks to 8.
    e.targetHz(1, t, above(e, 800.0)); // settle on semitone 8
    e.setRoot(52.0);
    CHECK(e.targetHz(1, t, above(e, 750.0 - 0.25 * H)) == Approx(e.rootHz() * std::exp2(8.0 / 12.0)).epsilon(1e-12));
}

TEST_CASE("Extreme roots and inputs never produce NaN or infinity", "[tuning][engine][extreme]")
{
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    et::TuningEngine e;
    const et::VoiceTuning modes[] = {tuning(et::TuningMode::Free), tuning(et::TuningMode::EqualTempered),
                                     tuning(et::TuningMode::Just), tuning(et::TuningMode::Degree, 32, 3),
                                     tuning(et::TuningMode::Degree, -1, -3)};
    for (const double note : {-1000.0, 0.0, 127.0, 1000.0, nan})
        for (const double cents : {-1000.0, -100.0, 100.0, 1000.0, nan}) {
            e.setRoot(note, cents);
            INFO("root " << note << " + " << cents);
            CHECK(std::isfinite(e.rootHz()));
            CHECK(e.rootHz() > 0.0);
            for (const auto& m : modes)
                for (const double f : {-5.0, 0.0, 1e-30, 1.0, 440.0, 1e30, inf, nan}) {
                    const double out = e.targetHz(0, m, f);
                    INFO("mode " << static_cast<int>(m.mode) << " input " << f);
                    CHECK(std::isfinite(out));
                    CHECK(out > 0.0);
                }
        }
    // Voice indices outside the engine's range fall back to the free frequency.
    CHECK(e.targetHz(-1, tuning(et::TuningMode::Just), 321.0) == 321.0);
    CHECK(e.targetHz(et::TuningEngine::kMaxVoices, tuning(et::TuningMode::Just), 321.0) == 321.0);
}

// ---- Per-chord root (VoiceTuning::chordRootNote) ----

namespace {
et::VoiceTuning choirT(int octave = 0)
{
    et::VoiceTuning t;
    t.mode = et::TuningMode::Choir;
    t.octave = octave;
    return t;
}

et::VoiceTuning toneT(int toneChoir, int toneNote, int octave = 0)
{
    et::VoiceTuning t;
    t.mode = et::TuningMode::ChordTone;
    t.toneChoir = toneChoir;
    t.toneNote = toneNote;
    t.octave = octave;
    return t;
}
} // namespace

TEST_CASE("Chord root: the default is Follow for both chords", "[tuning][chordroot]")
{
    const et::VoiceTuning t;
    CHECK(t.chordRootNote[0] == static_cast<double>(et::kChordRootFollow));
    CHECK(t.chordRootNote[1] == static_cast<double>(et::kChordRootFollow));
}

TEST_CASE("Chord root: Follow is bit-identical to the global-root expression for Choir and Chord Tone",
          "[tuning][chordroot]")
{
    et::TuningEngine e;
    e.setRoot(45.0, 13.0); // a root with cents, so the global root is not a whole note
    const double root = e.rootHz();
    for (const auto chord : {et::ChoirChord::Major, et::ChoirChord::Dom7, et::ChoirChord::Min7}) {
        for (const int octave : {-1, 0, 2}) {
            for (int voice = 0; voice < 6; ++voice) {
                et::VoiceTuning t = choirT(octave);
                t.choirChords[0] = t.choirChords[1] = chord;
                const et::ChoirSlot slot = et::resolveChoirSlot(chord, chord, voice);
                // The exact pre-change expression, operand order included.
                const double before = root * et::choirRatio(chord, slot.member) * std::exp2(static_cast<double>(octave));
                CHECK(e.targetHz(voice, t, 1.0) == before);
            }
            for (int note = 0; note < 4; ++note) {
                et::VoiceTuning t = toneT(1, note, octave);
                t.choirChords[1] = chord;
                const double before = root * et::chordToneRatio(chord, note) * std::exp2(static_cast<double>(octave));
                CHECK(e.targetHz(0, t, 1.0) == before);
            }
        }
    }
}

TEST_CASE("Chord root: two chords sound on two roots (global A2, chord 1 Follow, chord 2 E3)", "[tuning][chordroot]")
{
    et::TuningEngine e;
    e.setRoot(45.0); // A2, 110 Hz
    et::VoiceTuning t = choirT();
    t.choirChords[0] = et::ChoirChord::Major;
    t.choirChords[1] = et::ChoirChord::Minor;
    t.chordRootNote[1] = 52.0; // E3
    const double e3 = et::pitchToHz(52.0f, 0.0f);
    // Voices 0-2 are chord 1 (Follow: A2), voices 3-5 are chord 2 (E3).
    CHECK(e.targetHz(0, t, 1.0) == e.rootHz());
    CHECK(e.targetHz(1, t, 1.0) == e.rootHz() * 5.0 / 4.0);
    CHECK(e.targetHz(2, t, 1.0) == e.rootHz() * 3.0 / 2.0);
    CHECK(e.targetHz(3, t, 1.0) == e3);
    CHECK(e.targetHz(4, t, 1.0) == e3 * 6.0 / 5.0);
    CHECK(e.targetHz(5, t, 1.0) == e3 * 3.0 / 2.0);
}

TEST_CASE("Chord root: an explicit root is absolute and does not move with the global root", "[tuning][chordroot]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    et::VoiceTuning t = choirT();
    t.chordRootNote[1] = 52.0;
    const double before2 = e.targetHz(3, t, 1.0);
    const double before1 = e.targetHz(0, t, 1.0);
    e.setRoot(50.0);
    CHECK(e.targetHz(3, t, 1.0) == before2);  // chord 2: absolute, unchanged
    CHECK(e.targetHz(0, t, 1.0) != before1);  // chord 1: Follow, moved with the global root
    CHECK(e.targetHz(0, t, 1.0) == e.rootHz());
}

TEST_CASE("Chord root: Chord Tone uses the selected chord's root, even when that chord is off", "[tuning][chordroot]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    et::VoiceTuning t = toneT(1, 2); // note 3 of chord 2
    t.choirChords[1] = et::ChoirChord::Major;
    t.choirOn[1] = false;
    t.chordRootNote[1] = 52.0;
    CHECK(e.targetHz(0, t, 1.0) == et::pitchToHz(52.0f, 0.0f) * 3.0 / 2.0);
    // The other chord's root is irrelevant to a voice on chord 2, and vice versa.
    t.chordRootNote[0] = 60.0;
    CHECK(e.targetHz(0, t, 1.0) == et::pitchToHz(52.0f, 0.0f) * 3.0 / 2.0);
    t.toneChoir = 0;
    CHECK(e.targetHz(0, t, 1.0) == et::pitchToHz(60.0f, 0.0f) * 3.0 / 2.0);
}

TEST_CASE("Chord root: a Choir voice in no chord keeps playing its own pitch", "[tuning][chordroot]")
{
    et::TuningEngine e;
    e.setRoot(45.0);
    et::VoiceTuning t = choirT(1); // octave must not apply either: it plays like Free
    t.chordRootNote[0] = 60.0;
    t.chordRootNote[1] = 52.0;
    CHECK(e.targetHz(6, t, 432.1) == 432.1);
    CHECK(e.targetHz(9, t, 77.7) == 77.7);
}

TEST_CASE("Chord root: Free, 12-TET, Just and Degree ignore it, snap keys included", "[tuning][chordroot]")
{
    et::TuningEngine withRoots;
    et::TuningEngine plain;
    withRoots.setRoot(45.0);
    plain.setRoot(45.0);
    const et::TuningMode modes[] = {et::TuningMode::Free, et::TuningMode::EqualTempered, et::TuningMode::Just,
                                    et::TuningMode::Degree};
    // Walk a pitch across several snap points (and back) so the hysteresis memory is exercised.
    const double centsPath[] = {0.0, 190.0, 196.0, 202.0, 498.0, 504.0, 702.0, 696.0, 100.0, 50.0, 1100.0};
    for (const auto mode : modes) {
        for (const double c : centsPath) {
            et::VoiceTuning a = tuning(mode, 6, 1);
            et::VoiceTuning b = a;
            a.chordRootNote[0] = 60.0;
            a.chordRootNote[1] = 96.0;
            const double fa = above(withRoots, c);
            const double fb = above(plain, c);
            INFO("mode " << static_cast<int>(mode) << " cents " << c);
            CHECK(withRoots.targetHz(2, a, fa) == plain.targetHz(2, b, fb));
        }
    }
}
