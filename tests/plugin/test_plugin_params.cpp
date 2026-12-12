#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"
#include "VoicePanel.h"

#include <ethernauta/JustSnap.h>
#include <ethernauta/Tuning.h>
#include <ethernauta/VoiceParams.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>

using namespace plugintest;
namespace ep = ethernauta::plugin;

TEST_CASE("Plugin exposes six voices through one constant", "[plugin][params]")
{
    CHECK(ep::kNumVoices == 6);
    EthernautaAudioProcessor proc;
    CHECK(proc.getParameters().size() == ep::kTotalParams);
}

TEST_CASE("Parameter order is append-only so index-based host automation survives updates",
          "[plugin][params][order]")
{
    EthernautaAudioProcessor proc;
    const auto& params = proc.getParameters();
    REQUIRE(params.size() == ep::kTotalParams);

    std::vector<std::string> expected;
    // Original layout (commit 27aa24c): wave, latch, gain, pitch for each voice in turn.
    for (int v = 0; v < ep::kNumVoices; ++v)
        for (const char* suffix : {"wave", "latch", "gain", "pitch"}) expected.push_back(voiceId(v, suffix));
    REQUIRE(static_cast<int>(expected.size()) == ep::kNumVoices * ep::kNumBaseVoiceParams);
    // Then the tuning parameters of every voice, then the globals.
    for (int v = 0; v < ep::kNumVoices; ++v)
        for (const char* suffix : {"tuning", "degree", "octave"}) expected.push_back(voiceId(v, suffix));
    expected.push_back(ep::kRootParamId);
    // Then the snap controls (appended after the globals so no earlier index moves).
    for (int v = 0; v < ep::kNumVoices; ++v) expected.push_back(voiceId(v, "snap"));
    expected.push_back(ep::kSnapHysteresisParamId);
    // Then the choir chords (appended after the snap controls).
    expected.push_back("choir1_chord");
    expected.push_back("choir2_chord");
    // Then the choir drift depth (appended after the choir chords).
    expected.push_back("choir_drift");
    // Then the master volume (appended after the choir drift, index 53 zero-based).
    expected.push_back("master_gain");
    // Then the voice links (appended after the master volume, indices 54..59 zero-based).
    for (int v = 0; v < ep::kNumVoices; ++v) expected.push_back(voiceId(v, "link"));
    // Then the chord on/off toggles (appended after the voice links, indices 60 and 61 zero-based).
    expected.push_back("choir1_on");
    expected.push_back("choir2_on");
    // Then Chord Tone: per voice a chord and a note choice, voice by voice (indices 62..73 zero-based).
    for (int v = 0; v < ep::kNumVoices; ++v) {
        expected.push_back(voiceId(v, "tonechord"));
        expected.push_back(voiceId(v, "tonenote"));
    }
    // Then the per-chord roots (appended after Chord Tone, indices 74 and 75 zero-based).
    expected.push_back("choir1_root");
    expected.push_back("choir2_root");
    REQUIRE(expected.size() == static_cast<std::size_t>(ep::kTotalParams));

    for (int i = 0; i < params.size(); ++i) {
        const auto* withId = dynamic_cast<juce::HostedAudioProcessorParameter*>(params[i]);
        REQUIRE(withId != nullptr);
        INFO("index " << i);
        CHECK(withId->getParameterID().toStdString() == expected[static_cast<std::size_t>(i)]);
    }
}

TEST_CASE("Every voice has its stable parameter IDs", "[plugin][params]")
{
    EthernautaAudioProcessor proc;
    const auto ids = allExpectedIds(ep::kNumVoices);
    REQUIRE(ids.size() == static_cast<std::size_t>(ep::kTotalParams));
    for (const auto& id : ids) {
        INFO(id);
        CHECK(proc.getValueTreeState().getParameter(id) != nullptr);
    }
    // No other IDs: the layout contains exactly the expected set.
    std::set<std::string> expected(ids.begin(), ids.end());
    for (auto* p : proc.getParameters()) {
        const auto* withId = dynamic_cast<juce::HostedAudioProcessorParameter*>(p);
        REQUIRE(withId != nullptr);
        CHECK(expected.count(withId->getParameterID().toStdString()) == 1);
    }
    // The builder agrees with the literal contract.
    for (int v = 0; v < ep::kNumVoices; ++v) {
        CHECK(ep::parameterId(v, ep::VoiceParam::Wave) == voiceId(v, "wave"));
        CHECK(ep::parameterId(v, ep::VoiceParam::Latch) == voiceId(v, "latch"));
        CHECK(ep::parameterId(v, ep::VoiceParam::Gain) == voiceId(v, "gain"));
        CHECK(ep::parameterId(v, ep::VoiceParam::Pitch) == voiceId(v, "pitch"));
        CHECK(ep::parameterId(v, ep::VoiceParam::Tuning) == voiceId(v, "tuning"));
        CHECK(ep::parameterId(v, ep::VoiceParam::Degree) == voiceId(v, "degree"));
        CHECK(ep::parameterId(v, ep::VoiceParam::Octave) == voiceId(v, "octave"));
        CHECK(ep::parameterId(v, ep::VoiceParam::Snap) == voiceId(v, "snap"));
        CHECK(ep::parameterId(v, ep::VoiceParam::Link) == voiceId(v, "link"));
        CHECK(ep::parameterId(v, ep::VoiceParam::ToneChord) == voiceId(v, "tonechord"));
        CHECK(ep::parameterId(v, ep::VoiceParam::ToneNote) == voiceId(v, "tonenote"));
    }
    CHECK(std::string(ep::kRootParamId) == "root");
    CHECK(std::string(ep::kSnapHysteresisParamId) == "snap_hysteresis");
    CHECK(std::string(ep::kChoir1ChordParamId) == "choir1_chord");
    CHECK(std::string(ep::kChoir2ChordParamId) == "choir2_chord");
    CHECK(std::string(ep::kChoirDriftParamId) == "choir_drift");
    CHECK(std::string(ep::kMasterGainParamId) == "master_gain");
    CHECK(std::string(ep::kChoir1OnParamId) == "choir1_on");
    CHECK(std::string(ep::kChoir2OnParamId) == "choir2_on");
}

TEST_CASE("The chord on/off toggles are bool parameters that default to on", "[plugin][params][choir][toggle]")
{
    EthernautaAudioProcessor proc;
    for (const char* id : {"choir1_on", "choir2_on"}) {
        INFO(id);
        auto* p = dynamic_cast<juce::AudioParameterBool*>(proc.getValueTreeState().getParameter(id));
        REQUIRE(p != nullptr);
        CHECK(p->get());
        CHECK(param(proc, id).getDefaultValue() == 1.0f);
        CHECK(raw(proc, id) == 1.0f);
    }
}

TEST_CASE("Tuning parameters expose the documented ranges and defaults", "[plugin][params][tuning]")
{
    EthernautaAudioProcessor proc;

    const auto& root = param(proc, "root");
    CHECK(root.getNormalisableRange().start == ep::kPitchMinNote);
    CHECK(root.getNormalisableRange().end == ep::kPitchMaxNote);
    CHECK(root.getNormalisableRange().start == 12.0f);
    CHECK(root.getNormalisableRange().end == 96.0f);
    CHECK(root.convertFrom0to1(root.getDefaultValue()) == Catch::Approx(45.0f));
    CHECK(raw(proc, "root") == Catch::Approx(45.0f));

    for (int v = 0; v < ep::kNumVoices; ++v) {
        INFO("voice " << v + 1);
        const auto& tuning = param(proc, voiceId(v, "tuning"));
        CHECK(tuning.getNumSteps() == 6);
        CHECK(tuning.convertFrom0to1(tuning.getDefaultValue()) == 0.0f); // Free
        CHECK(raw(proc, voiceId(v, "tuning")) == 0.0f);
        CHECK(tuning.getText(tuning.convertTo0to1(0.0f), 32) == "Free");
        CHECK(tuning.getText(tuning.convertTo0to1(1.0f), 32) == "12-TET");
        CHECK(tuning.getText(tuning.convertTo0to1(2.0f), 32) == "Just");
        CHECK(tuning.getText(tuning.convertTo0to1(3.0f), 32) == "Degree");
        CHECK(tuning.getText(tuning.convertTo0to1(4.0f), 32) == "In chord"); // appended: 0..3 keep their meaning
        CHECK(tuning.getText(tuning.convertTo0to1(5.0f), 32) == "Chord Tone"); // appended after Choir

        const auto& degree = param(proc, voiceId(v, "degree"));
        CHECK(degree.getNumSteps() == ethernauta::kNumJustDegrees);
        CHECK(degree.convertFrom0to1(degree.getDefaultValue()) == 0.0f); // 1/1
        CHECK(degree.getText(degree.getDefaultValue(), 32).startsWith("1/1"));

        const auto& octave = param(proc, voiceId(v, "octave"));
        CHECK(octave.getNormalisableRange().start == -3.0f);
        CHECK(octave.getNormalisableRange().end == 3.0f);
        CHECK(octave.convertFrom0to1(octave.getDefaultValue()) == 0.0f);
    }
}

TEST_CASE("Existing parameters keep their IDs at their original indices", "[plugin][params][order]")
{
    // The frozen shipped contract, written out literally (not derived from the layout code).
    std::vector<std::string> shipped;
    for (int v = 1; v <= 6; ++v)
        for (const char* suffix : {"wave", "latch", "gain", "pitch"})
            shipped.push_back("v" + std::to_string(v) + "_" + suffix);
    for (int v = 1; v <= 6; ++v)
        for (const char* suffix : {"tuning", "degree", "octave"})
            shipped.push_back("v" + std::to_string(v) + "_" + suffix);
    shipped.push_back("root");
    REQUIRE(shipped.size() == 43);

    EthernautaAudioProcessor proc;
    const auto& params = proc.getParameters();
    REQUIRE(static_cast<std::size_t>(params.size()) >= shipped.size());
    for (std::size_t i = 0; i < shipped.size(); ++i) {
        const auto* withId = dynamic_cast<juce::HostedAudioProcessorParameter*>(params[static_cast<int>(i)]);
        REQUIRE(withId != nullptr);
        INFO("index " << i);
        CHECK(withId->getParameterID().toStdString() == shipped[i]);
    }
}

TEST_CASE("Snap parameters expose the documented ranges and defaults", "[plugin][params][snap]")
{
    EthernautaAudioProcessor proc;
    CHECK(ep::kTotalParams == 76); // 50 before the choir chords, 52 before the choir drift, 53 before the master, 54 before the links, 62 before Chord Tone, 74 before the chord roots
    CHECK(proc.getParameters().size() == 76);

    for (int v = 0; v < ep::kNumVoices; ++v) {
        INFO("voice " << v + 1);
        const auto& snap = param(proc, voiceId(v, "snap"));
        CHECK(snap.getNormalisableRange().start == 0.0f);
        CHECK(snap.getNormalisableRange().end == 1.0f);
        CHECK(snap.convertFrom0to1(snap.getDefaultValue()) == Catch::Approx(1.0f));
        CHECK(raw(proc, voiceId(v, "snap")) == Catch::Approx(1.0f));
        CHECK(snap.getText(snap.convertTo0to1(0.5f), 32) == "50");
        CHECK(snap.getLabel() == "%");
    }

    const auto& hyst = param(proc, "snap_hysteresis");
    CHECK(hyst.getNormalisableRange().start == 0.0f);
    CHECK(hyst.getNormalisableRange().end == 50.0f);
    CHECK(hyst.convertFrom0to1(hyst.getDefaultValue())
          == Catch::Approx(static_cast<float>(ethernauta::kDefaultSnapHysteresisCents)));
    CHECK(raw(proc, "snap_hysteresis") == Catch::Approx(3.0f));
    CHECK(hyst.getLabel() == "cents");
}

TEST_CASE("Choir chord parameters expose the documented choices and defaults", "[plugin][params][choir]")
{
    EthernautaAudioProcessor proc;
    // Append-only: the first four keep their indices; Sus2..Add9 were appended after them.
    const char* const expectedNames[10] = {"Major", "Minor", "Septimal Minor", "Supermajor", "Sus2",
                                           "Sus4",  "Maj7",  "Min7",           "Dom7",       "Add9"};
    for (const char* id : {"choir1_chord", "choir2_chord"}) {
        INFO(id);
        const auto& chord = param(proc, id);
        CHECK(chord.getNumSteps() == 10);
        CHECK(ethernauta::kNumChoirChords == 10);
        CHECK(chord.convertFrom0to1(chord.getDefaultValue()) == 0.0f); // Major
        CHECK(raw(proc, id) == 0.0f);
        for (int i = 0; i < 10; ++i)
            CHECK(chord.getText(chord.convertTo0to1(static_cast<float>(i)), 32) == expectedNames[i]);
    }
}

TEST_CASE("Choir drift parameter exposes the documented range and default", "[plugin][params][choir][drift]")
{
    EthernautaAudioProcessor proc;
    const auto& drift = param(proc, "choir_drift");
    CHECK(drift.getNormalisableRange().start == 0.0f);
    CHECK(drift.getNormalisableRange().end == 6.0f);
    CHECK(drift.getNormalisableRange().interval == Catch::Approx(0.1f));
    CHECK(drift.convertFrom0to1(drift.getDefaultValue()) == 0.0f); // off: the synth sounds as before
    CHECK(raw(proc, "choir_drift") == 0.0f);
    CHECK(drift.getLabel() == "ct");
    CHECK(drift.getText(drift.convertTo0to1(2.5f), 32) == "2.5");
    CHECK(ep::kChoirDriftMaxCents == 6.0f);
    CHECK(ep::kChoirDriftDefaultCents == 0.0f);
}

TEST_CASE("Master gain parameter exposes the documented range and default", "[plugin][params][master]")
{
    EthernautaAudioProcessor proc;
    const auto& master = param(proc, "master_gain");
    CHECK(master.getNormalisableRange().start == -60.0f);
    CHECK(master.getNormalisableRange().end == 0.0f); // no boost: the volume sits after the tanh stage
    CHECK(master.getNormalisableRange().interval == Catch::Approx(0.1f));
    CHECK(master.convertFrom0to1(master.getDefaultValue()) == 0.0f); // unity by default
    CHECK(raw(proc, "master_gain") == 0.0f);
    CHECK(master.getLabel() == "dB");
    CHECK(master.getText(master.convertTo0to1(-6.0f), 32) == "-6.0");
    CHECK(master.getText(master.convertTo0to1(-60.0f), 32) == "-inf"); // muted, like the voice gain
    // Its index is the one after the choir drift (the voice links follow it).
    CHECK(proc.getParameters().size() == 76);
    const auto* last = dynamic_cast<juce::HostedAudioProcessorParameter*>(proc.getParameters()[53]);
    REQUIRE(last != nullptr);
    CHECK(last->getParameterID().toStdString() == "master_gain");
}

TEST_CASE("Voice link parameters expose the documented choices and defaults", "[plugin][params][link]")
{
    EthernautaAudioProcessor proc;
    const char* const expectedNames[7] = {"None", "V1", "V2", "V3", "V4", "V5", "V6"};
    for (int v = 0; v < ep::kNumVoices; ++v) {
        const auto id = voiceId(v, "link");
        INFO(id);
        const auto& link = param(proc, id);
        CHECK(link.getNumSteps() == 7);
        CHECK(link.convertFrom0to1(link.getDefaultValue()) == 0.0f); // None
        CHECK(raw(proc, id) == 0.0f);
        for (int i = 0; i < 7; ++i)
            CHECK(link.getText(link.convertTo0to1(static_cast<float>(i)), 32) == expectedNames[i]);
        // Appended after the master volume: zero-based index 54 + v.
        const auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*>(proc.getParameters()[54 + v]);
        REQUIRE(hosted != nullptr);
        CHECK(hosted->getParameterID().toStdString() == id);
    }
}

TEST_CASE("Chord Tone parameters expose the documented choices, defaults and indices", "[plugin][params][tone]")
{
    EthernautaAudioProcessor proc;
    CHECK(ep::kTotalParams == 76);
    for (int v = 0; v < ep::kNumVoices; ++v) {
        INFO("voice " << v + 1);
        const auto chordId = voiceId(v, "tonechord");
        const auto noteId = voiceId(v, "tonenote");
        const auto& chord = param(proc, chordId);
        CHECK(chord.getNumSteps() == 2);
        CHECK(chord.convertFrom0to1(chord.getDefaultValue()) == 0.0f); // Chord 1
        CHECK(raw(proc, chordId) == 0.0f);
        CHECK(chord.getText(chord.convertTo0to1(0.0f), 32) == "Chord 1");
        CHECK(chord.getText(chord.convertTo0to1(1.0f), 32) == "Chord 2");
        const auto& note = param(proc, noteId);
        CHECK(note.getNumSteps() == 4);
        CHECK(note.convertFrom0to1(note.getDefaultValue()) == 0.0f); // Note 1 = the root
        CHECK(raw(proc, noteId) == 0.0f);
        for (int i = 0; i < 4; ++i)
            CHECK(note.getText(note.convertTo0to1(static_cast<float>(i)), 32) == juce::String("Note ") + juce::String(i + 1));
        // Appended after the chord toggles (60, 61): voice by voice, chord then note.
        const auto* hostedChord = dynamic_cast<juce::HostedAudioProcessorParameter*>(proc.getParameters()[62 + 2 * v]);
        const auto* hostedNote = dynamic_cast<juce::HostedAudioProcessorParameter*>(proc.getParameters()[63 + 2 * v]);
        REQUIRE(hostedChord != nullptr);
        REQUIRE(hostedNote != nullptr);
        CHECK(hostedChord->getParameterID().toStdString() == chordId);
        CHECK(hostedNote->getParameterID().toStdString() == noteId);
    }
}

TEST_CASE("Chord root parameters expose the documented range, default, Follow text and indices",
          "[plugin][params][chordroot]")
{
    EthernautaAudioProcessor proc;
    CHECK(std::string(ep::kChoir1RootParamId) == "choir1_root");
    CHECK(std::string(ep::kChoir2RootParamId) == "choir2_root");
    CHECK(ep::kChordRootParameterVersion == 10);
    CHECK(ep::kNumGlobalParams == 10);
    CHECK(ep::kTotalParams == 76);
    int index = 74;
    for (const char* id : {"choir1_root", "choir2_root"}) {
        INFO(id);
        const auto& root = param(proc, id);
        CHECK(root.getNormalisableRange().start == 11.0f);
        CHECK(root.getNormalisableRange().end == 96.0f);
        CHECK(root.getNumSteps() == 86); // discrete for hosts: 11..96 is 86 whole values
        CHECK(root.convertFrom0to1(root.getDefaultValue()) == 11.0f); // Follow
        CHECK(raw(proc, id) == 11.0f);
        // 11 is the Follow sentinel; every other value reads like the global root.
        CHECK(root.getText(root.convertTo0to1(11.0f), 32) == "Follow");
        CHECK(root.getText(root.convertTo0to1(12.0f), 32) == "12.00 (C0)");
        CHECK(root.getText(root.convertTo0to1(52.0f), 32) == "52.00 (E3)");
        CHECK(root.getText(root.convertTo0to1(96.0f), 32) == "96.00 (C7)");
        // Parsing: "Follow" in any case is 11, otherwise a number.
        CHECK(root.convertFrom0to1(root.getValueForText("Follow")) == 11.0f);
        CHECK(root.convertFrom0to1(root.getValueForText("follow")) == 11.0f);
        CHECK(root.convertFrom0to1(root.getValueForText("FOLLOW")) == 11.0f);
        CHECK(root.convertFrom0to1(root.getValueForText("52")) == 52.0f);
        CHECK(root.convertFrom0to1(root.getValueForText("52.00 (E3)")) == 52.0f);
        CHECK(root.convertFrom0to1(root.getValueForText("500")) == 96.0f); // clamped by the parameter
        // Appended after Chord Tone (74 and 75): no earlier index moved.
        const auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*>(proc.getParameters()[index++]);
        REQUIRE(hosted != nullptr);
        CHECK(hosted->getParameterID().toStdString() == id);
    }
    // Parameter version hints only ever grow: the chord roots came after Chord Tone.
    CHECK(ep::kChordRootParameterVersion > ep::kToneParameterVersion);
}

TEST_CASE("Latch All logic sets and reads all six latch parameters", "[plugin][params][latchall]")
{
    EthernautaAudioProcessor proc;
    CHECK_FALSE(proc.allVoicesLatched());

    proc.setAllVoicesLatched(true);
    CHECK(proc.allVoicesLatched());
    for (int v = 0; v < ep::kNumVoices; ++v) CHECK(raw(proc, voiceId(v, "latch")) == 1.0f);

    proc.setAllVoicesLatched(false);
    CHECK_FALSE(proc.allVoicesLatched());
    for (int v = 0; v < ep::kNumVoices; ++v) CHECK(raw(proc, voiceId(v, "latch")) == 0.0f);
}

TEST_CASE("allVoicesLatched is false while any single voice is off", "[plugin][params][latchall]")
{
    for (int off = 0; off < ep::kNumVoices; ++off) {
        EthernautaAudioProcessor proc;
        proc.setAllVoicesLatched(true);
        setPlain(proc, voiceId(off, "latch"), 0.0f);
        INFO("voice " << off + 1 << " off");
        CHECK_FALSE(proc.allVoicesLatched());
        setPlain(proc, voiceId(off, "latch"), 1.0f);
        CHECK(proc.allVoicesLatched());
    }
    // One voice on, the rest off: not "all".
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(2, "latch"), 1.0f);
    CHECK_FALSE(proc.allVoicesLatched());
}

TEST_CASE("Latch All touches only the latch parameters and leaves voices independent afterwards",
          "[plugin][params][latchall][independence]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(1, "gain"), -20.0f);
    setPlain(proc, voiceId(4, "pitch"), 70.0f);
    proc.setAllVoicesLatched(true);
    CHECK(raw(proc, voiceId(1, "gain")) == Catch::Approx(-20.0f));
    CHECK(raw(proc, voiceId(4, "pitch")) == Catch::Approx(70.0f));
    CHECK(raw(proc, "master_gain") == 0.0f);

    // Toggling one voice afterwards changes only that voice.
    setPlain(proc, voiceId(3, "latch"), 0.0f);
    for (int v = 0; v < ep::kNumVoices; ++v) CHECK(raw(proc, voiceId(v, "latch")) == (v == 3 ? 0.0f : 1.0f));
    // Latching all again fills the gap (idempotent on the others).
    proc.setAllVoicesLatched(true);
    CHECK(proc.allVoicesLatched());
}

TEST_CASE("Voice 1 parameters keep their shipped ranges and defaults", "[plugin][params]")
{
    EthernautaAudioProcessor proc;
    const ethernauta::VoiceParams core;

    const auto& gain = param(proc, "v1_gain");
    CHECK(gain.getNormalisableRange().start == ethernauta::kMinGainDb);
    CHECK(gain.getNormalisableRange().start == -60.0f);
    CHECK(gain.getNormalisableRange().end == 6.0f);
    CHECK(gain.convertFrom0to1(gain.getDefaultValue()) == Catch::Approx(-12.0f));
    CHECK(gain.convertFrom0to1(gain.getDefaultValue()) == Catch::Approx(core.gainDb));

    const auto& pitch = param(proc, "v1_pitch");
    CHECK(pitch.getNormalisableRange().start == 12.0f);
    CHECK(pitch.getNormalisableRange().end == 96.0f);
    CHECK(pitch.convertFrom0to1(pitch.getDefaultValue()) == Catch::Approx(45.0f));
    CHECK(pitch.convertFrom0to1(pitch.getDefaultValue()) == Catch::Approx(core.midiNote));
}

TEST_CASE("Layout ranges and defaults match the core for every voice", "[plugin][params]")
{
    EthernautaAudioProcessor proc;
    const ethernauta::VoiceParams core;
    // Open A-major stack above A2 (documented in ParameterLayout.h).
    const float expectedPitch[6] = {45.0f, 52.0f, 57.0f, 61.0f, 64.0f, 69.0f};

    for (int v = 0; v < 6; ++v) {
        INFO("voice " << v + 1);
        const auto& wave = param(proc, voiceId(v, "wave"));
        CHECK(wave.getNumSteps() == ethernauta::kNumWaveforms);
        CHECK(wave.convertFrom0to1(wave.getDefaultValue()) == static_cast<float>(core.waveform));

        const auto& latch = param(proc, voiceId(v, "latch"));
        CHECK(latch.getDefaultValue() == (core.latched ? 1.0f : 0.0f));

        const auto& gain = param(proc, voiceId(v, "gain"));
        CHECK(gain.getNormalisableRange().start == ethernauta::kMinGainDb);
        CHECK(gain.getNormalisableRange().end <= ethernauta::kMaxGainDb);
        CHECK(gain.convertFrom0to1(gain.getDefaultValue()) == Catch::Approx(core.gainDb));

        const auto& pitch = param(proc, voiceId(v, "pitch"));
        CHECK(pitch.getNormalisableRange().start == ep::kPitchMinNote);
        CHECK(pitch.getNormalisableRange().end == ep::kPitchMaxNote);
        CHECK(pitch.convertFrom0to1(pitch.getDefaultValue()) == Catch::Approx(expectedPitch[v]));
        CHECK(ep::defaultPitchNote(v) == expectedPitch[v]);

        // Fresh processor starts at the defaults and every voice is unlatched.
        CHECK(raw(proc, voiceId(v, "latch")) == 0.0f);
        CHECK(raw(proc, voiceId(v, "pitch")) == Catch::Approx(expectedPitch[v]));
    }
}

TEST_CASE("Default pitches are distinct and ascending", "[plugin][params]")
{
    for (int v = 1; v < ep::kNumVoices; ++v) CHECK(ep::defaultPitchNote(v) > ep::defaultPitchNote(v - 1));
}

TEST_CASE("Setting one voice's pitch changes only that voice's stored parameters", "[plugin][params][independence]")
{
    EthernautaAudioProcessor proc;
    constexpr int changed = 3;
    setPlain(proc, voiceId(changed, "pitch"), 70.0f);
    CHECK(raw(proc, voiceId(changed, "pitch")) == Catch::Approx(70.0f));
    for (int v = 0; v < ep::kNumVoices; ++v) {
        if (v == changed) continue;
        CHECK(raw(proc, voiceId(v, "pitch")) == Catch::Approx(ep::defaultPitchNote(v)));
        CHECK(raw(proc, voiceId(v, "gain")) == Catch::Approx(ethernauta::VoiceParams{}.gainDb));
    }
}

TEST_CASE("Editor can be created at a fixed size", "[plugin][editor]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() >= 6 * 140);
    CHECK(editor->getHeight() > 200);
    // One panel per voice, laid out left to right.
    int panels = 0;
    for (auto* child : editor->getChildren())
        if (dynamic_cast<VoicePanel*>(child) != nullptr) ++panels;
    CHECK(panels == ep::kNumVoices);
    // Two chord selectors (Choir 1, Choir 2), inside the editor and clear of every voice panel.
    int combos = 0;
    for (auto* child : editor->getChildren()) {
        if (dynamic_cast<juce::ComboBox*>(child) == nullptr) continue;
        ++combos;
        for (auto* other : editor->getChildren())
            if (dynamic_cast<VoicePanel*>(other) != nullptr)
                CHECK_FALSE(child->getBounds().intersects(other->getBounds()));
        CHECK(editor->getLocalBounds().contains(child->getBounds()));
    }
    CHECK(combos == ep::kNumChoirs);
    // A drift slider joins the second row: inside the editor, clear of every panel and every selector.
    int driftSliders = 0;
    for (auto* child : editor->getChildren()) {
        auto* slider = dynamic_cast<juce::Slider*>(child);
        if (slider == nullptr || slider->getMaximum() != 6.0 || slider->getMinimum() != 0.0) continue;
        ++driftSliders;
        CHECK(editor->getLocalBounds().contains(slider->getBounds()));
        for (auto* other : editor->getChildren()) {
            if (other == child) continue;
            if (dynamic_cast<VoicePanel*>(other) != nullptr || dynamic_cast<juce::ComboBox*>(other) != nullptr)
                CHECK_FALSE(slider->getBounds().intersects(other->getBounds()));
        }
    }
    CHECK(driftSliders == 1);

    // Third row: a master volume slider (-60..0 dB) and a Latch All button. Each is inside the editor and
    // overlaps no other direct child (panels, selectors, sliders, labels, the other control).
    auto checkClear = [&editor](juce::Component* c) {
        CHECK(editor->getLocalBounds().contains(c->getBounds()));
        CHECK(c->isVisible());
        for (auto* other : editor->getChildren()) {
            if (other == c) continue;
            INFO("overlaps a sibling");
            CHECK_FALSE(c->getBounds().intersects(other->getBounds()));
        }
    };
    int masterSliders = 0;
    int latchButtons = 0;
    for (auto* child : editor->getChildren()) {
        auto* slider = dynamic_cast<juce::Slider*>(child);
        if (slider != nullptr && slider->getMinimum() == -60.0 && slider->getMaximum() == 0.0) {
            ++masterSliders;
            checkClear(slider);
        }
        auto* button = dynamic_cast<juce::TextButton*>(child);
        if (button != nullptr) {
            ++latchButtons;
            checkClear(button);
            CHECK(button->getButtonText() == "Latch All");
        }
    }
    CHECK(masterSliders == 1);
    CHECK(latchButtons == 1);
}

TEST_CASE("The editor has one On toggle per chord, attached to the chord on/off parameters",
          "[plugin][editor][choir][toggle]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    REQUIRE(editor != nullptr);
    std::vector<juce::ToggleButton*> toggles;
    for (auto* child : editor->getChildren())
        if (auto* t = dynamic_cast<juce::ToggleButton*>(child)) toggles.push_back(t);
    REQUIRE(static_cast<int>(toggles.size()) == ep::kNumChoirs);
    for (auto* t : toggles) {
        CHECK(t->getButtonText() == "On");
        CHECK(t->getToggleState()); // on by default
        CHECK(t->isVisible());
        CHECK(editor->getLocalBounds().contains(t->getBounds()));
        for (auto* other : editor->getChildren()) {
            if (other == t) continue;
            INFO("overlaps a sibling");
            CHECK_FALSE(t->getBounds().intersects(other->getBounds()));
        }
    }
    // Left to right they are choir 1 then choir 2: the parameter drives the button.
    std::sort(toggles.begin(), toggles.end(), [](auto* a, auto* b) { return a->getX() < b->getX(); });
    setPlain(proc, "choir1_on", 0.0f);
    CHECK_FALSE(toggles[0]->getToggleState());
    CHECK(toggles[1]->getToggleState());
    setPlain(proc, "choir2_on", 0.0f);
    CHECK_FALSE(toggles[1]->getToggleState());
    // And the button drives the parameter.
    toggles[0]->setToggleState(true, juce::sendNotificationSync);
    CHECK(raw(proc, "choir1_on") == 1.0f);
}

TEST_CASE("The editor has one chord root slider per chord, bound to choir{1,2}_root and showing Follow",
          "[plugin][editor][choir][root]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    REQUIRE(editor != nullptr);
    std::vector<juce::Slider*> sliders;
    for (auto* child : editor->getChildren()) {
        auto* s = dynamic_cast<juce::Slider*>(child);
        if (s != nullptr && s->getMinimum() == 11.0 && s->getMaximum() == 96.0) sliders.push_back(s);
    }
    REQUIRE(static_cast<int>(sliders.size()) == ep::kNumChoirs);
    for (auto* s : sliders) {
        CHECK(s->isVisible());
        CHECK(editor->getLocalBounds().contains(s->getBounds())); // the editor height includes the new row
        for (auto* other : editor->getChildren()) {
            if (other == s) continue;
            INFO("overlaps a sibling");
            CHECK_FALSE(s->getBounds().intersects(other->getBounds()));
        }
        CHECK(s->getTextFromValue(11.0) == "Follow");
    }
    // Left to right they are chord 1 then chord 2: the parameter drives the slider.
    std::sort(sliders.begin(), sliders.end(), [](auto* a, auto* b) { return a->getX() < b->getX(); });
    CHECK(sliders[0]->getValue() == 11.0);
    setPlain(proc, "choir2_root", 52.0f);
    CHECK(sliders[1]->getValue() == 52.0);
    CHECK(sliders[0]->getValue() == 11.0);
}

TEST_CASE("The Latch All button follows the latch parameters and drives them", "[plugin][editor][latchall]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    REQUIRE(editor != nullptr);
    juce::TextButton* button = nullptr;
    for (auto* child : editor->getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*>(child)) button = b;
    REQUIRE(button != nullptr);
    CHECK(button->getButtonText() == "Latch All");

    // Clicking latches every voice and flips the label.
    button->onClick();
    CHECK(proc.allVoicesLatched());
    CHECK(button->getButtonText() == "Unlatch All");

    // One individual toggle off: not all latched any more, so the label reverts.
    setPlain(proc, voiceId(4, "latch"), 0.0f);
    CHECK(button->getButtonText() == "Latch All");
    // Clicking now latches all (not unlatches).
    button->onClick();
    CHECK(proc.allVoicesLatched());
    CHECK(button->getButtonText() == "Unlatch All");

    // Clicking when all are latched unlatches all.
    button->onClick();
    CHECK_FALSE(proc.allVoicesLatched());
    for (int v = 0; v < ep::kNumVoices; ++v) CHECK(raw(proc, voiceId(v, "latch")) == 0.0f);
    CHECK(button->getButtonText() == "Latch All");

    // Automation or a state load moving the parameters is reflected too.
    proc.setAllVoicesLatched(true);
    CHECK(button->getButtonText() == "Unlatch All");

    // An editor opened while everything is already latched starts in the matching state.
    std::unique_ptr<juce::AudioProcessorEditor> second(proc.createEditor());
    for (auto* child : second->getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*>(child)) CHECK(b->getButtonText() == "Unlatch All");
}

TEST_CASE("Every voice panel offers all six tuning modes, including Choir and Chord Tone", "[plugin][editor][tuning]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    REQUIRE(editor != nullptr);
    int panels = 0;
    for (auto* child : editor->getChildren()) {
        auto* panel = dynamic_cast<VoicePanel*>(child);
        if (panel == nullptr) continue;
        ++panels;
        int tuningCombos = 0;
        for (auto* inner : panel->getChildren()) {
            auto* combo = dynamic_cast<juce::ComboBox*>(inner);
            if (combo == nullptr || combo->getNumItems() != 6 || combo->getItemText(0) != "Free") continue;
            ++tuningCombos;
            CHECK(combo->getItemText(4) == "In chord");
            CHECK(combo->getItemText(5) == "Chord Tone");
        }
        CHECK(tuningCombos == 1);
    }
    CHECK(panels == ep::kNumVoices);
}

namespace {
// The controls of one voice panel, found by their type and range (the panel keeps them private).
struct PanelControls {
    juce::ComboBox* waveform = nullptr;
    juce::ComboBox* tuning = nullptr;
    juce::ComboBox* degree = nullptr;
    juce::ComboBox* link = nullptr;
    juce::ComboBox* toneChord = nullptr;
    juce::ComboBox* toneNote = nullptr;
    juce::Slider* octave = nullptr;
    juce::Slider* snap = nullptr;
    juce::Slider* gain = nullptr;
    juce::Slider* pitch = nullptr;
    juce::ToggleButton* latch = nullptr;
};

PanelControls findControls(VoicePanel& panel)
{
    PanelControls c;
    for (auto* child : panel.getChildren()) {
        if (auto* combo = dynamic_cast<juce::ComboBox*>(child)) {
            switch (combo->getNumItems()) {
                case 2: c.toneChord = combo; break;
                case 4: (combo->getItemText(0) == "Note 1" ? c.toneNote : c.waveform) = combo; break;
                case 6: c.tuning = combo; break;
                case 7: c.link = combo; break;
                default: c.degree = combo; break;
            }
        } else if (auto* slider = dynamic_cast<juce::Slider*>(child)) {
            switch (slider->getSliderStyle()) {
                case juce::Slider::LinearVertical: c.gain = slider; break;
                case juce::Slider::RotaryHorizontalVerticalDrag: c.pitch = slider; break;
                default: (slider->getMaximum() == 1.0 ? c.snap : c.octave) = slider; break;
            }
        } else if (auto* toggle = dynamic_cast<juce::ToggleButton*>(child)) {
            c.latch = toggle;
        }
    }
    return c;
}

VoicePanel* panelOf(juce::AudioProcessorEditor& editor, int voiceIndex)
{
    int seen = 0;
    for (auto* child : editor.getChildren())
        if (auto* panel = dynamic_cast<VoicePanel*>(child))
            if (seen++ == voiceIndex) return panel;
    return nullptr;
}

// Counts parameter notifications, to prove the editor never writes a follower's parameters.
struct CountingListener : juce::AudioProcessorValueTreeState::Listener {
    int count = 0;
    void parameterChanged(const juce::String&, float) override { ++count; }
};

} // namespace

TEST_CASE("The editor names chords consistently, captions the tuning controls and shows tooltips",
          "[plugin][editor][clarity]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    REQUIRE(editor != nullptr);

    auto hasLabel = [](juce::Component& parent, const juce::String& text) {
        for (auto* child : parent.getChildren())
            if (auto* label = dynamic_cast<juce::Label*>(child))
                if (label->getText() == text) return true;
        return false;
    };
    auto hasVisibleLabelStartingWith = [](juce::Component& parent, const juce::String& text) {
        for (auto* child : parent.getChildren())
            if (auto* label = dynamic_cast<juce::Label*>(child))
                if (label->getText().startsWith(text)) return label->isVisible();
        return false;
    };

    // Header: the same word everywhere ("Chord", never "Choir"), plus a one-line hint inside the window.
    CHECK(hasLabel(*editor, "Chord 1"));
    CHECK(hasLabel(*editor, "Chord 2"));
    CHECK_FALSE(hasLabel(*editor, "Choir 1"));
    CHECK(hasVisibleLabelStartingWith(*editor, "Set a voice's Tuning to 'In chord'"));
    for (auto* child : editor->getChildren()) {
        if (dynamic_cast<juce::ComboBox*>(child) != nullptr || dynamic_cast<juce::ToggleButton*>(child) != nullptr) {
            auto* tip = dynamic_cast<juce::SettableTooltipClient*>(child);
            REQUIRE(tip != nullptr);
            CHECK(tip->getTooltip().isNotEmpty());
        }
        if (auto* label = dynamic_cast<juce::Label*>(child))
            CHECK(editor->getLocalBounds().contains(label->getBounds()));
    }

    // The editor owns the tooltip window (without one no tooltip ever shows).
    int tooltipWindows = 0;
    for (auto* child : editor->getChildren())
        if (dynamic_cast<juce::TooltipWindow*>(child) != nullptr) ++tooltipWindows;
    CHECK(tooltipWindows == 1);

    for (int v = 0; v < ep::kNumVoices; ++v) {
        auto* panel = panelOf(*editor, v);
        REQUIRE(panel != nullptr);
        const auto c = findControls(*panel);
        REQUIRE(c.tuning != nullptr);
        REQUIRE(c.degree != nullptr);
        REQUIRE(c.toneChord != nullptr);
        REQUIRE(c.toneNote != nullptr);
        CHECK(c.tuning->getTooltip().isNotEmpty());
        CHECK(c.tuning->getItemText(4) == "In chord");
        CHECK(c.tuning->getItemText(5) == "Chord Tone");
        CHECK(hasLabel(*panel, "Tuning"));
        CHECK(hasLabel(*panel, "Degree"));
        CHECK(c.toneChord->getTooltip().isNotEmpty());
        CHECK(c.toneNote->getTooltip().isNotEmpty());
        CHECK(panel->getLocalBounds().contains(c.tuning->getBounds()));
        CHECK(panel->getLocalBounds().contains(c.degree->getBounds()));
        CHECK_FALSE(c.tuning->getBounds().intersects(c.degree->getBounds()));
    }
}

TEST_CASE("Every voice panel has a link selector with None and V1..V6", "[plugin][editor][link]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    for (int v = 0; v < ep::kNumVoices; ++v) {
        auto* panel = panelOf(*editor, v);
        REQUIRE(panel != nullptr);
        const auto c = findControls(*panel);
        REQUIRE(c.link != nullptr);
        CHECK(c.link->getItemText(0) == "None");
        CHECK(c.link->getItemText(6) == "V6");
        CHECK(c.link->getSelectedItemIndex() == 0);
        // Unlinked: every control is enabled, as before, except the Degree selector: the engine reads the degree
        // only in Degree tuning, so at the default Free tuning it is disabled (deliberate change of the old pin).
        for (auto* comp : std::initializer_list<juce::Component*>{c.waveform, c.tuning, c.link, c.octave, c.snap, c.gain,
                                                                   c.pitch, c.latch})
            CHECK(comp->isEnabled());
        CHECK_FALSE(c.degree->isEnabled());
        // The panel's link selector stays inside the panel and clear of its siblings.
        CHECK(panel->getLocalBounds().contains(c.link->getBounds()));
        for (auto* other : panel->getChildren()) {
            if (other == c.link) continue;
            CHECK_FALSE(c.link->getBounds().intersects(other->getBounds()));
        }
    }
}

TEST_CASE("A linked voice's controls are locked and show the source's values without writing parameters",
          "[plugin][editor][link]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "wave"), 2.0f);
    setPlain(proc, voiceId(0, "gain"), -6.0f);
    setPlain(proc, voiceId(0, "pitch"), 64.0f);
    setPlain(proc, voiceId(0, "tuning"), 2.0f);
    setPlain(proc, voiceId(0, "degree"), 5.0f);
    setPlain(proc, voiceId(0, "octave"), 2.0f);
    setPlain(proc, voiceId(0, "snap"), 0.5f);
    setPlain(proc, voiceId(1, "gain"), -20.0f);
    setPlain(proc, voiceId(1, "pitch"), 50.0f);
    setPlain(proc, voiceId(1, "latch"), 1.0f);

    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    auto* panel = panelOf(*editor, 1);
    REQUIRE(panel != nullptr);
    const auto c = findControls(*panel);

    std::vector<std::unique_ptr<CountingListener>> listeners;
    for (const char* suffix : {"wave", "latch", "gain", "pitch", "tuning", "degree", "octave", "snap", "link"}) {
        listeners.push_back(std::make_unique<CountingListener>());
        proc.getValueTreeState().addParameterListener(voiceId(1, suffix), listeners.back().get());
    }
    auto totalNotifications = [&listeners] {
        int n = 0;
        for (auto& l : listeners) n += l->count;
        return n;
    };

    setPlain(proc, voiceId(1, "link"), 1.0f); // voice 2 follows V1
    CHECK(totalNotifications() == 1);         // only the link change itself
    for (auto* comp : std::initializer_list<juce::Component*>{c.waveform, c.tuning, c.degree, c.octave, c.snap, c.gain,
                                                               c.pitch})
        CHECK_FALSE(comp->isEnabled());
    CHECK(c.latch->isEnabled()); // latch stays per voice
    CHECK(c.link->isEnabled());
    CHECK(c.waveform->getSelectedItemIndex() == 2);
    CHECK(c.tuning->getSelectedItemIndex() == 2);
    CHECK(c.degree->getSelectedItemIndex() == 5);
    CHECK(c.gain->getValue() == Catch::Approx(-6.0));
    CHECK(c.pitch->getValue() == Catch::Approx(64.0));
    CHECK(c.octave->getValue() == Catch::Approx(2.0));
    CHECK(c.snap->getValue() == Catch::Approx(0.5));
    // The follower's stored values are untouched.
    CHECK(raw(proc, voiceId(1, "gain")) == Catch::Approx(-20.0f));
    CHECK(raw(proc, voiceId(1, "pitch")) == Catch::Approx(50.0f));
    CHECK(raw(proc, voiceId(1, "latch")) == 1.0f);

    // The display follows later edits of the source.
    setPlain(proc, voiceId(0, "gain"), -9.0f);
    CHECK(c.gain->getValue() == Catch::Approx(-9.0));
    CHECK(raw(proc, voiceId(1, "gain")) == Catch::Approx(-20.0f));
    CHECK(totalNotifications() == 1);

    // Unlinking unlocks the controls and shows the follower's own values again. The follower's own tuning is Free,
    // so its Degree selector stays disabled (deliberate change of the old pin); the shown degree is its own again.
    setPlain(proc, voiceId(1, "link"), 0.0f);
    for (auto* comp : std::initializer_list<juce::Component*>{c.waveform, c.tuning, c.octave, c.snap, c.gain, c.pitch})
        CHECK(comp->isEnabled());
    CHECK_FALSE(c.degree->isEnabled());
    CHECK(c.gain->getValue() == Catch::Approx(-20.0));
    CHECK(c.pitch->getValue() == Catch::Approx(50.0));
    CHECK(c.waveform->getSelectedItemIndex() == 0);
    CHECK(totalNotifications() == 2); // the link change back to None, nothing else
}

TEST_CASE("Self links and links to a linked voice leave the controls unlocked", "[plugin][editor][link]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c1 = findControls(*panelOf(*editor, 1));

    setPlain(proc, voiceId(1, "link"), 2.0f); // voice 2 selects V2
    CHECK(c1.gain->isEnabled());

    setPlain(proc, voiceId(1, "link"), 3.0f); // voice 2 follows voice 3 ...
    CHECK_FALSE(c1.gain->isEnabled());
    setPlain(proc, voiceId(2, "link"), 1.0f); // ... which now follows voice 1: the chain is ignored
    CHECK(c1.gain->isEnabled());
    CHECK_FALSE(findControls(*panelOf(*editor, 2)).gain->isEnabled()); // voice 3 follows voice 1, a plain source
}

TEST_CASE("An editor opened on an already linked state starts locked", "[plugin][editor][link]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "gain"), -3.0f);
    setPlain(proc, voiceId(4, "link"), 1.0f);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 4));
    CHECK_FALSE(c.gain->isEnabled());
    CHECK(c.gain->getValue() == Catch::Approx(-3.0));
    CHECK(c.link->getSelectedItemIndex() == 1);
}

TEST_CASE("Every voice panel has Chord and Note selectors, enabled only for Chord Tone tuning and clear of the rest",
          "[plugin][editor][tone]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    for (int v = 0; v < ep::kNumVoices; ++v) {
        auto* panel = panelOf(*editor, v);
        REQUIRE(panel != nullptr);
        const auto c = findControls(*panel);
        REQUIRE(c.toneChord != nullptr);
        REQUIRE(c.toneNote != nullptr);
        CHECK(c.toneChord->getItemText(0) == "Chord 1");
        CHECK(c.toneChord->getItemText(1) == "Chord 2");
        CHECK(c.toneNote->getItemText(0) == "Note 1");
        CHECK(c.toneNote->getItemText(3) == "Note 4");
        CHECK(c.toneChord->getSelectedItemIndex() == 0);
        CHECK(c.toneNote->getSelectedItemIndex() == 0);
        // Visible, inside the panel and overlapping no other control (a label may share a row, never a control).
        for (auto* tone : {static_cast<juce::Component*>(c.toneChord), static_cast<juce::Component*>(c.toneNote)}) {
            CHECK(tone->isVisible());
            CHECK(panel->getLocalBounds().contains(tone->getBounds()));
            for (auto* other : panel->getChildren()) {
                if (other == tone) continue;
                INFO("overlaps a sibling");
                CHECK_FALSE(tone->getBounds().intersects(other->getBounds()));
            }
        }
        // Disabled while the tuning is not Chord Tone (the default is Free), for every other mode too.
        CHECK_FALSE(c.toneChord->isEnabled());
        CHECK_FALSE(c.toneNote->isEnabled());
        for (const float mode : {1.0f, 2.0f, 3.0f, 4.0f}) {
            setPlain(proc, voiceId(v, "tuning"), mode);
            CHECK_FALSE(c.toneChord->isEnabled());
            CHECK_FALSE(c.toneNote->isEnabled());
        }
        setPlain(proc, voiceId(v, "tuning"), 5.0f); // Chord Tone
        CHECK(c.toneChord->isEnabled());
        CHECK(c.toneNote->isEnabled());
        setPlain(proc, voiceId(v, "tuning"), 0.0f);
        CHECK_FALSE(c.toneChord->isEnabled());
    }
}

TEST_CASE("The Chord and Note selectors are attached to the voice's parameters", "[plugin][editor][tone]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 2));
    setPlain(proc, voiceId(2, "tonechord"), 1.0f);
    setPlain(proc, voiceId(2, "tonenote"), 3.0f);
    CHECK(c.toneChord->getSelectedItemIndex() == 1);
    CHECK(c.toneNote->getSelectedItemIndex() == 3);
    c.toneNote->setSelectedItemIndex(2, juce::sendNotificationSync);
    CHECK(raw(proc, voiceId(2, "tonenote")) == 2.0f);
    CHECK(raw(proc, voiceId(3, "tonenote")) == 0.0f); // other voices untouched
}

TEST_CASE("A follower of a Chord Tone voice locks the Chord and Note selectors and shows the source's values",
          "[plugin][editor][tone][link]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "tuning"), 5.0f);
    setPlain(proc, voiceId(0, "tonechord"), 1.0f);
    setPlain(proc, voiceId(0, "tonenote"), 2.0f);
    setPlain(proc, voiceId(1, "tuning"), 0.0f); // the follower's own tuning is Free
    setPlain(proc, voiceId(1, "tonenote"), 1.0f);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 1));
    CHECK_FALSE(c.toneChord->isEnabled());

    setPlain(proc, voiceId(1, "link"), 1.0f); // voice 2 follows V1, which is Chord Tone
    // The selectors show the source's values but stay locked (a follower's controls are display only).
    CHECK_FALSE(c.toneChord->isEnabled());
    CHECK_FALSE(c.toneNote->isEnabled());
    CHECK(c.tuning->getSelectedItemIndex() == 5);
    CHECK(c.toneChord->getSelectedItemIndex() == 1);
    CHECK(c.toneNote->getSelectedItemIndex() == 2);
    CHECK(raw(proc, voiceId(1, "tonenote")) == 1.0f); // stored values untouched
    CHECK(raw(proc, voiceId(1, "tuning")) == 0.0f);

    // Unlinked again: the follower's own values and enablement (its own tuning is Free, so disabled).
    setPlain(proc, voiceId(1, "link"), 0.0f);
    CHECK(c.toneNote->getSelectedItemIndex() == 1);
    CHECK_FALSE(c.toneNote->isEnabled());
    setPlain(proc, voiceId(1, "tuning"), 5.0f);
    CHECK(c.toneNote->isEnabled());
    // Linked to a Chord Tone source the selectors stay locked even though the voice's own tuning is Chord Tone.
    setPlain(proc, voiceId(1, "link"), 1.0f);
    CHECK_FALSE(c.toneNote->isEnabled());
}

// ---- Chord role badge (slice 3 of 3): display only, derived from the effective settings ----

namespace {
ChordRoleBadge* badgeOf(VoicePanel& panel)
{
    for (auto* child : panel.getChildren())
        if (auto* badge = dynamic_cast<ChordRoleBadge*>(child)) return badge;
    return nullptr;
}

// The badge texts, written out literally (arrow U+2192, middle dot U+00B7) so they do not depend on the code under test.
juce::String memberText(int choir, int note)
{
    return "Chord " + juce::String(choir) + " " + juce::String::fromUTF8("\xc2\xb7") + " Note " + juce::String(note);
}
juce::String followText(int choir, int note, bool off = false)
{
    return juce::String::fromUTF8("\xe2\x86\x92") + " " + memberText(choir, note) + (off ? " (off)" : "");
}

constexpr float kTuningChoir = 4.0f;
constexpr float kTuningChordTone = 5.0f;
constexpr float kChordMaj7 = 6.0f;

juce::String badgeText(juce::AudioProcessorEditor& editor, int voice)
{
    auto* badge = badgeOf(*panelOf(editor, voice));
    REQUIRE(badge != nullptr);
    return badge->getText();
}
} // namespace

TEST_CASE("Every voice panel has a chord role badge inside the panel and clear of every other child",
          "[plugin][editor][badge]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    for (int v = 0; v < ep::kNumVoices; ++v) {
        auto* panel = panelOf(*editor, v);
        REQUIRE(panel != nullptr);
        auto* badge = badgeOf(*panel);
        REQUIRE(badge != nullptr);
        CHECK(badge->isVisible());
        CHECK_FALSE(badge->getBounds().isEmpty());
        CHECK(badge->getHeight() >= 24);
        CHECK(panel->getLocalBounds().contains(badge->getBounds()));
        for (auto* other : panel->getChildren()) {
            if (other == badge) continue;
            INFO("overlaps a sibling");
            CHECK_FALSE(badge->getBounds().intersects(other->getBounds()));
        }
        CHECK(badge->getText() == "Free"); // default tuning is Free
    }
}

TEST_CASE("Choir voices show their chord and member number in a 3+3 layout", "[plugin][editor][badge]")
{
    EthernautaAudioProcessor proc;
    for (int v = 0; v < ep::kNumVoices; ++v) setPlain(proc, voiceId(v, "tuning"), kTuningChoir);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    for (int v = 0; v < ep::kNumVoices; ++v) CHECK(badgeText(*editor, v) == memberText(v / 3 + 1, v % 3 + 1));
}

TEST_CASE("Choir voices show the in-order fill of a 4+2 layout, and leftovers show Free", "[plugin][editor][badge]")
{
    EthernautaAudioProcessor proc;
    for (int v = 0; v < ep::kNumVoices; ++v) setPlain(proc, voiceId(v, "tuning"), kTuningChoir);
    setPlain(proc, "choir1_chord", kChordMaj7);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const int choir[6] = {1, 1, 1, 1, 2, 2};
    const int note[6] = {1, 2, 3, 4, 1, 2};
    for (int v = 0; v < ep::kNumVoices; ++v) CHECK(badgeText(*editor, v) == memberText(choir[v], note[v]));

    // Choir 2 off: voices 5 and 6 fall back to their own pitch and say so.
    setPlain(proc, "choir2_on", 0.0f);
    for (int v = 4; v < ep::kNumVoices; ++v) {
        CHECK(badgeText(*editor, v) == "Free");
        CHECK(badgeOf(*panelOf(*editor, v))->getTooltip() == "No chord slot: playing own pitch");
    }
    CHECK(badgeText(*editor, 3) == memberText(1, 4));
}

TEST_CASE("Chord Tone voices show the followed chord and the effective note, with (off) for an off chord",
          "[plugin][editor][badge]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(2, "tuning"), kTuningChordTone);
    setPlain(proc, voiceId(2, "tonechord"), 0.0f);
    setPlain(proc, voiceId(2, "tonenote"), 2.0f);
    setPlain(proc, voiceId(5, "tuning"), kTuningChordTone);
    setPlain(proc, voiceId(5, "tonechord"), 1.0f);
    setPlain(proc, voiceId(5, "tonenote"), 3.0f); // Note 4 of a triad resolves to the root
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    CHECK(badgeText(*editor, 2) == followText(1, 3));
    CHECK(badgeText(*editor, 5) == followText(2, 1));
    setPlain(proc, "choir2_chord", kChordMaj7);
    CHECK(badgeText(*editor, 5) == followText(2, 4)); // now the chord has a fourth note
    setPlain(proc, "choir1_on", 0.0f);
    CHECK(badgeText(*editor, 2) == followText(1, 3, true));
    CHECK(badgeText(*editor, 5) == followText(2, 4));
    setPlain(proc, "choir1_on", 1.0f);
    CHECK(badgeText(*editor, 2) == followText(1, 3));
}

TEST_CASE("Other tuning modes show Free", "[plugin][editor][badge]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    for (const float mode : {0.0f, 1.0f, 2.0f, 3.0f}) {
        for (int v = 0; v < ep::kNumVoices; ++v) {
            setPlain(proc, voiceId(v, "tuning"), mode);
            CHECK(badgeText(*editor, v) == "Free");
        }
    }
}

TEST_CASE("The badge updates when the chord, the chord toggle or the tuning changes", "[plugin][editor][badge]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    CHECK(badgeText(*editor, 3) == "Free");
    setPlain(proc, voiceId(3, "tuning"), kTuningChoir);
    CHECK(badgeText(*editor, 3) == memberText(2, 1));
    setPlain(proc, "choir1_chord", kChordMaj7); // choir 1 grows to four voices, pushing voice 4 into choir 1
    CHECK(badgeText(*editor, 3) == memberText(1, 4));
    setPlain(proc, "choir1_chord", 0.0f);
    CHECK(badgeText(*editor, 3) == memberText(2, 1));
    setPlain(proc, "choir1_on", 0.0f); // choir 2 now starts at voice 1 and takes voices 1-3: voice 4 is left over
    CHECK(badgeText(*editor, 3) == "Free");
    setPlain(proc, voiceId(0, "tuning"), kTuningChoir);
    CHECK(badgeText(*editor, 0) == memberText(2, 1));
    setPlain(proc, "choir1_on", 1.0f);
    CHECK(badgeText(*editor, 0) == memberText(1, 1));
    CHECK(badgeText(*editor, 3) == memberText(2, 1));
}

TEST_CASE("A linked follower shows the badge for its own slot with the source's tuning", "[plugin][editor][badge][link]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "tuning"), kTuningChoir); // the source is Choir; voice 5 itself is Free
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    CHECK(badgeText(*editor, 4) == "Free");
    setPlain(proc, voiceId(4, "link"), 1.0f); // voice 5 follows V1: its own position is choir 2, member 2
    CHECK(badgeText(*editor, 4) == memberText(2, 2));
    // A source that is Chord Tone: the follower shows the source's chord and note.
    setPlain(proc, voiceId(0, "tuning"), kTuningChordTone);
    setPlain(proc, voiceId(0, "tonechord"), 1.0f);
    setPlain(proc, voiceId(0, "tonenote"), 2.0f);
    CHECK(badgeText(*editor, 4) == followText(2, 3));
    // The source's own badge is unaffected by the follower.
    CHECK(badgeText(*editor, 0) == followText(2, 3));
    setPlain(proc, voiceId(4, "link"), 0.0f);
    CHECK(badgeText(*editor, 4) == "Free");
}

TEST_CASE("Badge colours: one per chord, distinct from each other and from Free; text carries the meaning",
          "[plugin][editor][badge]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "tuning"), kTuningChoir);              // Chord 1 member
    setPlain(proc, voiceId(3, "tuning"), kTuningChoir);              // Chord 2 member
    setPlain(proc, voiceId(1, "tuning"), kTuningChordTone);          // follows chord 1
    setPlain(proc, voiceId(2, "tuning"), kTuningChordTone);
    setPlain(proc, voiceId(2, "tonechord"), 1.0f);                   // follows chord 2
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    auto accent = [&editor](int v) { return badgeOf(*panelOf(*editor, v))->getAccent(); };
    CHECK(accent(0) != accent(3));
    CHECK(accent(0) != accent(5)); // voice 6 is Free
    CHECK(accent(3) != accent(5));
    CHECK(accent(1) == accent(0));
    CHECK(accent(2) == accent(3));
    // Screen readers get the same text as the badge shows.
    for (int v = 0; v < 4; ++v) CHECK(badgeOf(*panelOf(*editor, v))->getTitle() == badgeText(*editor, v));
}

TEST_CASE("The single program has a name: VST3 hosts and the VST3 validator reject an empty one",
          "[plugin][program]")
{
    EthernautaAudioProcessor proc;
    REQUIRE(proc.getNumPrograms() == 1);
    CHECK(proc.getCurrentProgram() == 0);
    CHECK(proc.getProgramName(0).isNotEmpty());
}

// ---- makeVoiceTuning / ChordGlobals / chordFromRaw (extracted from processBlock; same mapping as before) ------

TEST_CASE("chordFromRaw rounds and clamps a chord parameter value to a valid chord", "[plugin][params][tuning]")
{
    using ethernauta::ChoirChord;
    CHECK(ep::chordFromRaw(0.0f) == ChoirChord::Major);
    CHECK(ep::chordFromRaw(4.0f) == ChoirChord::Sus2);
    CHECK(ep::chordFromRaw(4.4f) == ChoirChord::Sus2);
    CHECK(ep::chordFromRaw(4.6f) == ChoirChord::Sus4);
    CHECK(ep::chordFromRaw(6.5f) == ChoirChord::Min7); // lround rounds half away from zero
    CHECK(ep::chordFromRaw(9.0f) == ChoirChord::Add9);
    CHECK(ep::chordFromRaw(99.0f) == ChoirChord::Add9);
    CHECK(ep::chordFromRaw(-3.0f) == ChoirChord::Major);
}

TEST_CASE("makeVoiceTuning maps resolved settings and chord globals exactly as processBlock always did",
          "[plugin][params][tuning]")
{
    using ethernauta::ChoirChord;
    using ethernauta::TuningMode;
    ethernauta::LinkedVoiceSettings s;
    s.tuning = 3.6f; // rounds to 4 = In chord
    // Fractions above .5 so that lround, truncation and floor all give different results:
    // 10.6 -> 11 (trunc and floor give 10), -1.6 -> -2 (trunc gives -1), 0.6 -> 1, 1.6 -> 2.
    s.degree = 10.6f;
    s.octave = -1.6f;
    s.snap = 0.25f;
    s.toneChord = 0.6f;
    s.toneNote = 1.6f;
    ep::ChordGlobals g;
    g.chords[0] = ChoirChord::Minor;
    g.chords[1] = ChoirChord::Dom7;
    g.on[0] = false;
    g.on[1] = true;
    g.roots[0] = 52.0;
    g.roots[1] = 11.0;
    const auto t = ep::makeVoiceTuning(s, g, 7.5);
    CHECK(t.mode == TuningMode::Choir);
    CHECK(t.degree == 11);
    CHECK(t.octave == -2);
    CHECK(t.snapStrength == 0.25);
    CHECK(t.toneChoir == 1);
    CHECK(t.toneNote == 2);
    CHECK(t.snapHysteresisCents == 7.5);
    CHECK(t.choirChords[0] == ChoirChord::Minor);
    CHECK(t.choirChords[1] == ChoirChord::Dom7);
    CHECK_FALSE(t.choirOn[0]);
    CHECK(t.choirOn[1]);
    CHECK(t.chordRootNote[0] == 52.0);
    CHECK(t.chordRootNote[1] == 11.0);
}

TEST_CASE("makeVoiceTuning clamps the tuning mode, the tone choir and the tone note", "[plugin][params][tuning]")
{
    using ethernauta::TuningMode;
    const ep::ChordGlobals g;
    ethernauta::LinkedVoiceSettings s;
    s.tuning = 9.0f;
    s.toneChord = 7.0f;
    s.toneNote = 9.0f;
    auto t = ep::makeVoiceTuning(s, g, 3.0);
    CHECK(t.mode == TuningMode::ChordTone); // the last mode
    CHECK(t.toneChoir == ep::kNumChoirs - 1);
    CHECK(t.toneNote == ep::kNumToneNoteChoices - 1);
    s.tuning = -2.0f;
    s.toneChord = -1.0f;
    s.toneNote = -4.0f;
    t = ep::makeVoiceTuning(s, g, 3.0);
    CHECK(t.mode == TuningMode::Free);
    CHECK(t.toneChoir == 0);
    CHECK(t.toneNote == 0);
    s.tuning = 3.0f; // Degree: the degree and octave pass through unclamped (the core clamps them)
    s.degree = 40.0f;
    s.octave = -9.0f;
    t = ep::makeVoiceTuning(s, g, 3.0);
    CHECK(t.mode == TuningMode::Degree);
    CHECK(t.degree == 40);
    CHECK(t.octave == -9);
}

TEST_CASE("The default ChordGlobals are two Major chords, both on, both Following the global root", "[plugin][params][tuning]")
{
    const ep::ChordGlobals g;
    for (int c = 0; c < ep::kNumChoirs; ++c) {
        CHECK(g.chords[c] == ethernauta::ChoirChord::Major);
        CHECK(g.on[c]);
        CHECK(g.roots[c] == static_cast<double>(ethernauta::kChordRootFollow));
    }
}

TEST_CASE("A follower takes its source's tuning but the chord globals, never the source's chord roots",
          "[plugin][params][tuning][link]")
{
    using ethernauta::TuningMode;
    constexpr int n = ep::kNumVoices;
    std::array<ethernauta::LinkedVoiceSettings, n> stored;
    std::array<int, n> links{};
    stored[0].tuning = static_cast<float>(TuningMode::Degree);
    stored[0].degree = 10.0f;
    stored[2].tuning = 2.0f;                 // the follower's own mode is Just, replaced by the source's
    links[2] = 1;                            // voice index 2 follows choice 1 = V1 = voice index 0 = stored[0], the source
    ep::ChordGlobals g;
    g.roots[0] = 52.0;
    g.roots[1] = 60.0;
    // `own` is the source's tuning built with the same globals. The globals are the only chord-root input of
    // makeVoiceTuning (its signature has no other source for them), so "never copies the source's roots" is also
    // enforced by the signature; this test pins the resulting values.
    const auto own = ep::makeVoiceTuning(stored[0], g, 3.0);
    const auto resolved = ethernauta::resolveLinkedSettings(2, links.data(), stored.data(), n);
    const auto follower = ep::makeVoiceTuning(resolved, g, 3.0);
    CHECK(follower.mode == TuningMode::Degree);
    CHECK(follower.degree == own.degree);
    CHECK(follower.chordRootNote[0] == 52.0);
    CHECK(follower.chordRootNote[1] == 60.0);
}

// ---- Pitch knob readout: in Degree, In chord (in a slot) and Chord Tone the knob shows the played note ----

namespace {
constexpr float kTuningDegree = 3.0f;
constexpr float kDegreeFifth = 10.0f; // kJustTable[10] = 3/2

// The note of root * ratio * 2^octave, written out by hand so it does not depend on the code under test.
double noteOf(double rootNote, double ratio, int octave = 0)
{
    return rootNote + 12.0 * std::log2(ratio) + 12.0 * octave;
}

void expectReadout(const PanelControls& c, double note)
{
    CHECK_FALSE(c.pitch->isEnabled());
    CHECK(c.pitch->getValue() == Catch::Approx(note).margin(0.006));
}

void expectStored(EthernautaAudioProcessor& proc, const PanelControls& c, int voice, double note)
{
    CHECK(c.pitch->isEnabled());
    CHECK(c.pitch->getValue() == Catch::Approx(note).margin(0.006));
    CHECK(static_cast<double>(raw(proc, voiceId(voice, "pitch"))) == Catch::Approx(note).margin(0.006));
}
} // namespace

TEST_CASE("Degree tuning locks the pitch knob on the played note and never writes the stored pitch",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "pitch"), 50.0f);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 0));
    CountingListener pitchWrites;
    proc.getValueTreeState().addParameterListener(voiceId(0, "pitch"), &pitchWrites);
    expectStored(proc, c, 0, 50.0); // Free: the knob is the stored pitch

    setPlain(proc, voiceId(0, "tuning"), kTuningDegree);
    setPlain(proc, voiceId(0, "degree"), kDegreeFifth);
    expectReadout(c, noteOf(45.0, 1.5)); // root A2 = 110 Hz, fifth = 165 Hz
    CHECK(c.pitch->getTooltip().contains("165.00"));
    CHECK(c.pitch->getTextFromValue(c.pitch->getValue()).startsWith("52.02")); // the attachment's own note text
    setPlain(proc, voiceId(0, "octave"), 1.0f);
    expectReadout(c, noteOf(45.0, 1.5, 1));
    CHECK(raw(proc, voiceId(0, "pitch")) == Catch::Approx(50.0f)); // the stored pitch is untouched
    CHECK(pitchWrites.count == 0);
}

TEST_CASE("In chord voices read out the note of their own slot, from the global or an absolute chord root",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    for (int v = 0; v < ep::kNumVoices; ++v) setPlain(proc, voiceId(v, "tuning"), kTuningChoir);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    std::array<PanelControls, ep::kNumVoices> c;
    for (int v = 0; v < ep::kNumVoices; ++v) c[static_cast<std::size_t>(v)] = findControls(*panelOf(*editor, v));

    // Both chords Major and Following the global root A2: voices 1-3 are chord 1, voices 4-6 chord 2.
    expectReadout(c[0], noteOf(45.0, 1.0));
    expectReadout(c[1], noteOf(45.0, 1.25));
    expectReadout(c[2], noteOf(45.0, 1.5));
    expectReadout(c[3], noteOf(45.0, 1.0));
    expectReadout(c[4], noteOf(45.0, 1.25));

    setPlain(proc, "choir2_root", 52.0f); // chord 2 on an absolute E3
    expectReadout(c[1], noteOf(45.0, 1.25)); // chord 1 still follows A2
    expectReadout(c[3], noteOf(52.0, 1.0));
    expectReadout(c[4], noteOf(52.0, 1.25));
    expectReadout(c[5], noteOf(52.0, 1.5));
}

TEST_CASE("Chord Tone reads out its note: Note 4 of a triad is the chord root, and a switched-off chord still counts",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "tuning"), kTuningChordTone);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 0));

    setPlain(proc, voiceId(0, "tonenote"), 3.0f); // Note 4 of the Major triad: past its size, the root
    expectReadout(c, noteOf(45.0, 1.0));
    setPlain(proc, voiceId(0, "octave"), 1.0f);
    expectReadout(c, noteOf(45.0, 1.0, 1));
    setPlain(proc, voiceId(0, "octave"), 0.0f);

    setPlain(proc, "choir2_on", 0.0f); // Chord 2 switched off, Chord Tone still follows its chord type
    setPlain(proc, "choir2_chord", 1.0f); // Minor
    setPlain(proc, voiceId(0, "tonechord"), 1.0f);
    setPlain(proc, voiceId(0, "tonenote"), 1.0f); // Note 2 = 6/5
    expectReadout(c, noteOf(45.0, 1.2));
    setPlain(proc, "choir2_root", 52.0f);
    expectReadout(c, noteOf(52.0, 1.2));
}

TEST_CASE("A follower reads out the note of its source's tuning with its own slot, and its Degree selector stays off",
          "[plugin][editor][readout][link]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(2, "link"), 1.0f); // voice 3 follows V1
    setPlain(proc, voiceId(1, "link"), 1.0f); // voice 2 follows V1
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c1 = findControls(*panelOf(*editor, 1));
    const auto c2 = findControls(*panelOf(*editor, 2));

    setPlain(proc, voiceId(0, "tuning"), kTuningChordTone); // source: Chord Tone, Note 3 = 3/2
    setPlain(proc, voiceId(0, "tonenote"), 2.0f);
    expectReadout(c2, noteOf(45.0, 1.5)); // Chord Tone has no slot: the follower plays the same note
    CHECK_FALSE(c2.degree->isEnabled());

    setPlain(proc, voiceId(0, "tuning"), kTuningDegree); // source: Degree, fifth, one octave up
    setPlain(proc, voiceId(0, "degree"), kDegreeFifth);
    setPlain(proc, voiceId(0, "octave"), 1.0f);
    expectReadout(c2, noteOf(45.0, 1.5, 1));
    CHECK_FALSE(c2.degree->isEnabled()); // a locked follower never enables Degree, even of a Degree source

    setPlain(proc, voiceId(0, "octave"), 0.0f);
    setPlain(proc, voiceId(0, "tuning"), kTuningChoir); // source: In chord; each follower takes its OWN slot
    expectReadout(c1, noteOf(45.0, 1.25)); // voice 2 = member 2 of chord 1
    expectReadout(c2, noteOf(45.0, 1.5));  // voice 3 = member 3 of chord 1
}

TEST_CASE("Host automation of the stored pitch keeps the readout; leaving readout restores the stored pitch",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "pitch"), 50.0f);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 0));
    setPlain(proc, voiceId(0, "tuning"), kTuningDegree);
    setPlain(proc, voiceId(0, "degree"), kDegreeFifth);
    expectReadout(c, noteOf(45.0, 1.5));

    setPlain(proc, voiceId(0, "pitch"), 80.0f); // the host automates the stored pitch
    expectReadout(c, noteOf(45.0, 1.5));
    CHECK(raw(proc, voiceId(0, "pitch")) == Catch::Approx(80.0f));

    setPlain(proc, voiceId(0, "tuning"), 0.0f); // back to Free: the (new) stored pitch is shown and editable
    expectStored(proc, c, 0, 80.0);
    CHECK(c.pitch->getTooltip().isEmpty());
}

TEST_CASE("A late push of the stored pitch into the readout knob is corrected synchronously",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "tuning"), kTuningDegree);
    setPlain(proc, voiceId(0, "degree"), kDegreeFifth);
    setPlain(proc, voiceId(0, "pitch"), 80.0f);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 0));
    expectReadout(c, noteOf(45.0, 1.5));
    CountingListener pitchWrites;
    proc.getValueTreeState().addParameterListener(voiceId(0, "pitch"), &pitchWrites);

    // What SliderParameterAttachment does when it pushes the stored pitch into the knob: slider.setValue(v,
    // sendNotificationSync). The stored parameter already holds 80, so the attachment's own listener writes nothing,
    // and nothing but the panel's own onValueChange guard can bring the readout back. The guard must have done so
    // by the time setValue returns: there is no message pumping here (JUCE_MODAL_LOOPS_PERMITTED is 0).
    c.pitch->setValue(80.0, juce::sendNotificationSync);
    expectReadout(c, noteOf(45.0, 1.5));
    c.pitch->setValue(80.0, juce::sendNotificationSync); // and again: every late push is corrected
    expectReadout(c, noteOf(45.0, 1.5));
    CHECK(pitchWrites.count == 0);
    CHECK(raw(proc, voiceId(0, "pitch")) == Catch::Approx(80.0f)); // the stored pitch is untouched
}

TEST_CASE("Outside readout a pushed pitch is accepted: the guard is inactive",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 0));
    setPlain(proc, voiceId(0, "pitch"), 80.0f); // the attachment pushes this into the knob
    expectStored(proc, c, 0, 80.0);
    c.pitch->setValue(70.0, juce::sendNotificationSync); // a user edit goes through, and is stored
    expectStored(proc, c, 0, 70.0);

    // Readout on, then off again: the guard switches off with it.
    setPlain(proc, voiceId(0, "tuning"), kTuningDegree);
    expectReadout(c, noteOf(45.0, 1.0));
    setPlain(proc, voiceId(0, "tuning"), 0.0f);
    expectStored(proc, c, 0, 70.0);
    setPlain(proc, voiceId(0, "pitch"), 60.0f);
    expectStored(proc, c, 0, 60.0);
}

TEST_CASE("Characterization: Free, 12-TET and Just tuning keep the pitch knob enabled on the stored pitch",
          "[plugin][editor][readout]")
{
    for (const float mode : {0.0f, 1.0f, 2.0f}) { // Free, 12-TET, Just
        EthernautaAudioProcessor proc;
        setPlain(proc, voiceId(0, "pitch"), 50.0f);
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        const auto c = findControls(*panelOf(*editor, 0));
        INFO("tuning mode " << mode);
        setPlain(proc, voiceId(0, "tuning"), mode);
        expectStored(proc, c, 0, 50.0);
        CHECK(c.pitch->getTooltip().isEmpty());
        setPlain(proc, voiceId(0, "pitch"), 65.0f);
        expectStored(proc, c, 0, 65.0);
    }
}

TEST_CASE("The readout clamps the knob to the pitch range while the tooltip keeps the exact frequency",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "tuning"), kTuningDegree);
    setPlain(proc, voiceId(0, "degree"), 0.0f); // unison
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 0));

    setPlain(proc, "root", 90.0f);
    setPlain(proc, voiceId(0, "octave"), 3.0f); // note 126, far above 96
    CHECK_FALSE(c.pitch->isEnabled());
    CHECK(c.pitch->getValue() == Catch::Approx(static_cast<double>(ep::kPitchMaxNote)));
    CHECK(c.pitch->getTooltip().contains(juce::String(plugintest::midiNoteToHz(90.0) * 8.0, 2)));

    setPlain(proc, "root", 12.0f);
    setPlain(proc, voiceId(0, "octave"), -3.0f); // note -24, far below 12
    CHECK_FALSE(c.pitch->isEnabled());
    CHECK(c.pitch->getValue() == Catch::Approx(static_cast<double>(ep::kPitchMinNote)));
    CHECK(c.pitch->getTooltip().contains(juce::String(plugintest::midiNoteToHz(12.0) / 8.0, 2)));
}

TEST_CASE("The readout refreshes when the root, a chord type, a chord toggle or a chord root changes",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(0, "tuning"), kTuningDegree);
    setPlain(proc, voiceId(0, "degree"), kDegreeFifth);
    setPlain(proc, voiceId(1, "tuning"), kTuningChoir);
    setPlain(proc, "choir1_chord", 1.0f); // Minor
    setPlain(proc, "choir2_chord", 4.0f); // Sus2
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c0 = findControls(*panelOf(*editor, 0));
    const auto c1 = findControls(*panelOf(*editor, 1));
    expectReadout(c0, noteOf(45.0, 1.5));
    expectReadout(c1, noteOf(45.0, 1.2)); // member 2 of chord 1 (Minor)

    setPlain(proc, "root", 57.0f);
    expectReadout(c0, noteOf(57.0, 1.5));
    expectReadout(c1, noteOf(57.0, 1.2));
    setPlain(proc, "choir1_chord", 0.0f); // Major
    expectReadout(c1, noteOf(57.0, 1.25));
    setPlain(proc, "choir1_on", 0.0f); // chord 1 off: chord 2 (Sus2, 9/8) takes the voices from the start
    expectReadout(c1, noteOf(57.0, 1.125));
    setPlain(proc, "choir2_root", 52.0f);
    expectReadout(c1, noteOf(52.0, 1.125));
}

TEST_CASE("An In chord voice in no active slot keeps its knob enabled on the stored pitch",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    setPlain(proc, voiceId(2, "tuning"), kTuningChoir);
    setPlain(proc, "choir1_on", 0.0f);
    setPlain(proc, "choir2_on", 0.0f); // no active chord: voice 3 is a leftover
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 2));
    expectStored(proc, c, 2, 57.0); // the default pitch of voice 3

    setPlain(proc, "choir1_on", 1.0f); // voice 3 joins chord 1 as member 3
    expectReadout(c, noteOf(45.0, 1.5));
    setPlain(proc, "choir1_on", 0.0f); // and leaves it again: the stored pitch comes back
    expectStored(proc, c, 2, 57.0);
}

TEST_CASE("The Degree selector is enabled only in Degree tuning on a voice that is not a locked follower",
          "[plugin][editor][readout]")
{
    EthernautaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto c = findControls(*panelOf(*editor, 0));
    for (const float mode : {0.0f, 1.0f, 2.0f, kTuningChoir, kTuningChordTone}) {
        setPlain(proc, voiceId(0, "tuning"), mode);
        CHECK_FALSE(c.degree->isEnabled());
    }
    setPlain(proc, voiceId(0, "tuning"), kTuningDegree);
    CHECK(c.degree->isEnabled());
    CHECK_FALSE(c.pitch->isEnabled());
    setPlain(proc, voiceId(0, "link"), 2.0f); // voice 1 follows V2 (Free): locked, disabled
    CHECK_FALSE(c.degree->isEnabled());
}
