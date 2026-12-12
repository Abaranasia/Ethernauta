#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <ethernauta/DroneVoice.h>
#include <ethernauta/TuningEngine.h>

#include <array>
#include <atomic>

#include "ParameterLayout.h"

class EthernautaAudioProcessor : public juce::AudioProcessor {
public:
    EthernautaAudioProcessor();

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.3; } // gate release time

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    // Hosts list programs by name and the VST3 validator rejects an empty one, so the one program is named.
    const juce::String getProgramName(int index) override { return index == 0 ? "Default" : juce::String(); }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // The single parameter tree. The editor attaches to it; the only processor methods it calls are the Latch All helpers.
    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts_; }

    // Latch All: true when every voice's latch parameter is on. Message thread (or any thread: it only
    // reads the atomics).
    bool allVoicesLatched() const noexcept;
    // Sets all six latch parameters through the parameter tree as one host-visible gesture each, so
    // hosts see (and can record) the change. Message thread only: never call this from the audio thread.
    void setAllVoicesLatched(bool latched);

private:
    struct VoiceParamPointers {
        std::atomic<float>* wave = nullptr;
        std::atomic<float>* latch = nullptr;
        std::atomic<float>* gain = nullptr;
        std::atomic<float>* pitch = nullptr;
        std::atomic<float>* tuning = nullptr;
        std::atomic<float>* degree = nullptr;
        std::atomic<float>* octave = nullptr;
        std::atomic<float>* snap = nullptr;
        std::atomic<float>* link = nullptr;
        std::atomic<float>* toneChord = nullptr;
        std::atomic<float>* toneNote = nullptr;
    };

    // Presets saved before schema 2 know nothing about tuning: put those parameters at their defaults.
    void resetTuningParametersToDefaults();
    // Likewise for the snap controls, unknown to presets saved before schema 3.
    void resetSnapParametersToDefaults();
    // And for the choir chords, unknown to presets saved before schema 4.
    void resetChoirParametersToDefaults();
    // And for the choir drift depth, unknown to presets saved before schema 5.
    void resetDriftParametersToDefaults();
    // And for the master volume, unknown to presets saved before schema 6.
    void resetMasterParameterToDefault();
    // And for the voice links, unknown to presets saved before schema 7 (every voice unlinked).
    void resetLinkParametersToDefaults();
    // And for the chord on/off toggles, unknown to presets saved before schema 8 (both chords on).
    void resetChoirOnParametersToDefaults();
    // And for the Chord Tone choices, unknown to presets saved before schema 9 (every voice on Chord 1, Note 1).
    void resetToneParametersToDefaults();
    // And for the per-chord roots, unknown to presets saved before schema 10 (both chords Follow the global root).
    void resetChordRootParametersToDefaults();

    juce::AudioProcessorValueTreeState apvts_;
    std::array<VoiceParamPointers, ethernauta::plugin::kNumVoices> params_{};
    std::array<ethernauta::DroneVoice, ethernauta::plugin::kNumVoices> voices_;
    std::atomic<float>* root_ = nullptr;
    std::atomic<float>* snapHysteresis_ = nullptr;
    std::array<std::atomic<float>*, ethernauta::plugin::kNumChoirs> choirChord_{};
    std::array<std::atomic<float>*, ethernauta::plugin::kNumChoirs> choirOn_{};
    std::array<std::atomic<float>*, ethernauta::plugin::kNumChoirs> choirRoot_{};
    std::atomic<float>* choirDrift_ = nullptr;
    std::atomic<float>* masterGain_ = nullptr;
    ethernauta::TuningEngine tuner_;
    ethernauta::MasterVolume master_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EthernautaAudioProcessor)
};
