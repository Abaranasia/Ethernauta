#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

#include <cmath>
#include <cstring>
#include <memory>

using namespace plugintest;
namespace ep = ethernauta::plugin;

namespace {
void latch(EthernautaAudioProcessor& p, int voiceIndex, bool on = true)
{
    setPlain(p, voiceId(voiceIndex, "latch"), on ? 1.0f : 0.0f);
}

bool bitEqual(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}
} // namespace

TEST_CASE("No latched voice produces exact silence", "[plugin][audio]")
{
    for (const double sr : kRates)
        for (const int block : kBlocks) {
            EthernautaAudioProcessor p;
            prepare(p, sr, block);
            const auto out = render(p, 4096, block);
            INFO("sr " << sr << " block " << block);
            REQUIRE(peak(out.left) == 0.0f);
            REQUIRE(peak(out.right) == 0.0f);
        }
}

TEST_CASE("Latched voices produce audio on both channels", "[plugin][audio]")
{
    for (const double sr : kRates)
        for (const int block : kBlocks) {
            EthernautaAudioProcessor p;
            latch(p, 0);
            latch(p, 3);
            prepare(p, sr, block);
            const auto out = render(p, static_cast<int>(sr / 2), block);
            INFO("sr " << sr << " block " << block);
            REQUIRE(allFinite(out.left));
            REQUIRE(rms(out.left, 8192) > 0.01);
            REQUIRE(bitEqual(out.left, out.right));
            REQUIRE(peak(out.left) <= 1.0f);
        }
}

TEST_CASE("Every single voice is audible on its own", "[plugin][audio]")
{
    for (int v = 0; v < ep::kNumVoices; ++v) {
        EthernautaAudioProcessor p;
        latch(p, v);
        prepare(p, 48000.0, 512);
        const auto out = render(p, 24000, 512);
        INFO("voice " << v + 1);
        CHECK(rms(out.left, 12000) > 0.01);
    }
}

TEST_CASE("Output is identical for every block size", "[plugin][audio][determinism]")
{
    const int total = 7 * 4096; // divisible by every tested block size
    std::vector<Rendered> results;
    for (const int block : kBlocks) {
        EthernautaAudioProcessor p;
        for (int v = 0; v < ep::kNumVoices; ++v) {
            setPlain(p, voiceId(v, "wave"), static_cast<float>(v % 4));
            latch(p, v);
        }
        prepare(p, 48000.0, block);
        results.push_back(render(p, total, block));
    }
    REQUIRE(rms(results[0].left, 0) > 0.01);
    for (std::size_t i = 1; i < results.size(); ++i) REQUIRE(bitEqual(results[i].left, results[0].left));
}

TEST_CASE("Six latched voices at maximum gain never exceed full scale", "[plugin][audio][headroom]")
{
    for (const double sr : kRates) {
        EthernautaAudioProcessor p;
        for (int v = 0; v < ep::kNumVoices; ++v) {
            setPlain(p, voiceId(v, "wave"), v % 2 == 0 ? 1.0f : 2.0f); // saw / square: peakiest
            setPlain(p, voiceId(v, "gain"), 6.0f);                      // layout maximum
            setPlain(p, voiceId(v, "pitch"), 45.0f);                    // aligned phases
            latch(p, v);
        }
        prepare(p, sr, 512);
        const auto out = render(p, static_cast<int>(sr), 512);
        REQUIRE(allFinite(out.left));
        REQUIRE(peak(out.left) <= 1.0f);
        REQUIRE(rms(out.left, 8192) > 0.3); // loud, not silenced by the safeguard
    }
}

TEST_CASE("Unlatching every voice returns to exact silence", "[plugin][audio]")
{
    EthernautaAudioProcessor p;
    for (int v = 0; v < ep::kNumVoices; ++v) latch(p, v);
    prepare(p, 48000.0, 512);
    render(p, 24000, 512);
    for (int v = 0; v < ep::kNumVoices; ++v) latch(p, v, false);
    const auto out = render(p, 48000 * 2, 512);
    CHECK(peak(out.left, 48000 * 3 / 2) == 0.0f);
}

TEST_CASE("Voices are independent: other voices' settings do not change a voice's output", "[plugin][audio][independence]")
{
    auto renderWith = [](int changedVoice) {
        EthernautaAudioProcessor p;
        latch(p, 0);
        if (changedVoice > 0) { // change everything about another voice, but leave it unlatched
            setPlain(p, voiceId(changedVoice, "wave"), 2.0f);
            setPlain(p, voiceId(changedVoice, "gain"), 0.0f);
            setPlain(p, voiceId(changedVoice, "pitch"), 80.0f);
        }
        prepare(p, 48000.0, 256);
        return render(p, 9600, 256);
    };
    const auto baseline = renderWith(0);
    REQUIRE(rms(baseline.left, 4800) > 0.01);
    for (int k = 1; k < ep::kNumVoices; ++k) {
        INFO("changed voice " << k + 1);
        REQUIRE(bitEqual(renderWith(k).left, baseline.left));
    }
}

// Per-voice wiring: each test latches ONLY voice i and changes only voice i's parameter, so the
// rendered audio can only be right if voice i's own parameter drives voice i.

TEST_CASE("Each voice's own pitch parameter sets its frequency", "[plugin][audio][wiring]")
{
    constexpr double sr = 48000.0;
    for (int i = 0; i < ep::kNumVoices; ++i) {
        // Notes 40, 42, ... 50 differ from every default pitch (45, 52, 57, 61, 64, 69) and each other.
        const float note = 40.0f + 2.0f * static_cast<float>(i);
        EthernautaAudioProcessor p;
        setPlain(p, voiceId(i, "pitch"), note);
        latch(p, i);
        prepare(p, sr, 512);
        const auto out = render(p, static_cast<int>(sr), 512);
        const double hz = estimateFrequencyHz(out.left, sr, 4800);
        INFO("voice " << i + 1 << " measured " << hz << " Hz");
        // 0.5% << one semitone (5.9%): crossings are interpolated, so the estimate is much tighter.
        CHECK(hz == Catch::Approx(midiNoteToHz(note)).epsilon(0.005));
        for (int other = 0; other < ep::kNumVoices; ++other)
            CHECK(std::fabs(hz - midiNoteToHz(ep::defaultPitchNote(other))) > 1.0);
    }
}

TEST_CASE("Each voice's own gain parameter sets its level", "[plugin][audio][wiring]")
{
    constexpr double sr = 48000.0;
    constexpr float quietDb = -24.0f, loudDb = -12.0f;
    for (int i = 0; i < ep::kNumVoices; ++i) {
        auto levelAt = [&](float gainDb) {
            EthernautaAudioProcessor p;
            setPlain(p, voiceId(i, "gain"), gainDb);
            latch(p, i);
            prepare(p, sr, 512);
            return rms(render(p, static_cast<int>(sr), 512).left, 12000);
        };
        const double expected = std::pow(10.0, (loudDb - quietDb) / 20.0);
        const double ratio = levelAt(loudDb) / levelAt(quietDb);
        INFO("voice " << i + 1 << " ratio " << ratio << " expected " << expected);
        // 2%: the master tanh compresses the louder render by ~0.5% at its peak (see MasterStage.h);
        // both renders share pitch and window, so partial-cycle effects cancel in the ratio.
        CHECK(ratio == Catch::Approx(expected).epsilon(0.02));
    }
}

TEST_CASE("Each voice's own waveform parameter shapes its output", "[plugin][audio][wiring]")
{
    constexpr double sr = 48000.0;
    for (int i = 0; i < ep::kNumVoices; ++i) {
        auto crestFor = [&](float waveIndex) {
            EthernautaAudioProcessor p;
            setPlain(p, voiceId(i, "wave"), waveIndex);
            latch(p, i);
            prepare(p, sr, 512);
            return crestFactor(render(p, static_cast<int>(sr), 512).left, 12000);
        };
        const double sine = crestFor(0.0f);
        const double square = crestFor(2.0f);
        INFO("voice " << i + 1 << " crest sine " << sine << " square " << square);
        // Equal gain and pitch: only the shape differs. Sine ~1.41, square ~1.0 (ideal values).
        CHECK(sine == Catch::Approx(1.414).epsilon(0.05));
        CHECK(square < 1.15);
    }
}

TEST_CASE("Mono output buffers are supported", "[plugin][audio]")
{
    EthernautaAudioProcessor p;
    latch(p, 0);
    prepare(p, 48000.0, 512);
    juce::AudioBuffer<float> mono(1, 512);
    juce::MidiBuffer midi;
    float loudest = 0.0f;
    for (int i = 0; i < 40; ++i) {
        p.processBlock(mono, midi);
        loudest = std::max(loudest, mono.getMagnitude(0, 512));
    }
    CHECK(loudest > 0.01f);
}

// ---- Tuning engine wiring -------------------------------------------------------------------

namespace {
enum Tuning { kFree = 0, kEqualTempered = 1, kJust = 2, kDegree = 3 };

struct StackEntry {
    int degree;
    int octave;
    double ratio; // expected frequency / root
};

// Degrees 1/1, 3/2, 2/1, 5/4 (+1 oct), 7/4, 9/8 (+2 oct): one entry per voice.
constexpr StackEntry kStack[] = {{0, 0, 1.0},  {10, 0, 1.5},  {16, 0, 2.0},
                                 {6, 1, 2.5},  {13, 0, 1.75}, {3, 2, 4.5}};
static_assert(sizeof(kStack) / sizeof(kStack[0]) == ep::kNumVoices, "one stack entry per voice");

void configureStack(EthernautaAudioProcessor& p)
{
    for (int v = 0; v < ep::kNumVoices; ++v) {
        setPlain(p, voiceId(v, "tuning"), static_cast<float>(kDegree));
        setPlain(p, voiceId(v, "degree"), static_cast<float>(kStack[v].degree));
        setPlain(p, voiceId(v, "octave"), static_cast<float>(kStack[v].octave));
    }
}

// Fundamental of voice `voice` alone (others stay unlatched), measured after the glide has settled.
double measureVoice(EthernautaAudioProcessor& p, int voice, double sr, int total = 48000)
{
    latch(p, voice);
    prepare(p, sr, 512);
    const auto out = render(p, total, 512);
    return estimateFrequencyHz(out.left, sr, 4800);
}
} // namespace

TEST_CASE("A Just-degree stack plays root * ratio on every voice", "[plugin][audio][tuning]")
{
    constexpr double sr = 48000.0;
    for (const float rootNote : {45.0f, 50.0f, 38.0f}) {
        std::vector<double> measured;
        for (int v = 0; v < ep::kNumVoices; ++v) {
            EthernautaAudioProcessor p;
            setPlain(p, "root", rootNote);
            configureStack(p);
            const double hz = measureVoice(p, v, sr);
            measured.push_back(hz);
            INFO("root " << rootNote << " voice " << v + 1 << " measured " << hz);
            CHECK(hz == Catch::Approx(midiNoteToHz(rootNote) * kStack[v].ratio).epsilon(1e-3));
        }
        // Coherence: pairwise ratios are the table ratios, whatever the root.
        for (int i = 0; i < ep::kNumVoices; ++i)
            for (int j = 0; j < ep::kNumVoices; ++j)
                CHECK(measured[static_cast<std::size_t>(i)] / measured[static_cast<std::size_t>(j)]
                      == Catch::Approx(kStack[i].ratio / kStack[j].ratio).epsilon(2e-3));
    }
}

TEST_CASE("Changing the root retunes every voice while sounding", "[plugin][audio][tuning]")
{
    constexpr double sr = 48000.0;
    std::vector<double> before, after;
    for (int v = 0; v < ep::kNumVoices; ++v) {
        EthernautaAudioProcessor p;
        configureStack(p);
        latch(p, v);
        prepare(p, sr, 512);
        const auto first = render(p, 24000, 512);
        before.push_back(estimateFrequencyHz(first.left, sr, 4800));

        setPlain(p, "root", 52.0f); // 45 -> 52: a 3/2-ish jump up, glided
        const auto second = render(p, 48000 * 2, 512);
        after.push_back(estimateFrequencyHz(second.left, sr, 48000));

        INFO("voice " << v + 1);
        CHECK(before.back() == Catch::Approx(midiNoteToHz(45.0) * kStack[v].ratio).epsilon(1e-3));
        CHECK(after.back() == Catch::Approx(midiNoteToHz(52.0) * kStack[v].ratio).epsilon(1e-3));
        CHECK(after.back() / before.back() == Catch::Approx(midiNoteToHz(52.0) / midiNoteToHz(45.0)).epsilon(2e-3));
    }
}

TEST_CASE("Just mode snaps the pitch parameter to the root's pure ratio", "[plugin][audio][tuning]")
{
    constexpr double sr = 48000.0;
    const double root = midiNoteToHz(45.0);
    for (int v = 0; v < ep::kNumVoices; ++v) {
        // Pitch 49 is a 12-TET major third above the root (45): Just snaps it to 5/4, 12-TET keeps it.
        auto measureMode = [&](Tuning mode) {
            EthernautaAudioProcessor p;
            setPlain(p, voiceId(v, "pitch"), 49.0f);
            setPlain(p, voiceId(v, "tuning"), static_cast<float>(mode));
            return measureVoice(p, v, sr);
        };
        const double just = measureMode(kJust);
        const double tet = measureMode(kEqualTempered);
        const double free = measureMode(kFree);
        INFO("voice " << v + 1);
        CHECK(just == Catch::Approx(root * 1.25).epsilon(1e-3));
        CHECK(tet == Catch::Approx(midiNoteToHz(49.0)).epsilon(1e-3));
        CHECK(free == Catch::Approx(midiNoteToHz(49.0)).epsilon(1e-3));
        CHECK(std::fabs(just - tet) > 1.0);
    }
}

TEST_CASE("Each voice's snap parameter pulls its Just pitch toward the grid", "[plugin][audio][tuning][snap]")
{
    constexpr double sr = 48000.0;
    const double root = midiNoteToHz(45.0);
    for (int v = 0; v < ep::kNumVoices; ++v) {
        // Pitch 49 is a 12-TET major third (400 cents): the pure 5/4 is 386 cents, so the two differ.
        auto measure = [&](float strength) {
            EthernautaAudioProcessor p;
            setPlain(p, voiceId(v, "pitch"), 49.0f);
            setPlain(p, voiceId(v, "tuning"), static_cast<float>(kJust));
            setPlain(p, voiceId(v, "snap"), strength);
            return measureVoice(p, v, sr);
        };
        const double off = measure(0.0f);
        const double half = measure(0.5f);
        const double full = measure(1.0f);
        INFO("voice " << v + 1 << " off " << off << " half " << half << " full " << full);
        CHECK(off == Catch::Approx(midiNoteToHz(49.0)).epsilon(1e-3));
        CHECK(full == Catch::Approx(root * 1.25).epsilon(1e-3));
        CHECK(half < off);
        CHECK(half > full);
    }
}

TEST_CASE("The default snap strength keeps the fully snapped Just behaviour", "[plugin][audio][tuning][snap]")
{
    constexpr double sr = 48000.0;
    EthernautaAudioProcessor p;
    setPlain(p, voiceId(0, "pitch"), 49.0f);
    setPlain(p, voiceId(0, "tuning"), static_cast<float>(kJust));
    CHECK(measureVoice(p, 0, sr) == Catch::Approx(midiNoteToHz(45.0) * 1.25).epsilon(1e-3));
}

TEST_CASE("Global snap hysteresis reaches every voice", "[plugin][audio][tuning][snap]")
{
    constexpr double sr = 48000.0;
    const double root = midiNoteToHz(45.0);
    for (int v = 0; v < ep::kNumVoices; ++v) {
        // Settle on 5/4 (386 cents), then move to 416 cents: 9/7 (435) is nearer by only ~11 cents.
        // Without hysteresis the voice moves to 9/7; with 20 cents it stays on 5/4.
        auto settled = [&](float hysteresisCents) {
            EthernautaAudioProcessor p;
            setPlain(p, voiceId(v, "pitch"), 49.0f);
            setPlain(p, voiceId(v, "tuning"), static_cast<float>(kJust));
            latch(p, v);
            prepare(p, sr, 512);
            render(p, 24000, 512);
            setPlain(p, "snap_hysteresis", hysteresisCents);
            setPlain(p, voiceId(v, "pitch"), 49.16f);
            const auto out = render(p, 48000, 512);
            return estimateFrequencyHz(out.left, sr, 24000);
        };
        const double none = settled(0.0f);
        const double wide = settled(20.0f);
        INFO("voice " << v + 1 << " none " << none << " wide " << wide);
        CHECK(none == Catch::Approx(root * 9.0 / 7.0).epsilon(1e-3));
        CHECK(wide == Catch::Approx(root * 1.25).epsilon(1e-3));
    }
}

TEST_CASE("Free mode ignores the root, degree and octave parameters", "[plugin][audio][tuning]")
{
    auto renderWith = [](bool disturb) {
        EthernautaAudioProcessor p;
        latch(p, 0);
        if (disturb) {
            setPlain(p, "root", 70.0f);
            setPlain(p, voiceId(0, "degree"), 20.0f);
            setPlain(p, voiceId(0, "octave"), 3.0f);
        }
        prepare(p, 48000.0, 256);
        return render(p, 9600, 256);
    };
    const auto baseline = renderWith(false);
    REQUIRE(rms(baseline.left, 4800) > 0.01);
    CHECK(bitEqual(renderWith(true).left, baseline.left));
}

TEST_CASE("Tuned output with a mid-render root change is identical for every block size", "[plugin][audio][tuning][determinism]")
{
    constexpr int kSegment = 4096 * 2;
    std::vector<std::vector<float>> results;
    for (const int block : kBlocks) {
        EthernautaAudioProcessor p;
        configureStack(p);
        for (int v = 0; v < ep::kNumVoices; ++v) latch(p, v);
        prepare(p, 48000.0, block);
        auto all = render(p, kSegment, block).left;
        setPlain(p, "root", 50.0f);
        const auto second = render(p, kSegment, block).left;
        all.insert(all.end(), second.begin(), second.end());
        results.push_back(std::move(all));
    }
    REQUIRE(rms(results[0], 0) > 0.01);
    for (std::size_t i = 1; i < results.size(); ++i) REQUIRE(bitEqual(results[i], results[0]));
}

// ---- Choir tuning wiring ------------------------------------------------------------------------

TEST_CASE("Choir mode plays a triad from the root in both groups, with each group's own chord",
          "[plugin][audio][tuning][choir]")
{
    constexpr double sr = 48000.0;
    constexpr int kChoirMode = 4;
    // Frequency ratios [chord][member] written out literally (Major, Minor, Septimal Minor, Supermajor).
    constexpr double kRatio[4][3] = {
        {1.0, 5.0 / 4.0, 1.5}, {1.0, 6.0 / 5.0, 1.5}, {1.0, 7.0 / 6.0, 1.5}, {1.0, 9.0 / 7.0, 1.5}};
    constexpr int kOctave[ep::kNumVoices] = {0, 0, 1, 0, 1, 0};
    const int chordPairs[][2] = {{0, 1}, {2, 3}, {3, 0}};

    for (const auto& pair : chordPairs) {
        for (int v = 0; v < ep::kNumVoices; ++v) {
            EthernautaAudioProcessor p;
            setPlain(p, "root", 45.0f);
            setPlain(p, ep::kChoir1ChordParamId, static_cast<float>(pair[0]));
            setPlain(p, ep::kChoir2ChordParamId, static_cast<float>(pair[1]));
            for (int w = 0; w < ep::kNumVoices; ++w) {
                setPlain(p, voiceId(w, "tuning"), static_cast<float>(kChoirMode));
                setPlain(p, voiceId(w, "octave"), static_cast<float>(kOctave[w]));
                setPlain(p, voiceId(w, "pitch"), 80.0f); // must be ignored in Choir mode
            }
            const int chord = pair[v / 3];
            const double expected = midiNoteToHz(45.0) * kRatio[chord][v % 3] * (kOctave[v] == 1 ? 2.0 : 1.0);
            const double hz = measureVoice(p, v, sr);
            INFO("chords " << pair[0] << "/" << pair[1] << " voice " << v + 1 << " measured " << hz);
            CHECK(hz == Catch::Approx(expected).epsilon(1e-3));
        }
    }
}

TEST_CASE("A four-note chord takes four voices and the second chord starts after it",
          "[plugin][audio][tuning][choir]")
{
    constexpr double sr = 48000.0;
    constexpr int kChoirMode = 4;
    constexpr int kMin = 1, kDom7 = 8, kMaj7 = 6, kAdd9 = 9;
    struct Layout {
        int chord1, chord2;
        double ratio[ep::kNumVoices]; // frequency ratio of each voice above the root
    };
    // Written out literally. Voices past the chords' fit are truncated (choir 2 loses its last members).
    const Layout layouts[] = {
        {kDom7, kMin, {1.0, 5.0 / 4.0, 3.0 / 2.0, 7.0 / 4.0, 1.0, 6.0 / 5.0}},
        {kMaj7, kAdd9, {1.0, 5.0 / 4.0, 3.0 / 2.0, 15.0 / 8.0, 1.0, 5.0 / 4.0}},
    };
    for (const auto& layout : layouts)
        for (int v = 0; v < ep::kNumVoices; ++v) {
            EthernautaAudioProcessor p;
            setPlain(p, "root", 45.0f);
            setPlain(p, ep::kChoir1ChordParamId, static_cast<float>(layout.chord1));
            setPlain(p, ep::kChoir2ChordParamId, static_cast<float>(layout.chord2));
            for (int w = 0; w < ep::kNumVoices; ++w) {
                setPlain(p, voiceId(w, "tuning"), static_cast<float>(kChoirMode));
                setPlain(p, voiceId(w, "pitch"), 80.0f); // ignored: every voice sits in a chord slot
            }
            const double hz = measureVoice(p, v, sr);
            INFO("chords " << layout.chord1 << "/" << layout.chord2 << " voice " << v + 1 << " measured " << hz);
            CHECK(hz == Catch::Approx(midiNoteToHz(45.0) * layout.ratio[v]).epsilon(1e-3));
        }
}

TEST_CASE("Voices of a mixed layout keep their own tuning mode; chord slots are positional",
          "[plugin][audio][tuning][choir]")
{
    constexpr double sr = 48000.0;
    // Dom7 + Minor, but voice 2 (index 1) is Free: it plays its own pitch and voice 3 (index 2) still
    // sits in slot 2 (the fifth), not slot 1.
    auto make = []() {
        auto p = std::make_unique<EthernautaAudioProcessor>();
        setPlain(*p, "root", 45.0f);
        setPlain(*p, ep::kChoir1ChordParamId, 8.0f);
        setPlain(*p, ep::kChoir2ChordParamId, 1.0f);
        for (int w = 0; w < ep::kNumVoices; ++w) setPlain(*p, voiceId(w, "tuning"), 4.0f);
        setPlain(*p, voiceId(1, "tuning"), 0.0f);
        setPlain(*p, voiceId(1, "pitch"), 60.0f);
        return p;
    };
    CHECK(measureVoice(*make(), 1, sr) == Catch::Approx(midiNoteToHz(60.0)).epsilon(1e-3));
    CHECK(measureVoice(*make(), 2, sr) == Catch::Approx(midiNoteToHz(45.0) * 1.5).epsilon(1e-3));
    CHECK(measureVoice(*make(), 3, sr) == Catch::Approx(midiNoteToHz(45.0) * 1.75).epsilon(1e-3));
}

TEST_CASE("A choir chord does not affect a voice that is not in Choir mode", "[plugin][audio][tuning][choir]")
{
    EthernautaAudioProcessor p;
    setPlain(p, ep::kChoir1ChordParamId, 3.0f); // Supermajor, but voice 2 stays in Free mode
    const double hz = measureVoice(p, 1, 48000.0);
    CHECK(hz == Catch::Approx(midiNoteToHz(static_cast<double>(ep::defaultPitchNote(1)))).epsilon(1e-3));
}

// ---- Chord on/off wiring ----------------------------------------------------------------------------

namespace {
// All six voices in Choir mode with a distinctive own pitch (A3 = 57), so a leftover voice is recognisable.
void allChoirVoices(EthernautaAudioProcessor& p, int chord1, int chord2)
{
    setPlain(p, "root", 45.0f);
    setPlain(p, ep::kChoir1ChordParamId, static_cast<float>(chord1));
    setPlain(p, ep::kChoir2ChordParamId, static_cast<float>(chord2));
    for (int w = 0; w < ep::kNumVoices; ++w) {
        setPlain(p, voiceId(w, "tuning"), 4.0f);
        setPlain(p, voiceId(w, "pitch"), 57.0f);
    }
}
} // namespace

TEST_CASE("Choir 1 off: choir 2 takes voices 0-2 and voices 3-5 play their own pitch",
          "[plugin][audio][choir][toggle]")
{
    constexpr double sr = 48000.0;
    constexpr int kMajor = 0, kMinor = 1;
    // Minor (1, 6/5, 3/2) on voices 0-2; voices 3-5 are in no chord and play A3 (57) with octave ignored.
    const double expected[ep::kNumVoices] = {1.0, 6.0 / 5.0, 3.0 / 2.0, 0.0, 0.0, 0.0};
    for (int v = 0; v < ep::kNumVoices; ++v) {
        EthernautaAudioProcessor p;
        allChoirVoices(p, kMajor, kMinor);
        setPlain(p, "choir1_on", 0.0f);
        setPlain(p, voiceId(v, "octave"), 1.0f);
        const double want = v < 3 ? midiNoteToHz(45.0) * expected[v] * 2.0 : midiNoteToHz(57.0);
        const double hz = measureVoice(p, v, sr);
        INFO("voice " << v + 1 << " measured " << hz);
        CHECK(hz == Catch::Approx(want).epsilon(1e-3));
    }
}

TEST_CASE("A four-note choir 1 with choir 2 off leaves voices 5 and 6 on their own pitch",
          "[plugin][audio][choir][toggle]")
{
    constexpr double sr = 48000.0;
    constexpr int kDom7 = 8, kMajor = 0;
    const double ratio[4] = {1.0, 5.0 / 4.0, 3.0 / 2.0, 7.0 / 4.0};
    for (int v = 0; v < ep::kNumVoices; ++v) {
        EthernautaAudioProcessor p;
        allChoirVoices(p, kDom7, kMajor);
        setPlain(p, "choir2_on", 0.0f);
        const double want = v < 4 ? midiNoteToHz(45.0) * ratio[v] : midiNoteToHz(57.0);
        const double hz = measureVoice(p, v, sr);
        INFO("voice " << v + 1 << " measured " << hz);
        CHECK(hz == Catch::Approx(want).epsilon(1e-3));
    }
}

TEST_CASE("Both chords off: every Choir-tuned voice plays its own pitch", "[plugin][audio][choir][toggle]")
{
    constexpr double sr = 48000.0;
    for (int v = 0; v < ep::kNumVoices; ++v) {
        EthernautaAudioProcessor p;
        allChoirVoices(p, 0, 0);
        setPlain(p, "choir1_on", 0.0f);
        setPlain(p, "choir2_on", 0.0f);
        const double hz = measureVoice(p, v, sr);
        INFO("voice " << v + 1 << " measured " << hz);
        CHECK(hz == Catch::Approx(midiNoteToHz(57.0)).epsilon(1e-3));
    }
}

TEST_CASE("Default toggles (both on) render bit-identically to explicitly setting them on",
          "[plugin][audio][choir][toggle]")
{
    auto renderWith = [](bool touch) {
        EthernautaAudioProcessor p;
        allChoirVoices(p, 6, 1);
        if (touch) {
            setPlain(p, "choir1_on", 1.0f);
            setPlain(p, "choir2_on", 1.0f);
        }
        for (int v = 0; v < ep::kNumVoices; ++v) latch(p, v);
        prepare(p, 48000.0, 512);
        return render(p, 8192, 512).left;
    };
    CHECK(bitEqual(renderWith(true), renderWith(false)));
}

TEST_CASE("A leftover Choir voice has no drift", "[plugin][audio][choir][toggle][drift]")
{
    // With both chords off, drift depth must not reach any Choir-tuned voice: the output equals the
    // zero-drift output exactly.
    auto renderWith = [](float drift) {
        EthernautaAudioProcessor p;
        allChoirVoices(p, 0, 0);
        setPlain(p, "choir1_on", 0.0f);
        setPlain(p, "choir2_on", 0.0f);
        setPlain(p, "choir_drift", drift);
        for (int v = 0; v < ep::kNumVoices; ++v) latch(p, v);
        prepare(p, 48000.0, 512);
        return render(p, 16384, 512).left;
    };
    CHECK(bitEqual(renderWith(6.0f), renderWith(0.0f)));
}

// ---- Choir drift wiring ---------------------------------------------------------------------------

TEST_CASE("Choir drift changes the audio in Choir mode only", "[plugin][audio][tuning][choir][drift]")
{
    constexpr double sr = 48000.0;
    constexpr int total = 48000 * 4;
    for (int mode = 0; mode < 5; ++mode) { // Free, 12-TET, Just, Degree, Choir
        auto renderWith = [&](float drift) {
            EthernautaAudioProcessor p;
            setPlain(p, "choir_drift", drift);
            setPlain(p, voiceId(1, "tuning"), static_cast<float>(mode));
            latch(p, 1);
            prepare(p, sr, 512);
            return render(p, total, 512).left;
        };
        const auto off = renderWith(0.0f);
        const auto on = renderWith(6.0f);
        REQUIRE(rms(off, 4800) > 0.01);
        INFO("tuning mode " << mode);
        if (mode == 4) {
            CHECK_FALSE(bitEqual(on, off));
            // Audible in the waveform, not a rounding-level difference: the drift slips the phase of a
            // 165 Hz tone by a visible fraction of a cycle within seconds.
            float maxDiff = 0.0f;
            for (std::size_t i = 0; i < on.size(); ++i) maxDiff = std::max(maxDiff, std::fabs(on[i] - off[i]));
            CHECK(maxDiff > 0.05f);
        } else {
            CHECK(bitEqual(on, off));
        }
    }
}

TEST_CASE("Choir drift is off by default and renders as before", "[plugin][audio][choir][drift]")
{
    constexpr double sr = 48000.0;
    auto renderChoir = [&](bool touchDrift) {
        EthernautaAudioProcessor p;
        if (touchDrift) setPlain(p, "choir_drift", 0.0f);
        for (int v = 0; v < ep::kNumVoices; ++v) {
            setPlain(p, voiceId(v, "tuning"), 4.0f);
            latch(p, v);
        }
        prepare(p, sr, 512);
        return render(p, 24000, 512).left;
    };
    CHECK(bitEqual(renderChoir(true), renderChoir(false)));
}

TEST_CASE("Drifting Choir output is identical for every block size", "[plugin][audio][determinism][choir][drift]")
{
    const int total = 7 * 4096;
    std::vector<Rendered> results;
    for (const int block : kBlocks) {
        EthernautaAudioProcessor p;
        setPlain(p, "choir_drift", 6.0f);
        for (int v = 0; v < ep::kNumVoices; ++v) {
            setPlain(p, voiceId(v, "tuning"), 4.0f);
            latch(p, v);
        }
        prepare(p, 48000.0, block);
        results.push_back(render(p, total, block));
    }
    REQUIRE(rms(results[0].left, 0) > 0.01);
    for (std::size_t i = 1; i < results.size(); ++i) REQUIRE(bitEqual(results[i].left, results[0].left));
}

TEST_CASE("Leaving Choir mode switches the drift off for that voice", "[plugin][audio][choir][drift]")
{
    // Once the depth smoother has fully snapped to 0 the voice is a plain Free voice again, so its
    // measured frequency is exactly the pitch parameter's (A2 = 110 Hz) rather than a drifting one.
    // Measure only after the snap: the depth decays as 6 * exp(-t / tau) until it is below the
    // smoother's snap epsilon, i.e. t = tau * ln(6 / epsilon) (constants of DroneVoice / ParamSmoother).
    constexpr double sr = 48000.0;
    constexpr double tau = 0.25;      // drift depth smoothing time constant, seconds
    constexpr double snapEps = 1.0e-7; // ParamSmoother::kSnapEpsilon, cents
    const double snapSeconds = tau * std::log(6.0 / snapEps);          // about 4.5 s
    const int settleSamples = static_cast<int>((snapSeconds + 1.0) * sr); // plus 1 s margin
    EthernautaAudioProcessor p;
    setPlain(p, "choir_drift", 6.0f);
    setPlain(p, voiceId(0, "tuning"), 4.0f);
    latch(p, 0);
    prepare(p, sr, 512);
    render(p, 48000, 512);
    setPlain(p, voiceId(0, "tuning"), 0.0f); // Free
    render(p, settleSamples, 512);           // glide finished and depth fully snapped to 0
    const auto out = render(p, 48000, 512);
    // 1e-7 relative is 1.7e-4 cents: a residual drift of 0.001 cent (5.8e-7) would fail.
    CHECK(estimateFrequencyHz(out.left, sr) == Catch::Approx(midiNoteToHz(45.0)).epsilon(1e-7));
}

namespace {
// Six saturating voices (saw / square, maximum gain, aligned phases): loud enough that the tanh master
// stage visibly compresses, which tells "volume after tanh" from "volume before tanh".
void configureLoud(EthernautaAudioProcessor& p)
{
    for (int v = 0; v < ep::kNumVoices; ++v) {
        setPlain(p, voiceId(v, "wave"), v % 2 == 0 ? 1.0f : 2.0f);
        setPlain(p, voiceId(v, "gain"), 6.0f);
        setPlain(p, voiceId(v, "pitch"), 45.0f);
    }
    p.setAllVoicesLatched(true);
}
} // namespace

TEST_CASE("Master gain scales the final output, after the tanh stage", "[plugin][audio][master]")
{
    EthernautaAudioProcessor ref;
    configureLoud(ref);
    prepare(ref, 48000.0, 512);
    const auto refOut = render(ref, 24000, 512);
    REQUIRE(peak(refOut.left) > 0.9f); // saturated: tanh is doing real work

    EthernautaAudioProcessor p;
    configureLoud(p);
    setPlain(p, "master_gain", -6.0f);
    prepare(p, 48000.0, 512);
    const auto out = render(p, 24000, 512);
    const double g = std::pow(10.0, -6.0 / 20.0); // 0.50119, independent of the implementation
    REQUIRE(refOut.left.size() == out.left.size());
    for (std::size_t i = 0; i < out.left.size(); ++i) {
        INFO("sample " << i);
        REQUIRE(static_cast<double>(out.left[i]) == Catch::Approx(static_cast<double>(refOut.left[i]) * g).margin(2e-6));
    }
    CHECK(bitEqual(out.left, out.right)); // every output channel gets the same gain
    CHECK(peak(out.left) <= 1.0f);
}

TEST_CASE("Master gain at its default leaves the output bit-identical to an explicit 0 dB", "[plugin][audio][master]")
{
    EthernautaAudioProcessor a;
    configureLoud(a);
    prepare(a, 48000.0, 512);
    const auto outA = render(a, 12000, 512);

    EthernautaAudioProcessor b;
    configureLoud(b);
    setPlain(b, "master_gain", -20.0f);
    setPlain(b, "master_gain", 0.0f);
    prepare(b, 48000.0, 512);
    const auto outB = render(b, 12000, 512);
    REQUIRE(peak(outA.left) > 0.9f);
    CHECK(bitEqual(outA.left, outB.left));

    // Silence stays exactly silent through the volume stage.
    EthernautaAudioProcessor silent;
    prepare(silent, 48000.0, 512);
    CHECK(peak(render(silent, 4096, 512).left) == 0.0f);
}

TEST_CASE("Master gain at minimum mutes exactly, on both mono and stereo outputs", "[plugin][audio][master]")
{
    {
        // Not vacuous: the same setup without the mute is loud.
        EthernautaAudioProcessor loud;
        configureLoud(loud);
        prepare(loud, 48000.0, 512);
        REQUIRE(peak(render(loud, 8000, 512).left) > 0.5f);
    }
    EthernautaAudioProcessor p;
    configureLoud(p);
    setPlain(p, "master_gain", -60.0f);
    prepare(p, 48000.0, 512);
    const auto out = render(p, 8000, 512);
    CHECK(peak(out.left) == 0.0f);
    CHECK(peak(out.right) == 0.0f);

    EthernautaAudioProcessor mono;
    configureLoud(mono);
    setPlain(mono, "master_gain", -60.0f);
    prepare(mono, 48000.0, 512);
    juce::AudioBuffer<float> buffer(1, 512);
    juce::MidiBuffer midi;
    for (int i = 0; i < 4; ++i) {
        buffer.setSize(1, 512, false, false, true);
        mono.processBlock(buffer, midi);
        CHECK(buffer.getMagnitude(0, 512) == 0.0f);
    }
}

TEST_CASE("Changing the master gain while playing ramps instead of jumping", "[plugin][audio][master][smoothing]")
{
    EthernautaAudioProcessor p;
    configureLoud(p);
    prepare(p, 48000.0, 512);
    render(p, 12000, 512);
    setPlain(p, "master_gain", -60.0f);
    const auto out = render(p, 48000, 512);
    // The first block after the change still carries signal (it is fading, not cut) ...
    CHECK(peak(std::vector<float>(out.left.begin(), out.left.begin() + 64)) > 0.1f);
    // ... and the fade ends on exact silence.
    CHECK(peak(out.left, 48000 - 4096) == 0.0f);
}

TEST_CASE("Output with a non-default master gain is identical for every block size",
          "[plugin][audio][master][determinism]")
{
    const int total = 7 * 4096;
    std::vector<Rendered> results;
    for (const int block : kBlocks) {
        EthernautaAudioProcessor p;
        configureLoud(p);
        setPlain(p, "master_gain", -20.0f);
        prepare(p, 48000.0, block);
        results.push_back(render(p, total, block));
    }
    REQUIRE(rms(results[0].left, 0) > 0.01);
    for (std::size_t i = 1; i < results.size(); ++i) REQUIRE(bitEqual(results[i].left, results[0].left));
}

TEST_CASE("Latch All sounds every voice and unlatching releases to exact silence", "[plugin][audio][latchall]")
{
    EthernautaAudioProcessor p;
    prepare(p, 48000.0, 512);
    CHECK(peak(render(p, 4096, 512).left) == 0.0f); // nothing latched yet

    p.setAllVoicesLatched(true);
    const auto on = render(p, 48000, 512);
    CHECK(rms(on.left, 24000) > 0.05);
    CHECK(bitEqual(on.left, on.right));
    CHECK(peak(on.left) <= 1.0f);

    p.setAllVoicesLatched(false);
    const auto off = render(p, 48000 * 2, 512);
    CHECK(peak(off.left, 48000 * 3 / 2) == 0.0f);
}

TEST_CASE("Latch All renders the same signal as latching each voice by hand", "[plugin][audio][latchall]")
{
    EthernautaAudioProcessor a;
    a.setAllVoicesLatched(true);
    prepare(a, 48000.0, 512);
    const auto outA = render(a, 12000, 512);

    EthernautaAudioProcessor b;
    for (int v = 0; v < ep::kNumVoices; ++v) latch(b, v);
    prepare(b, 48000.0, 512);
    const auto outB = render(b, 12000, 512);
    REQUIRE(rms(outA.left, 6000) > 0.01);
    CHECK(bitEqual(outA.left, outB.left));
}

namespace {
struct VoiceSetup {
    float wave = 0.0f, gain = -12.0f, pitch = 57.0f, tuning = 0.0f, degree = 0.0f, octave = 0.0f, snap = 1.0f;
};

void configureVoice(EthernautaAudioProcessor& p, int v, const VoiceSetup& s)
{
    setPlain(p, voiceId(v, "wave"), s.wave);
    setPlain(p, voiceId(v, "gain"), s.gain);
    setPlain(p, voiceId(v, "pitch"), s.pitch);
    setPlain(p, voiceId(v, "tuning"), s.tuning);
    setPlain(p, voiceId(v, "degree"), s.degree);
    setPlain(p, voiceId(v, "octave"), s.octave);
    setPlain(p, voiceId(v, "snap"), s.snap);
}

// Every linked value differs from the follower's own setup below.
const VoiceSetup kSourceSetup{2.0f, -6.0f, 64.3f, 2.0f, 0.0f, 1.0f, 0.5f}; // square, Just tuning, octave +1
const VoiceSetup kFollowerOwnSetup{1.0f, -18.0f, 52.0f, 0.0f, 3.0f, -1.0f, 1.0f};
} // namespace

TEST_CASE("A linked follower renders exactly like its source's linked values with its own latch",
          "[plugin][audio][link]")
{
    for (const int block : {7, 512}) {
        // Reference: voice 2 plays the source's setup on its own, no link involved.
        EthernautaAudioProcessor ref;
        configureVoice(ref, 1, kSourceSetup);
        latch(ref, 1);
        prepare(ref, 48000.0, block);
        const auto expected = render(ref, 24000, block);
        REQUIRE(rms(expected.left, 12000) > 0.01);

        // Linked: voice 2 has other stored values but follows voice 1; voice 1 itself is silent (unlatched).
        EthernautaAudioProcessor p;
        configureVoice(p, 0, kSourceSetup);
        configureVoice(p, 1, kFollowerOwnSetup);
        setPlain(p, voiceId(1, "link"), 1.0f); // V1
        latch(p, 1);
        prepare(p, 48000.0, block);
        const auto out = render(p, 24000, block);
        INFO("block " << block);
        CHECK(bitEqual(out.left, expected.left));
        CHECK(bitEqual(out.right, expected.right));
    }
}

TEST_CASE("A follower keeps its own latch: the source's latch neither starts nor stops it",
          "[plugin][audio][link]")
{
    // Source latched, follower not: only the source sounds, the follower stays exactly silent when alone.
    EthernautaAudioProcessor a;
    configureVoice(a, 0, kSourceSetup);
    setPlain(a, voiceId(1, "link"), 1.0f);
    latch(a, 0);
    EthernautaAudioProcessor onlySource;
    configureVoice(onlySource, 0, kSourceSetup);
    latch(onlySource, 0);
    prepare(a, 48000.0, 256);
    prepare(onlySource, 48000.0, 256);
    CHECK(bitEqual(render(a, 12000, 256).left, render(onlySource, 12000, 256).left));

    // Follower latched, source not: the follower sounds with the source's values.
    EthernautaAudioProcessor b;
    configureVoice(b, 0, kSourceSetup);
    setPlain(b, voiceId(1, "link"), 1.0f);
    latch(b, 1);
    prepare(b, 48000.0, 256);
    CHECK(rms(render(b, 12000, 256).left, 6000) > 0.01);
}

TEST_CASE("Linking never writes the follower's stored parameters and unlinking restores its own sound",
          "[plugin][audio][link]")
{
    EthernautaAudioProcessor p;
    configureVoice(p, 0, kSourceSetup);
    configureVoice(p, 1, kFollowerOwnSetup);
    latch(p, 1);
    prepare(p, 48000.0, 512);

    setPlain(p, voiceId(1, "link"), 1.0f);
    render(p, 24000, 512);
    // The stored values of the follower are untouched while it is linked.
    CHECK(raw(p, voiceId(1, "wave")) == kFollowerOwnSetup.wave);
    CHECK(raw(p, voiceId(1, "gain")) == Catch::Approx(kFollowerOwnSetup.gain));
    CHECK(raw(p, voiceId(1, "pitch")) == Catch::Approx(kFollowerOwnSetup.pitch));
    CHECK(raw(p, voiceId(1, "tuning")) == kFollowerOwnSetup.tuning);
    CHECK(raw(p, voiceId(1, "degree")) == kFollowerOwnSetup.degree);
    CHECK(raw(p, voiceId(1, "octave")) == kFollowerOwnSetup.octave);
    CHECK(raw(p, voiceId(1, "snap")) == Catch::Approx(kFollowerOwnSetup.snap));

    // Back to None: after the glide and waveform crossfade settle, the voice plays its own setup again.
    setPlain(p, voiceId(1, "link"), 0.0f);
    render(p, 24000, 512);
    const auto unlinked = render(p, 24000, 512);

    EthernautaAudioProcessor own;
    configureVoice(own, 1, kFollowerOwnSetup);
    latch(own, 1);
    prepare(own, 48000.0, 512);
    render(own, 24000, 512);
    const auto expected = render(own, 24000, 512);
    CHECK(estimateFrequencyHz(unlinked.left, 48000.0) == Catch::Approx(estimateFrequencyHz(expected.left, 48000.0)).epsilon(1e-3));
    CHECK(rms(unlinked.left) == Catch::Approx(rms(expected.left)).epsilon(1e-2));
    CHECK(crestFactor(unlinked.left) == Catch::Approx(crestFactor(expected.left)).epsilon(1e-2));
}

TEST_CASE("An ignored link (self or chained) leaves the voice on its own values", "[plugin][audio][link]")
{
    auto renderOwn = [](int selfLinkVoice, bool chain) {
        EthernautaAudioProcessor p;
        configureVoice(p, 1, kFollowerOwnSetup);
        configureVoice(p, 0, kSourceSetup);
        latch(p, 1);
        if (selfLinkVoice >= 0) setPlain(p, voiceId(selfLinkVoice, "link"), static_cast<float>(selfLinkVoice + 1));
        if (chain) {
            setPlain(p, voiceId(1, "link"), 1.0f); // voice 2 follows voice 1 ...
            setPlain(p, voiceId(0, "link"), 3.0f); // ... which follows voice 3: the chain is ignored
        }
        prepare(p, 48000.0, 512);
        return render(p, 12000, 512);
    };
    EthernautaAudioProcessor base;
    configureVoice(base, 1, kFollowerOwnSetup);
    configureVoice(base, 0, kSourceSetup);
    latch(base, 1);
    prepare(base, 48000.0, 512);
    const auto expected = render(base, 12000, 512);
    REQUIRE(rms(expected.left, 6000) > 0.01);
    CHECK(bitEqual(renderOwn(1, false).left, expected.left)); // voice 2 selects V2
    CHECK(bitEqual(renderOwn(-1, true).left, expected.left)); // voice 2 -> voice 1 -> voice 3
}

TEST_CASE("Linked output is identical for every block size", "[plugin][audio][link][determinism]")
{
    std::vector<Rendered> results;
    for (const int block : kBlocks) {
        EthernautaAudioProcessor p;
        configureVoice(p, 0, kSourceSetup);
        configureVoice(p, 1, kFollowerOwnSetup);
        setPlain(p, voiceId(1, "link"), 1.0f);
        latch(p, 0);
        latch(p, 1);
        prepare(p, 48000.0, block);
        results.push_back(render(p, 8192, block));
    }
    REQUIRE(rms(results[0].left, 4096) > 0.01);
    for (std::size_t i = 1; i < results.size(); ++i) REQUIRE(bitEqual(results[i].left, results[0].left));
}

// ---- Chord Tone wiring --------------------------------------------------------------------------------

namespace {
constexpr float kChordToneMode = 5.0f;

// Voice `v` as a Chord Tone voice on `chordChoice` (0 = choir 1, 1 = choir 2) and `note` (0 = root).
void makeChordTone(EthernautaAudioProcessor& p, int v, int chordChoice, int note, int octave = 0)
{
    setPlain(p, voiceId(v, "tuning"), kChordToneMode);
    setPlain(p, voiceId(v, "tonechord"), static_cast<float>(chordChoice));
    setPlain(p, voiceId(v, "tonenote"), static_cast<float>(note));
    setPlain(p, voiceId(v, "octave"), static_cast<float>(octave));
    setPlain(p, voiceId(v, "pitch"), 80.0f); // must be ignored in Chord Tone mode
}
} // namespace

TEST_CASE("A free voice follows choir 1 note 2 and choir 2 note 3, shifted by octaves",
          "[plugin][audio][tone]")
{
    constexpr double sr = 48000.0;
    const double root = midiNoteToHz(45.0);
    // Choir 1 = Minor (1, 6/5, 3/2); choir 2 = Dom7 (1, 5/4, 3/2, 7/4).
    struct Case {
        int chordChoice, note, octave;
        double ratio;
    };
    const Case cases[] = {{0, 1, 0, 6.0 / 5.0}, {0, 1, 1, 12.0 / 5.0}, {1, 2, -1, 3.0 / 4.0},
                          {1, 2, 0, 3.0 / 2.0}, {1, 3, 2, 7.0},         {0, 0, 0, 1.0}};
    for (const auto& c : cases) {
        for (const int v : {0, 3, 5}) { // any voice number: the slot of a free voice is irrelevant
            EthernautaAudioProcessor p;
            setPlain(p, "root", 45.0f);
            setPlain(p, ep::kChoir1ChordParamId, 1.0f);
            setPlain(p, ep::kChoir2ChordParamId, 8.0f);
            makeChordTone(p, v, c.chordChoice, c.note, c.octave);
            const double hz = measureVoice(p, v, sr);
            INFO("voice " << v + 1 << " chord " << c.chordChoice + 1 << " note " << c.note + 1 << " octave " << c.octave
                          << " measured " << hz);
            CHECK(hz == Catch::Approx(root * c.ratio).epsilon(1e-3));
        }
    }
}

TEST_CASE("A Chord Tone voice retunes when its chord's type changes", "[plugin][audio][tone]")
{
    constexpr double sr = 48000.0;
    EthernautaAudioProcessor p;
    setPlain(p, "root", 45.0f);
    setPlain(p, ep::kChoir1ChordParamId, 0.0f); // Major: 5/4
    makeChordTone(p, 4, 0, 1);
    latch(p, 4);
    prepare(p, sr, 512);
    const auto before = render(p, 48000, 512);
    CHECK(estimateFrequencyHz(before.left, sr, 4800) == Catch::Approx(midiNoteToHz(45.0) * 5.0 / 4.0).epsilon(1e-3));

    setPlain(p, ep::kChoir1ChordParamId, 1.0f); // Minor: 6/5, reached by the usual glide
    const auto after = render(p, 48000, 512);
    CHECK(estimateFrequencyHz(after.left, sr, 24000) == Catch::Approx(midiNoteToHz(45.0) * 6.0 / 5.0).epsilon(1e-3));
}

TEST_CASE("A Chord Tone voice keeps sounding its chord note when that chord is switched off",
          "[plugin][audio][tone][choir][toggle]")
{
    constexpr double sr = 48000.0;
    for (const bool choir1Off : {false, true}) {
        EthernautaAudioProcessor p;
        setPlain(p, "root", 45.0f);
        setPlain(p, ep::kChoir1ChordParamId, 0.0f);
        setPlain(p, "choir1_on", choir1Off ? 0.0f : 1.0f);
        setPlain(p, "choir2_on", 0.0f);
        makeChordTone(p, 5, 0, 2); // note 3 of choir 1 = 3/2
        const double hz = measureVoice(p, 5, sr);
        INFO("choir 1 off: " << choir1Off << " measured " << hz);
        CHECK(hz == Catch::Approx(midiNoteToHz(45.0) * 1.5).epsilon(1e-3));
    }
    // And it is audible, not just correctly pitched.
    EthernautaAudioProcessor p;
    setPlain(p, "choir1_on", 0.0f);
    makeChordTone(p, 0, 0, 1);
    latch(p, 0);
    prepare(p, sr, 512);
    CHECK(rms(render(p, 24000, 512).left, 12000) > 0.01);
}

TEST_CASE("A note beyond a triad's size resolves to the root", "[plugin][audio][tone]")
{
    EthernautaAudioProcessor p;
    setPlain(p, "root", 45.0f);
    setPlain(p, ep::kChoir1ChordParamId, 0.0f); // Major, 3 notes
    makeChordTone(p, 2, 0, 3);                  // Note 4
    CHECK(measureVoice(p, 2, 48000.0) == Catch::Approx(midiNoteToHz(45.0)).epsilon(1e-3));
}

TEST_CASE("Chord Tone voices do not drift", "[plugin][audio][tone][drift]")
{
    auto renderTone = [](float driftCents) {
        EthernautaAudioProcessor p;
        setPlain(p, "choir_drift", driftCents);
        makeChordTone(p, 1, 0, 1);
        latch(p, 1);
        prepare(p, 48000.0, 512);
        return render(p, 48000, 512);
    };
    const auto off = renderTone(0.0f);
    const auto on = renderTone(6.0f);
    REQUIRE(rms(off.left, 12000) > 0.01);
    CHECK(bitEqual(on.left, off.left));
}

TEST_CASE("A Chord Tone voice does not take part in the chord slots and leaves Choir voices alone",
          "[plugin][audio][tone][choir]")
{
    constexpr double sr = 48000.0;
    const double root = midiNoteToHz(45.0);
    // Voice 2 (a slot of choir 1, member 1 = 5/4) is a Chord Tone voice on the root; voice 3 stays a Choir voice.
    EthernautaAudioProcessor p;
    setPlain(p, "root", 45.0f);
    setPlain(p, voiceId(2, "tuning"), 4.0f);
    makeChordTone(p, 1, 0, 0);
    CHECK(measureVoice(p, 1, sr) == Catch::Approx(root).epsilon(1e-3));
    EthernautaAudioProcessor q;
    setPlain(q, "root", 45.0f);
    setPlain(q, voiceId(2, "tuning"), 4.0f);
    makeChordTone(q, 1, 0, 0);
    CHECK(measureVoice(q, 2, sr) == Catch::Approx(root * 1.5).epsilon(1e-3)); // positional slot, unchanged
}

TEST_CASE("A follower of a Chord Tone voice plays the same note as its source", "[plugin][audio][tone][link]")
{
    for (const int block : {7, 512}) {
        // Reference: voice 2 is the Chord Tone voice on its own (choir 2, note 3, octave +1), nothing linked.
        EthernautaAudioProcessor ref;
        setPlain(ref, ep::kChoir2ChordParamId, 8.0f); // Dom7
        makeChordTone(ref, 1, 1, 2, 1);
        latch(ref, 1);
        prepare(ref, 48000.0, block);
        const auto expected = render(ref, 24000, block);
        REQUIRE(rms(expected.left, 12000) > 0.01);

        // Linked: voice 2 has its own Free setup and a different chord/note stored but follows voice 1.
        EthernautaAudioProcessor p;
        setPlain(p, ep::kChoir2ChordParamId, 8.0f);
        makeChordTone(p, 0, 1, 2, 1);
        setPlain(p, voiceId(1, "tuning"), 0.0f);
        setPlain(p, voiceId(1, "tonechord"), 0.0f);
        setPlain(p, voiceId(1, "tonenote"), 3.0f);
        setPlain(p, voiceId(1, "link"), 1.0f);
        latch(p, 1);
        prepare(p, 48000.0, block);
        const auto out = render(p, 24000, block);
        INFO("block " << block);
        // The source voice's waveform/gain differ from nothing here: both use the default setup, so the
        // follower is bit-identical to the reference if (and only if) it copies tuning, chord and note.
        CHECK(bitEqual(out.left, expected.left));

        // Measured frequency too: Dom7 note 3 = 3/2, octave +1.
        EthernautaAudioProcessor m;
        setPlain(m, ep::kChoir2ChordParamId, 8.0f);
        makeChordTone(m, 0, 1, 2, 1);
        setPlain(m, voiceId(1, "link"), 1.0f);
        CHECK(measureVoice(m, 1, 48000.0) == Catch::Approx(midiNoteToHz(45.0) * 3.0).epsilon(1e-3));
    }
}

TEST_CASE("Chord Tone output is identical for every block size", "[plugin][audio][tone][determinism]")
{
    std::vector<Rendered> results;
    for (const int block : kBlocks) {
        EthernautaAudioProcessor p;
        setPlain(p, ep::kChoir1ChordParamId, 6.0f);
        makeChordTone(p, 3, 0, 3, -1);
        latch(p, 3);
        prepare(p, 48000.0, block);
        results.push_back(render(p, 20000, block));
    }
    for (std::size_t i = 1; i < results.size(); ++i) REQUIRE(bitEqual(results[i].left, results[0].left));
}

// ---- Per-chord root wiring ----------------------------------------------------------------------------

namespace {
// Six Choir voices (Maj7 + Minor), or six Chord Tone voices on alternating chords and notes, global root `root`.
void setupChordRootVoices(EthernautaAudioProcessor& p, bool chordTone, float root)
{
    setPlain(p, "root", root);
    setPlain(p, ep::kChoir1ChordParamId, 6.0f); // Maj7
    setPlain(p, ep::kChoir2ChordParamId, 1.0f); // Minor
    for (int v = 0; v < ep::kNumVoices; ++v) {
        if (chordTone) {
            makeChordTone(p, v, v % 2, 1 + v % 3);
        } else {
            setPlain(p, voiceId(v, "tuning"), 4.0f);
            setPlain(p, voiceId(v, "pitch"), 57.0f);
        }
    }
}

void setAllChoir(EthernautaAudioProcessor& p)
{
    for (int w = 0; w < ep::kNumVoices; ++w) setPlain(p, voiceId(w, "tuning"), 4.0f);
}
} // namespace

TEST_CASE("Default chord roots render bit-identically to an explicit Follow, in Choir and Chord Tone modes",
          "[plugin][audio][chordroot]")
{
    for (const bool chordTone : {false, true}) {
        auto renderWith = [&](bool touch) {
            EthernautaAudioProcessor p;
            setupChordRootVoices(p, chordTone, 50.0f);
            if (touch) {
                setPlain(p, "choir1_root", 11.0f);
                setPlain(p, "choir2_root", 11.0f);
            }
            for (int v = 0; v < ep::kNumVoices; ++v) latch(p, v);
            prepare(p, 48000.0, 512);
            return render(p, 8192, 512).left;
        };
        const auto reference = renderWith(false);
        REQUIRE(rms(reference, 4096) > 0.01);
        INFO((chordTone ? "Chord Tone" : "Choir"));
        CHECK(bitEqual(renderWith(true), reference));
    }
}

TEST_CASE("Two chords sound on two roots: chord 1 follows A2, chord 2 sits on E3", "[plugin][audio][chordroot]")
{
    constexpr double sr = 48000.0;
    const double a2 = midiNoteToHz(45.0);
    const double e3 = midiNoteToHz(52.0);
    // Major + Minor triads: voices 0-2 are chord 1 (Follow), voices 3-5 are chord 2 (root E3).
    const struct {
        int voice;
        double expected;
    } cases[] = {{0, a2},          {1, a2 * 5.0 / 4.0},  {2, a2 * 3.0 / 2.0},
                 {3, e3},          {4, e3 * 6.0 / 5.0},  {5, e3 * 3.0 / 2.0}};
    for (const auto& c : cases) {
        EthernautaAudioProcessor p;
        setPlain(p, "root", 45.0f);
        setPlain(p, ep::kChoir1ChordParamId, 0.0f);
        setPlain(p, ep::kChoir2ChordParamId, 1.0f);
        setPlain(p, "choir2_root", 52.0f);
        setAllChoir(p);
        const double hz = measureVoice(p, c.voice, sr);
        INFO("voice " << c.voice + 1 << " measured " << hz);
        CHECK(hz == Catch::Approx(c.expected).epsilon(1e-3));
    }
}

TEST_CASE("A Chord Tone voice on a switched-off chord sounds from that chord's own root",
          "[plugin][audio][chordroot][tone]")
{
    EthernautaAudioProcessor p;
    setPlain(p, "root", 45.0f);
    setPlain(p, ep::kChoir2ChordParamId, 0.0f); // Major: note 3 is 3/2
    setPlain(p, "choir2_on", 0.0f);
    setPlain(p, "choir2_root", 52.0f);
    makeChordTone(p, 2, 1, 2);
    CHECK(measureVoice(p, 2, 48000.0) == Catch::Approx(midiNoteToHz(52.0) * 3.0 / 2.0).epsilon(1e-3));
}

TEST_CASE("An explicit chord root stays put when the global root moves; a Follow chord moves",
          "[plugin][audio][chordroot]")
{
    constexpr double sr = 48000.0;
    for (const float globalRoot : {45.0f, 50.0f, 38.0f}) {
        INFO("global root " << globalRoot);
        EthernautaAudioProcessor p;
        setPlain(p, "root", globalRoot);
        setPlain(p, "choir2_root", 52.0f);
        setAllChoir(p);
        CHECK(measureVoice(p, 0, sr) == Catch::Approx(midiNoteToHz(globalRoot)).epsilon(1e-3)); // chord 1: Follow
        EthernautaAudioProcessor q;
        setPlain(q, "root", globalRoot);
        setPlain(q, "choir2_root", 52.0f);
        setAllChoir(q);
        CHECK(measureVoice(q, 3, sr) == Catch::Approx(midiNoteToHz(52.0)).epsilon(1e-3)); // chord 2: absolute
    }
}

TEST_CASE("A follower of a Choir voice uses the same global chord roots as an unlinked Choir voice",
          "[plugin][audio][chordroot][link]")
{
    constexpr double sr = 48000.0;
    // Voice 4 (index 3) is chord 2's first member. Linked to voice 1 it copies the Choir tuning, but the chord
    // roots are global: it must sound exactly like voice 4 set to Choir itself, on chord 2's root (E3).
    EthernautaAudioProcessor own;
    setPlain(own, "root", 45.0f);
    setPlain(own, "choir2_root", 52.0f);
    setPlain(own, voiceId(3, "tuning"), 4.0f);
    latch(own, 3);
    prepare(own, sr, 512);
    const auto expected = render(own, 24000, 512);
    REQUIRE(rms(expected.left, 12000) > 0.01);

    EthernautaAudioProcessor linked;
    setPlain(linked, "root", 45.0f);
    setPlain(linked, "choir2_root", 52.0f);
    setPlain(linked, voiceId(0, "tuning"), 4.0f); // the source, unlatched
    setPlain(linked, voiceId(3, "pitch"), 80.0f); // its own pitch is not used while linked
    setPlain(linked, voiceId(3, "link"), 1.0f);   // V1
    latch(linked, 3);
    prepare(linked, sr, 512);
    const auto out = render(linked, 24000, 512);
    CHECK(bitEqual(out.left, expected.left));
    CHECK(estimateFrequencyHz(out.left, sr, 4800) == Catch::Approx(midiNoteToHz(52.0)).epsilon(1e-3));
}

TEST_CASE("Output with chord roots set is identical for every block size", "[plugin][audio][chordroot][determinism]")
{
    for (const bool chordTone : {false, true}) {
        std::vector<Rendered> results;
        for (const int block : kBlocks) {
            EthernautaAudioProcessor p;
            setupChordRootVoices(p, chordTone, 45.0f);
            setPlain(p, "choir1_root", 40.0f);
            setPlain(p, "choir2_root", 57.0f);
            for (int v = 0; v < ep::kNumVoices; ++v) latch(p, v);
            prepare(p, 48000.0, block);
            auto first = render(p, 10000, block);
            setPlain(p, "choir2_root", 11.0f); // a change between renders lands on the same sample for every block size
            const auto second = render(p, 10000, block);
            first.left.insert(first.left.end(), second.left.begin(), second.left.end());
            results.push_back(std::move(first));
        }
        REQUIRE(rms(results[0].left, 4800) > 0.01);
        INFO((chordTone ? "Chord Tone" : "Choir"));
        for (std::size_t i = 1; i < results.size(); ++i) REQUIRE(bitEqual(results[i].left, results[0].left));
    }
}
