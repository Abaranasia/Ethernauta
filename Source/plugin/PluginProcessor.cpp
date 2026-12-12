#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <ethernauta/MasterStage.h>
#include <ethernauta/VoiceLink.h>

#include <algorithm>
#include <cmath>

namespace {
const juce::Identifier kSchemaVersionKey{"schemaVersion"};
} // namespace

EthernautaAudioProcessor::EthernautaAudioProcessor()
    : juce::AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "EthernautaState", ethernauta::plugin::createParameterLayout())
{
    using ethernauta::plugin::parameterId;
    using ethernauta::plugin::VoiceParam;
    for (int i = 0; i < ethernauta::plugin::kNumVoices; ++i) {
        auto& p = params_[static_cast<std::size_t>(i)];
        p.wave = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Wave));
        p.latch = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Latch));
        p.gain = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Gain));
        p.pitch = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Pitch));
        p.tuning = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Tuning));
        p.degree = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Degree));
        p.octave = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Octave));
        p.snap = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Snap));
        p.link = apvts_.getRawParameterValue(parameterId(i, VoiceParam::Link));
        p.toneChord = apvts_.getRawParameterValue(parameterId(i, VoiceParam::ToneChord));
        p.toneNote = apvts_.getRawParameterValue(parameterId(i, VoiceParam::ToneNote));
    }
    root_ = apvts_.getRawParameterValue(ethernauta::plugin::kRootParamId);
    snapHysteresis_ = apvts_.getRawParameterValue(ethernauta::plugin::kSnapHysteresisParamId);
    for (int c = 0; c < ethernauta::plugin::kNumChoirs; ++c)
        choirChord_[static_cast<std::size_t>(c)] = apvts_.getRawParameterValue(ethernauta::plugin::kChoirChordParamIds[c]);
    for (int c = 0; c < ethernauta::plugin::kNumChoirs; ++c)
        choirOn_[static_cast<std::size_t>(c)] = apvts_.getRawParameterValue(ethernauta::plugin::kChoirOnParamIds[c]);
    for (int c = 0; c < ethernauta::plugin::kNumChoirs; ++c)
        choirRoot_[static_cast<std::size_t>(c)] = apvts_.getRawParameterValue(ethernauta::plugin::kChoirRootParamIds[c]);
    choirDrift_ = apvts_.getRawParameterValue(ethernauta::plugin::kChoirDriftParamId);
    masterGain_ = apvts_.getRawParameterValue(ethernauta::plugin::kMasterGainParamId);
    // Each voice drifts on its own LFO (rates and phases follow the voice index).
    for (std::size_t i = 0; i < voices_.size(); ++i) voices_[i].setDriftVoiceIndex(static_cast<int>(i));
    apvts_.state.setProperty(kSchemaVersionKey, ethernauta::plugin::kStateSchemaVersion, nullptr);
}

void EthernautaAudioProcessor::prepareToPlay(double sampleRate, int /*maximumExpectedSamplesPerBlock*/)
{
    for (auto& v : voices_)
        v.prepare(sampleRate);
    // Start at the current master level (no fade-in from the wrong gain).
    master_.prepare(sampleRate);
    master_.setGainDb(masterGain_->load(std::memory_order_relaxed));
    master_.snap();
}

bool EthernautaAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet().isDisabled()
           && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void EthernautaAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numChannels <= 0 || numSamples <= 0) return;

    // Voices render additively into channel 0, which is mirrored to the other channels afterwards.
    // Every voice is tuned from the one shared root; the voice glides to the resulting frequency.
    tuner_.setRoot(static_cast<double>(root_->load(std::memory_order_relaxed)));
    const double snapHysteresis = static_cast<double>(snapHysteresis_->load(std::memory_order_relaxed));
    const float choirDriftCents = choirDrift_->load(std::memory_order_relaxed);
    // Voice linking: snapshot every voice's stored values and link choice from the atomics (fixed-size
    // stack arrays, no allocation), then let each voice play either its own or its source's values. The
    // stored parameters are only read, never written.
    constexpr int kVoices = ethernauta::plugin::kNumVoices;
    std::array<ethernauta::LinkedVoiceSettings, kVoices> stored;
    std::array<int, kVoices> linkChoices{};
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        const auto& p = params_[i];
        auto& s = stored[i];
        s.wave = p.wave->load(std::memory_order_relaxed);
        s.gain = p.gain->load(std::memory_order_relaxed);
        s.pitch = p.pitch->load(std::memory_order_relaxed);
        s.tuning = p.tuning->load(std::memory_order_relaxed);
        s.degree = p.degree->load(std::memory_order_relaxed);
        s.octave = p.octave->load(std::memory_order_relaxed);
        s.snap = p.snap->load(std::memory_order_relaxed);
        s.toneChord = p.toneChord->load(std::memory_order_relaxed);
        s.toneNote = p.toneNote->load(std::memory_order_relaxed);
        s.latch = p.latch->load(std::memory_order_relaxed) >= 0.5f;
        linkChoices[i] = static_cast<int>(std::lround(p.link->load(std::memory_order_relaxed)));
    }
    // The chord globals, read ONCE per block (outside the voice loop) from the atomics. An off chord takes no
    // voices: the chords that remain fill the voices in order (see resolveChoirSlot). The roots are raw
    // (11 = Follow the global root; the core sanitises).
    ethernauta::plugin::ChordGlobals chordGlobals;
    for (std::size_t c = 0; c < static_cast<std::size_t>(ethernauta::plugin::kNumChoirs); ++c) {
        chordGlobals.chords[c] = ethernauta::plugin::chordFromRaw(choirChord_[c]->load(std::memory_order_relaxed));
        chordGlobals.on[c] = choirOn_[c]->load(std::memory_order_relaxed) >= 0.5f;
        chordGlobals.roots[c] = static_cast<double>(choirRoot_[c]->load(std::memory_order_relaxed));
    }
    float* left = buffer.getWritePointer(0);
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        // Link resolution first; the chord globals are assigned after it inside makeVoiceTuning, so a follower
        // takes its source's settings but never copies the (global) chord values.
        const auto s = ethernauta::resolveLinkedSettings(static_cast<int>(i), linkChoices.data(), stored.data(), kVoices);
        const ethernauta::VoiceTuning vt = ethernauta::plugin::makeVoiceTuning(s, chordGlobals, snapHysteresis);
        const double freeHz = ethernauta::pitchToHz(s.pitch, 0.0f);

        auto& voice = voices_[i];
        voice.setWaveform(ethernauta::waveformFromIndex(static_cast<int>(std::lround(s.wave))));
        voice.setGainDb(s.gain);
        voice.setFrequencyHz(tuner_.targetHz(static_cast<int>(i), vt, freeHz));
        // Drift belongs to voices actually inside a chord: Choir mode and a chord slot. Every other voice
        // (other modes, or a Choir-tuned leftover that plays like Free) passes depth 0 (exactly no drift).
        // The slot comes from the same VoiceTuning the engine used, so the two cannot drift apart.
        const bool inChord = ethernauta::resolveChoirSlot(vt.choirChords[0], vt.choirChords[1], static_cast<int>(i),
                                                          vt.choirOn[0], vt.choirOn[1]).inChoir();
        voice.setDriftDepth(vt.mode == ethernauta::TuningMode::Choir && inChord ? choirDriftCents : 0.0f);
        voice.setLatched(s.latch); // last: the rest is final when the gate opens
        voice.process(left, numSamples);
    }
    // Headroom safeguard for the additive mix of all voices (see MasterStage.h).
    ethernauta::applyMasterStage(left, numSamples);
    // Master volume comes after the tanh stage (never boosts, so the output stays within [-1, 1]); it is
    // applied once to channel 0, which is mirrored below, so every output channel gets the same gain.
    master_.setGainDb(masterGain_->load(std::memory_order_relaxed));
    master_.process(left, numSamples);
    for (int ch = 1; ch < numChannels; ++ch)
        buffer.copyFrom(ch, 0, buffer, 0, 0, numSamples);
}

juce::AudioProcessorEditor* EthernautaAudioProcessor::createEditor()
{
    return new EthernautaEditor(*this);
}

void EthernautaAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts_.copyState();
    state.setProperty(kSchemaVersionKey, ethernauta::plugin::kStateSchemaVersion, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void EthernautaAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0) return;
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts_.state.getType())) return;

    const int savedVersion = xml->getIntAttribute(kSchemaVersionKey.toString(), 0);
    apvts_.replaceState(juce::ValueTree::fromXml(*xml));
    // Migration: schema 1 predates the tuning engine, so its parameters take their defaults (Free
    // tuning, i.e. the pre-tuning behaviour). Newer versions are loaded best-effort: unknown
    // properties are ignored by the APVTS.
    if (savedVersion < 2) resetTuningParametersToDefaults();
    // Schema 3 added the snap controls: an older preset has none, so they take their defaults
    // (full snap, default hysteresis), which is exactly the behaviour before they existed.
    if (savedVersion < 3) resetSnapParametersToDefaults();
    // Schema 4 added choir tuning: an older preset has no chords (Major, the default, applies).
    if (savedVersion < 4) resetChoirParametersToDefaults();
    // Schema 5 added choir drift: an older preset has none, so it stays off (depth 0), as it sounded.
    if (savedVersion < 5) resetDriftParametersToDefaults();
    // Schema 6 added the master volume: an older preset has none, so it stays at 0 dB (unity), as it sounded.
    if (savedVersion < 6) resetMasterParameterToDefault();
    // Schema 7 added voice linking: an older preset has no links, so every voice stays unlinked, as it sounded.
    if (savedVersion < 7) resetLinkParametersToDefaults();
    // Schema 8 added the chord toggles: an older preset has none, so both chords stay on, as it sounded.
    if (savedVersion < 8) resetChoirOnParametersToDefaults();
    // Schema 9 added Chord Tone: an older preset has no chord/note choices, so every voice stays on Chord 1, Note 1.
    if (savedVersion < 9) resetToneParametersToDefaults();
    // Schema 10 added the per-chord roots: an older preset has none, so both chords Follow the global root, as it sounded.
    if (savedVersion < 10) resetChordRootParametersToDefaults();
    apvts_.state.setProperty(kSchemaVersionKey, ethernauta::plugin::kStateSchemaVersion, nullptr);
}

void EthernautaAudioProcessor::resetTuningParametersToDefaults()
{
    using ethernauta::plugin::parameterId;
    using ethernauta::plugin::VoiceParam;
    auto reset = [this](const std::string& id) {
        if (auto* p = apvts_.getParameter(id)) p->setValueNotifyingHost(p->getDefaultValue());
    };
    reset(ethernauta::plugin::kRootParamId);
    for (int i = 0; i < ethernauta::plugin::kNumVoices; ++i)
        for (const auto which : {VoiceParam::Tuning, VoiceParam::Degree, VoiceParam::Octave})
            reset(parameterId(i, which));
}

void EthernautaAudioProcessor::resetSnapParametersToDefaults()
{
    using ethernauta::plugin::parameterId;
    using ethernauta::plugin::VoiceParam;
    auto reset = [this](const std::string& id) {
        if (auto* p = apvts_.getParameter(id)) p->setValueNotifyingHost(p->getDefaultValue());
    };
    reset(ethernauta::plugin::kSnapHysteresisParamId);
    for (int i = 0; i < ethernauta::plugin::kNumVoices; ++i) reset(parameterId(i, VoiceParam::Snap));
}

void EthernautaAudioProcessor::resetChoirParametersToDefaults()
{
    for (const char* id : ethernauta::plugin::kChoirChordParamIds)
        if (auto* p = apvts_.getParameter(id)) p->setValueNotifyingHost(p->getDefaultValue());
}

void EthernautaAudioProcessor::resetDriftParametersToDefaults()
{
    if (auto* p = apvts_.getParameter(ethernauta::plugin::kChoirDriftParamId))
        p->setValueNotifyingHost(p->getDefaultValue());
}

void EthernautaAudioProcessor::resetMasterParameterToDefault()
{
    if (auto* p = apvts_.getParameter(ethernauta::plugin::kMasterGainParamId))
        p->setValueNotifyingHost(p->getDefaultValue());
}

void EthernautaAudioProcessor::resetLinkParametersToDefaults()
{
    for (int i = 0; i < ethernauta::plugin::kNumVoices; ++i)
        if (auto* p = apvts_.getParameter(ethernauta::plugin::parameterId(i, ethernauta::plugin::VoiceParam::Link)))
            p->setValueNotifyingHost(p->getDefaultValue());
}

void EthernautaAudioProcessor::resetChoirOnParametersToDefaults()
{
    for (const char* id : ethernauta::plugin::kChoirOnParamIds)
        if (auto* p = apvts_.getParameter(id)) p->setValueNotifyingHost(p->getDefaultValue());
}

void EthernautaAudioProcessor::resetToneParametersToDefaults()
{
    using ethernauta::plugin::parameterId;
    using ethernauta::plugin::VoiceParam;
    for (int i = 0; i < ethernauta::plugin::kNumVoices; ++i)
        for (const auto which : {VoiceParam::ToneChord, VoiceParam::ToneNote})
            if (auto* p = apvts_.getParameter(parameterId(i, which))) p->setValueNotifyingHost(p->getDefaultValue());
}

void EthernautaAudioProcessor::resetChordRootParametersToDefaults()
{
    // replaceState() leaves a parameter absent from the loaded state untouched, so reset explicitly.
    for (const char* id : ethernauta::plugin::kChoirRootParamIds)
        if (auto* p = apvts_.getParameter(id)) p->setValueNotifyingHost(p->getDefaultValue());
}

bool EthernautaAudioProcessor::allVoicesLatched() const noexcept
{
    for (const auto& p : params_)
        if (p.latch->load(std::memory_order_relaxed) < 0.5f) return false;
    return true;
}

void EthernautaAudioProcessor::setAllVoicesLatched(bool latched)
{
    using ethernauta::plugin::parameterId;
    using ethernauta::plugin::VoiceParam;
    for (int i = 0; i < ethernauta::plugin::kNumVoices; ++i) {
        const bool isLatched = params_[static_cast<std::size_t>(i)].latch->load(std::memory_order_relaxed) >= 0.5f;
        if (isLatched == latched) continue; // already there: no spurious automation event
        if (auto* p = apvts_.getParameter(parameterId(i, VoiceParam::Latch))) {
            p->beginChangeGesture();
            p->setValueNotifyingHost(latched ? 1.0f : 0.0f);
            p->endChangeGesture();
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new EthernautaAudioProcessor();
}
