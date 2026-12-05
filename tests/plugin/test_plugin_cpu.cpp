#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "PluginTestUtils.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <limits>

using namespace plugintest;
namespace ep = ethernauta::plugin;

// CPU budget guard for the audio thread: real-time factor = processBlock wall-clock time / audio time
// rendered. It only catches gross regressions (an accidental per-sample allocation, lock, log/pow or
// O(n^2) loop), so the limit is ~10x the best value measured on the development machine.
//
// Worst-case-ish configuration, chosen from the per-sample cost in DroneVoice::process:
//  - all 6 voices latched, saw/square waveforms (PolyBLEP corrections in Oscillator);
//  - Choir tuning on voices 1-5 with both chords on (Dom7 + Sus2, so the chords fill the voices in order)
//    and choir drift at its maximum: with a non-zero drift depth every sample runs the drift LFO, the depth
//    smoother and a retune (exp2) of the oscillator, the most expensive per-sample path of a voice;
//  - voice 6 on Chord Tone tuning (a free voice that follows a chord note, no drift);
//  - voice 4 linked to voice 1 (cheap: resolves its settings from the source voice);
//  - glide kept active: the root alternates between two notes every few blocks, so the voices keep
//    gliding (log2/exp2 per sample) instead of settling to a fixed frequency. The parameter writes happen
//    outside the timed region.
// Real-time factor is measured with std::chrono::steady_clock around processBlock calls only. The minimum
// of several repeats after a warm-up is used, which removes most scheduler noise on shared CI runners.
//
// Only optimized builds measure: Debug and sanitizer builds are far slower and would be meaningless/flaky.
#ifdef NDEBUG // helpers only exist where they are used (no unused-function warnings in Debug)
namespace {
// Best measured on the dev machine (Release, MSVC, 48 kHz): 0.0113 at block 64, 0.0109 at block 256. The
// limit is ~10x that and stays well below 0.5 (half a core).
constexpr double kMaxRealTimeFactor = 0.11;

constexpr double kSampleRate = 48000.0;
constexpr int kSecondsPerRun = 4;
constexpr int kRepeats = 5;
constexpr int kBlocksPerRootFlip = 8;

void configureWorstCase(EthernautaAudioProcessor& p)
{
    for (int v = 0; v < ep::kNumVoices; ++v) {
        setPlain(p, voiceId(v, "latch"), 1.0f);
        setPlain(p, voiceId(v, "wave"), (v % 2 == 0) ? 1.0f : 2.0f); // Saw, Square: PolyBLEP
        setPlain(p, voiceId(v, "tuning"), v < ep::kNumVoices - 1 ? 4.0f : 5.0f); // Choir, last voice Chord Tone
    }
    setPlain(p, voiceId(ep::kNumVoices - 1, "tonenote"), 2.0f); // Note 3 of Chord 1
    setPlain(p, voiceId(3, "link"), 1.0f); // voice 4 follows V1
    setPlain(p, "choir1_chord", 8.0f); // Dom7 (4 notes)
    setPlain(p, "choir2_chord", 4.0f); // Sus2 (3 notes)
    setPlain(p, "choir1_on", 1.0f);
    setPlain(p, "choir2_on", 1.0f);
    setPlain(p, "choir_drift", ep::kChoirDriftMaxCents);
    setPlain(p, "snap_hysteresis", 10.0f);
}

// Renders kSecondsPerRun seconds in blocks of `block` and returns the seconds spent inside processBlock.
double timedRun(EthernautaAudioProcessor& p, int block, int rootFlipBase)
{
    using Clock = std::chrono::steady_clock;
    juce::AudioBuffer<float> buffer(2, block);
    juce::MidiBuffer midi;
    const int totalBlocks = static_cast<int>(kSampleRate) * kSecondsPerRun / block;
    Clock::duration spent{};
    for (int b = 0; b < totalBlocks; ++b) {
        if (b % kBlocksPerRootFlip == 0)
            setPlain(p, "root", ((b / kBlocksPerRootFlip + rootFlipBase) % 2 == 0) ? 45.0f : 50.0f);
        const auto t0 = Clock::now();
        p.processBlock(buffer, midi);
        spent += Clock::now() - t0;
    }
    return std::chrono::duration<double>(spent).count();
}
} // namespace
#endif

TEST_CASE("Audio thread stays within a CPU budget (Release only)", "[plugin][cpu]")
{
#ifndef NDEBUG
    SKIP("CPU budget test measures optimized builds only (NDEBUG is not defined)");
#else
    const int block = GENERATE(64, 256);
    EthernautaAudioProcessor p;
    configureWorstCase(p);
    prepare(p, kSampleRate, block);

    // Warm-up: let the gates open, the smoothers settle and the caches fill.
    (void)timedRun(p, block, 0);

    double best = std::numeric_limits<double>::max();
    for (int r = 0; r < kRepeats; ++r)
        best = std::min(best, timedRun(p, block, r));

    const double factor = best / static_cast<double>(kSecondsPerRun);
    std::cout << "[cpu] block " << block << ": best real-time factor " << factor << " over " << kRepeats
              << " runs of " << kSecondsPerRun << " s at " << kSampleRate << " Hz (limit " << kMaxRealTimeFactor
              << ")\n";
    INFO("block " << block << ", best real-time factor " << factor << ", limit " << kMaxRealTimeFactor);
    CHECK(factor < kMaxRealTimeFactor);
#endif
}
