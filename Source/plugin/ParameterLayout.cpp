#include "ParameterLayout.h"

#include <ethernauta/Choir.h>
#include <ethernauta/JustSnap.h>
#include <ethernauta/TuningEngine.h>
#include <ethernauta/VoiceParams.h>

#include <memory>

namespace ethernauta::plugin {

std::string parameterId(int voiceIndex, VoiceParam which)
{
    const char* suffix = "wave";
    switch (which) {
        case VoiceParam::Wave: suffix = "wave"; break;
        case VoiceParam::Latch: suffix = "latch"; break;
        case VoiceParam::Gain: suffix = "gain"; break;
        case VoiceParam::Pitch: suffix = "pitch"; break;
        case VoiceParam::Tuning: suffix = "tuning"; break;
        case VoiceParam::Degree: suffix = "degree"; break;
        case VoiceParam::Octave: suffix = "octave"; break;
        case VoiceParam::Snap: suffix = "snap"; break;
        case VoiceParam::Link: suffix = "link"; break;
        case VoiceParam::ToneChord: suffix = "tonechord"; break;
        case VoiceParam::ToneNote: suffix = "tonenote"; break;
    }
    return "v" + std::to_string(voiceIndex + 1) + "_" + suffix;
}

namespace {
juce::String noteText(float v)
{
    // Number first so the default text-entry parser (leading number) round-trips.
    return juce::String(v, 2) + " (" + juce::MidiMessage::getMidiNoteName(juce::roundToInt(v), true, true, 4) + ")";
}
} // namespace

void addGlobalParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{kRootParamId, kTuningParameterVersion}, "Root",
        juce::NormalisableRange<float>(kPitchMinNote, kPitchMaxNote, 1.0f), kRootDefaultNote,
        juce::AudioParameterFloatAttributes().withLabel("note").withStringFromValueFunction(
            [](float v, int) { return noteText(v); })));
}

void addVoiceBaseParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout, int voiceIndex)
{
    const juce::String voiceName = "Voice " + juce::String(voiceIndex + 1);

    juce::StringArray waveforms;
    for (int i = 0; i < kNumWaveforms; ++i)
        waveforms.add(waveformName(waveformFromIndex(i)));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{parameterId(voiceIndex, VoiceParam::Wave), kParameterVersion},
        voiceName + " Waveform", waveforms, 0));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{parameterId(voiceIndex, VoiceParam::Latch), kParameterVersion},
        voiceName + " Latch", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{parameterId(voiceIndex, VoiceParam::Gain), kParameterVersion},
        voiceName + " Gain",
        juce::NormalisableRange<float>(kMinGainDb, kGainParamMaxDb, 0.1f, 1.6f), VoiceParams{}.gainDb,
        juce::AudioParameterFloatAttributes()
            .withLabel("dB")
            .withStringFromValueFunction([](float v, int) {
                return v <= kMinGainDb ? juce::String("-inf") : juce::String(v, 1);
            })));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{parameterId(voiceIndex, VoiceParam::Pitch), kParameterVersion},
        voiceName + " Pitch",
        juce::NormalisableRange<float>(kPitchMinNote, kPitchMaxNote, 0.01f), defaultPitchNote(voiceIndex),
        juce::AudioParameterFloatAttributes()
            .withLabel("note")
            .withStringFromValueFunction([](float v, int) {
                return noteText(v);
            })));
}

void addVoiceTuningParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout, int voiceIndex)
{
    const juce::String voiceName = "Voice " + juce::String(voiceIndex + 1);

    // Tuning: Free keeps the pitch parameter as it is (the default, so old behaviour is unchanged).
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{parameterId(voiceIndex, VoiceParam::Tuning), kTuningParameterVersion},
        voiceName + " Tuning", tuningModeNames(), 0));

    juce::StringArray degrees;
    for (int i = 0; i < kNumJustDegrees; ++i) {
        const auto& d = kJustTable[i];
        degrees.add(juce::String(d.num) + "/" + juce::String(d.den) + " " + d.name);
    }
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{parameterId(voiceIndex, VoiceParam::Degree), kTuningParameterVersion},
        voiceName + " Degree", degrees, 0));

    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{parameterId(voiceIndex, VoiceParam::Octave), kTuningParameterVersion},
        voiceName + " Octave", kMinOctaveOffset, kMaxOctaveOffset, 0));
}

void addSnapParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    // Strength is stored as a 0..1 fraction (the core's snapStrength) and shown as a percentage.
    for (int voiceIndex = 0; voiceIndex < kNumVoices; ++voiceIndex) {
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{parameterId(voiceIndex, VoiceParam::Snap), kSnapParameterVersion},
            "Voice " + juce::String(voiceIndex + 1) + " Snap", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
            static_cast<float>(VoiceTuning{}.snapStrength),
            juce::AudioParameterFloatAttributes()
                .withLabel("%")
                .withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v * 100.0f)); })
                .withValueFromStringFunction([](const juce::String& text) { return text.getFloatValue() / 100.0f; })));
    }

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{kSnapHysteresisParamId, kSnapParameterVersion}, "Snap Hysteresis",
        juce::NormalisableRange<float>(0.0f, kSnapHysteresisMaxCents, 0.1f),
        static_cast<float>(kDefaultSnapHysteresisCents),
        juce::AudioParameterFloatAttributes().withLabel("cents").withStringFromValueFunction(
            [](float v, int) { return juce::String(v, 1); })));
}

void addChoirParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    const juce::StringArray chords = choirChordNames();
    for (int choir = 0; choir < kNumChoirs; ++choir)
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{kChoirChordParamIds[choir], kChoirParameterVersion},
            "Chord " + juce::String(choir + 1) + " Type", chords, static_cast<int>(ChoirChord::Major)));
}

void addDriftParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{kChoirDriftParamId, kDriftParameterVersion}, "Chord Drift",
        juce::NormalisableRange<float>(0.0f, kChoirDriftMaxCents, 0.1f), kChoirDriftDefaultCents,
        juce::AudioParameterFloatAttributes().withLabel("ct").withStringFromValueFunction(
            [](float v, int) { return juce::String(v, 1); })));
}

void addMasterParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{kMasterGainParamId, kMasterParameterVersion}, "Master",
        juce::NormalisableRange<float>(kMasterMinDb, kMasterMaxDb, 0.1f), kMasterGainDefaultDb,
        juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v, int) {
            return v <= kMasterMinDb ? juce::String("-inf") : juce::String(v, 1);
        })));
}

void addLinkParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    const juce::StringArray names = voiceLinkNames();
    for (int voiceIndex = 0; voiceIndex < kNumVoices; ++voiceIndex)
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{parameterId(voiceIndex, VoiceParam::Link), kLinkParameterVersion},
            "Voice " + juce::String(voiceIndex + 1) + " Link", names, 0));
}

void addChoirOnParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    for (int choir = 0; choir < kNumChoirs; ++choir)
        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{kChoirOnParamIds[choir], kChoirOnParameterVersion},
            "Chord " + juce::String(choir + 1) + " On", true));
}

void addToneParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    const juce::StringArray chords = toneChordNames();
    const juce::StringArray notes = toneNoteNames();
    for (int voiceIndex = 0; voiceIndex < kNumVoices; ++voiceIndex) {
        const juce::String voiceName = "Voice " + juce::String(voiceIndex + 1);
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{parameterId(voiceIndex, VoiceParam::ToneChord), kToneParameterVersion},
            voiceName + " Tone Chord", chords, 0));
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{parameterId(voiceIndex, VoiceParam::ToneNote), kToneParameterVersion},
            voiceName + " Tone Note", notes, 0));
    }
}

void addChordRootParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    // An int parameter, so hosts see it as discrete. 11 is the Follow sentinel (shown as "Follow"); the rest read
    // like the global root. Parsing accepts "Follow" in any case; any other text is a number, which the parameter
    // clamps to its range.
    // (The lambdas read the constexpr sentinel directly: capturing it would be an unused capture under clang.)
    for (int choir = 0; choir < kNumChoirs; ++choir)
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{kChoirRootParamIds[choir], kChordRootParameterVersion},
            "Chord " + juce::String(choir + 1) + " Root", ethernauta::kChordRootFollow, ethernauta::kMaxChordRootNote,
            ethernauta::kChordRootFollow,
            juce::AudioParameterIntAttributes()
                .withStringFromValueFunction([](int v, int) {
                    return v == ethernauta::kChordRootFollow ? juce::String("Follow")
                                                              : noteText(static_cast<float>(v));
                })
                .withValueFromStringFunction([](const juce::String& text) {
                    return text.trim().equalsIgnoreCase("Follow") ? ethernauta::kChordRootFollow : text.getIntValue();
                })));
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // Append-only order (see ParameterLayout.h): hosts may automate by index.
    for (int voice = 0; voice < kNumVoices; ++voice)
        addVoiceBaseParameters(layout, voice);
    for (int voice = 0; voice < kNumVoices; ++voice)
        addVoiceTuningParameters(layout, voice);
    addGlobalParameters(layout);
    addSnapParameters(layout);
    addChoirParameters(layout);
    addDriftParameters(layout);
    addMasterParameters(layout);
    addLinkParameters(layout);
    addChoirOnParameters(layout);
    addToneParameters(layout);
    addChordRootParameters(layout);
    return layout;
}

} // namespace ethernauta::plugin
