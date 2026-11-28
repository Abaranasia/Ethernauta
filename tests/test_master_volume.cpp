#include <ethernauta/MasterVolume.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "TestUtils.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

using ethernauta::MasterVolume;

namespace {
// Deterministic non-trivial signal inside [-1, 1] (a sum of two incommensurate sines).
std::vector<float> testSignal(std::size_t n)
{
    std::vector<float> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i);
        x[i] = static_cast<float>(0.6 * std::sin(0.037 * t) + 0.39 * std::sin(0.211 * t + 1.0));
    }
    return x;
}

bool bitEqual(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

void processInBlocks(MasterVolume& mv, std::vector<float>& x, std::size_t block)
{
    for (std::size_t done = 0; done < x.size();) {
        const std::size_t n = std::min(block, x.size() - done);
        mv.process(x.data() + done, static_cast<int>(n));
        done += n;
    }
}
} // namespace

TEST_CASE("Master volume at 0 dB is bit-identical to its input", "[master_volume]")
{
    for (const double sr : testutil::kRates) {
        MasterVolume mv;
        mv.prepare(sr);
        mv.setGainDb(0.0f);
        mv.snap();
        const auto in = testSignal(20000);
        auto out = in;
        processInBlocks(mv, out, 333);
        INFO("sr " << sr);
        CHECK(bitEqual(in, out));
    }
}

TEST_CASE("A default-constructed master volume is unity and never perturbs the signal", "[master_volume]")
{
    // No prepare, no setGainDb: the default state must already be exact unity.
    MasterVolume mv;
    const auto in = testSignal(5000);
    auto out = in;
    mv.process(out.data(), static_cast<int>(out.size()));
    CHECK(bitEqual(in, out));
}

TEST_CASE("Master volume reaches exact unity after a ramp up from a lower setting", "[master_volume]")
{
    MasterVolume mv;
    mv.prepare(48000.0);
    mv.setGainDb(-20.0f);
    mv.snap();
    mv.setGainDb(0.0f);
    std::vector<float> warm(48000, 0.5f); // 1 s, much longer than the 20 ms smoothing
    mv.process(warm.data(), static_cast<int>(warm.size()));
    const auto in = testSignal(4000);
    auto out = in;
    mv.process(out.data(), static_cast<int>(out.size()));
    CHECK(bitEqual(in, out)); // the smoother settled exactly on 1.0, not just close to it
}

TEST_CASE("Master volume of -6.0206 dB halves the amplitude", "[master_volume]")
{
    // 10^(-6.0206 / 20), computed here independently of the implementation; 2^-1 is -6.02060 dB.
    const double expected = std::pow(10.0, -6.0206 / 20.0);
    REQUIRE(expected == Catch::Approx(0.5).epsilon(1e-5));
    MasterVolume mv;
    mv.prepare(48000.0);
    mv.setGainDb(-6.0206f);
    mv.snap();
    const auto in = testSignal(10000);
    auto out = in;
    mv.process(out.data(), static_cast<int>(out.size()));
    for (std::size_t i = 0; i < in.size(); ++i) {
        INFO("sample " << i);
        CHECK(static_cast<double>(out[i]) == Catch::Approx(static_cast<double>(in[i]) * expected).margin(1e-6));
        CHECK(static_cast<double>(out[i]) == Catch::Approx(static_cast<double>(in[i]) * 0.5).margin(1e-4));
    }
}

TEST_CASE("Master volume at or below -60 dB is exactly muted", "[master_volume]")
{
    for (const float db : {-60.0f, -60.1f, -100.0f, -std::numeric_limits<float>::infinity()}) {
        MasterVolume mv;
        mv.prepare(48000.0);
        mv.setGainDb(db);
        mv.snap();
        auto out = testSignal(2000);
        mv.process(out.data(), static_cast<int>(out.size()));
        INFO("db " << db);
        CHECK(testutil::peak(out) == 0.0f);
    }
}

TEST_CASE("Master volume fades to exact silence after a drop to -60 dB", "[master_volume]")
{
    MasterVolume mv;
    mv.prepare(48000.0);
    mv.setGainDb(-60.0f); // no snap: the ramp must end on exactly 0, not on a tiny residue
    std::vector<float> x(48000, 1.0f);
    mv.process(x.data(), static_cast<int>(x.size()));
    CHECK(x.back() == 0.0f);
    CHECK(x.front() > 0.9f); // it ramps, it does not jump
}

TEST_CASE("Master volume keeps a bounded signal bounded at every setting", "[master_volume]")
{
    const auto in = testSignal(8000);
    REQUIRE(testutil::peak(in) <= 1.0f);
    for (float db = -60.0f; db <= 0.0f; db += 0.5f) {
        MasterVolume mv;
        mv.prepare(44100.0);
        mv.setGainDb(db);
        mv.snap();
        auto out = in;
        mv.process(out.data(), static_cast<int>(out.size()));
        INFO("db " << db);
        CHECK(testutil::allFinite(out));
        CHECK(testutil::peak(out) <= testutil::peak(in));
    }
}

TEST_CASE("Master volume never boosts: settings above 0 dB behave as 0 dB", "[master_volume]")
{
    MasterVolume mv;
    mv.prepare(48000.0);
    mv.setGainDb(12.0f);
    mv.snap();
    const auto in = testSignal(3000);
    auto out = in;
    mv.process(out.data(), static_cast<int>(out.size()));
    CHECK(bitEqual(in, out));
}

TEST_CASE("Master volume maps silence to exact silence", "[master_volume]")
{
    for (const float db : {0.0f, -3.0f, -45.0f, -60.0f}) {
        MasterVolume mv;
        mv.prepare(48000.0);
        mv.setGainDb(db);
        mv.snap();
        std::vector<float> zeros(1000, 0.0f);
        mv.process(zeros.data(), static_cast<int>(zeros.size()));
        INFO("db " << db);
        CHECK(testutil::peak(zeros) == 0.0f);
    }
}

TEST_CASE("Master volume output is identical for every block size, including a mid-stream change",
          "[master_volume][determinism]")
{
    const auto in = testSignal(9000);
    std::vector<std::vector<float>> results;
    for (const std::size_t block : {std::size_t{1}, std::size_t{7}, std::size_t{512}, std::size_t{4500}}) {
        MasterVolume mv;
        mv.prepare(48000.0);
        mv.setGainDb(-3.0f);
        mv.snap();
        // The target changes after sample 4500; every block size is applied to each half separately.
        std::vector<float> first(in.begin(), in.begin() + 4500);
        std::vector<float> second(in.begin() + 4500, in.end());
        processInBlocks(mv, first, block);
        mv.setGainDb(-30.0f);
        processInBlocks(mv, second, block);
        first.insert(first.end(), second.begin(), second.end());
        results.push_back(first);
    }
    REQUIRE(!bitEqual(results[0], in)); // not vacuous
    for (std::size_t i = 1; i < results.size(); ++i) CHECK(bitEqual(results[i], results[0]));
}

TEST_CASE("A gain change ramps smoothly with no step above a small bound per sample", "[master_volume][smoothing]")
{
    for (const double sr : testutil::kRates) {
        MasterVolume mv;
        mv.prepare(sr);
        mv.setGainDb(0.0f);
        mv.snap();
        mv.setGainDb(-60.0f);
        std::vector<float> g(static_cast<std::size_t>(sr), 1.0f); // constant input exposes the gain itself
        mv.process(g.data(), static_cast<int>(g.size()));
        // One-pole with a 20 ms constant: the largest per-sample change is the first one, about
        // 1 / (0.020 * sr) of the distance (1.0 here). Allow twice that.
        const double bound = 2.0 / (0.020 * sr);
        float maxStep = std::fabs(g[0] - 1.0f);
        for (std::size_t i = 1; i < g.size(); ++i) maxStep = std::max(maxStep, std::fabs(g[i] - g[i - 1]));
        INFO("sr " << sr << " max step " << maxStep << " bound " << bound);
        CHECK(static_cast<double>(maxStep) < bound);
        CHECK(maxStep > 0.0f);
        // And it decreases monotonically (no overshoot or ripple).
        for (std::size_t i = 1; i < g.size(); ++i) CHECK(g[i] <= g[i - 1]);
    }
}

TEST_CASE("Master volume time constant is about 20 ms", "[master_volume][smoothing]")
{
    MasterVolume mv;
    mv.prepare(48000.0);
    mv.setGainDb(0.0f);
    mv.snap();
    mv.setGainDb(-60.0f); // target 0
    std::vector<float> g(960, 1.0f); // one time constant = 0.020 * 48000 samples
    mv.process(g.data(), static_cast<int>(g.size()));
    // After one time constant the gain has fallen to exp(-1) = 0.3679.
    CHECK(static_cast<double>(g.back()) == Catch::Approx(std::exp(-1.0)).epsilon(0.01));
}

TEST_CASE("Master volume handles NaN and infinite dB safely", "[master_volume][robustness]")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const auto in = testSignal(2000);

    // NaN is ignored: the previous setting stays in force (a glitching host value must not mute or boost).
    {
        MasterVolume mv;
        mv.prepare(48000.0);
        mv.setGainDb(-6.0206f);
        mv.snap();
        mv.setGainDb(nan);
        auto out = in;
        mv.process(out.data(), static_cast<int>(out.size()));
        CHECK(testutil::allFinite(out));
        for (std::size_t i = 0; i < in.size(); ++i)
            CHECK(static_cast<double>(out[i]) == Catch::Approx(static_cast<double>(in[i]) * 0.5).margin(1e-4));
    }
    // +inf clamps to 0 dB (unity), -inf mutes.
    {
        MasterVolume mv;
        mv.prepare(48000.0);
        mv.setGainDb(inf);
        mv.snap();
        auto out = in;
        mv.process(out.data(), static_cast<int>(out.size()));
        CHECK(bitEqual(in, out));
    }
    {
        MasterVolume mv;
        mv.prepare(48000.0);
        mv.setGainDb(-inf);
        mv.snap();
        auto out = in;
        mv.process(out.data(), static_cast<int>(out.size()));
        CHECK(testutil::peak(out) == 0.0f);
    }
}
