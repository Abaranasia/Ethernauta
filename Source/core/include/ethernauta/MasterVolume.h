#pragma once
#include <ethernauta/ParamSmoother.h>
#include <ethernauta/VoiceParams.h>

#include <cmath>

namespace ethernauta {

// Master level range in dB. The floor is the core's mute floor (kMinGainDb: at or below it the gain is
// exactly 0); the ceiling is 0 dB on purpose: the volume sits AFTER the tanh master stage, so with no
// boost the output stays within [-1, 1] at every setting.
inline constexpr float kMasterMinDb = kMinGainDb;
inline constexpr float kMasterMaxDb = 0.0f;
// Smoothing time constant of the gain (one-pole), in seconds.
inline constexpr double kMasterSmoothSeconds = 0.020;

// Smoothed master volume, applied in place to a mono buffer after MasterStage. Real-time safe: no
// allocation, locks or exceptions; the state is one ParamSmoother.
//
// Unity is exact: the default state and 0 dB give a linear gain of exactly 1.0f (10^0 = 1; the smoother
// snaps onto its target), and x * 1.0f is bit-exact, so the signal is never perturbed at the default
// setting. Silence stays exactly 0 for every finite gain. One gain value is consumed per sample, so the
// result is independent of the block size.
//
// Input handling: NaN is ignored (the previous target stays, so a glitching host value neither mutes
// nor boosts); +inf and anything above kMasterMaxDb clamp to 0 dB; -inf and anything at or below
// kMasterMinDb mute exactly.
class MasterVolume {
public:
    MasterVolume() noexcept { smoother_.snapTo(1.0f); } // unity from the start, even before prepare()

    void prepare(double sampleRate) noexcept
    {
        smoother_.prepare(sampleRate, kMasterSmoothSeconds);
        snap();
    }

    void setGainDb(float db) noexcept
    {
        if (std::isnan(db)) return;
        if (db > kMasterMaxDb) db = kMasterMaxDb;
        smoother_.setTarget(gainDbToLinear(db));
    }

    // Jumps the current gain to the target (used at prepare/reset, where a ramp would be audible as a
    // fade-in from the wrong level).
    void snap() noexcept { smoother_.snapTo(smoother_.target()); }

    void process(float* buffer, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i) buffer[i] *= smoother_.next();
    }

private:
    ParamSmoother smoother_;
};

} // namespace ethernauta
