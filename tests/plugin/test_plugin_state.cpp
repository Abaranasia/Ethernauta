#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

using namespace plugintest;
namespace ep = ethernauta::plugin;

namespace {
juce::MemoryBlock saveState(EthernautaAudioProcessor& p)
{
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    return mb;
}

void expectAllDefaults(EthernautaAudioProcessor& p)
{
    EthernautaAudioProcessor fresh;
    for (const auto& id : allExpectedIds(ep::kNumVoices)) {
        INFO(id);
        CHECK(raw(p, id) == raw(fresh, id));
    }
}
} // namespace

TEST_CASE("State round-trips every parameter of every voice", "[plugin][state]")
{
    EthernautaAudioProcessor a;
    EthernautaAudioProcessor defaults;
    for (int v = 0; v < ep::kNumVoices; ++v) {
        setPlain(a, voiceId(v, "wave"), static_cast<float>(v % 3 + 1));
        setPlain(a, voiceId(v, "latch"), v % 2 == 0 ? 1.0f : 0.0f);
        setPlain(a, voiceId(v, "gain"), -3.5f - 4.0f * static_cast<float>(v));
        setPlain(a, voiceId(v, "pitch"), 50.25f + 3.0f * static_cast<float>(v));
        setPlain(a, voiceId(v, "tuning"), static_cast<float>(v % 3 + 1));
        setPlain(a, voiceId(v, "degree"), static_cast<float>(3 + 5 * v));
        setPlain(a, voiceId(v, "octave"), static_cast<float>(v % 7 - 3 == 0 ? 2 : v % 7 - 3));
    }
    setPlain(a, "root", 52.0f);
    for (int v = 0; v < ep::kNumVoices; ++v) setPlain(a, voiceId(v, "snap"), 0.1f * static_cast<float>(v));
    setPlain(a, "snap_hysteresis", 17.0f);
    setPlain(a, "choir1_chord", 2.0f);
    setPlain(a, "choir2_chord", 3.0f);
    setPlain(a, "choir_drift", 4.5f);
    setPlain(a, "master_gain", -12.5f);
    for (int v = 0; v < ep::kNumVoices; ++v) setPlain(a, voiceId(v, "link"), static_cast<float>(v + 1));
    setPlain(a, "choir1_on", 0.0f);
    setPlain(a, "choir2_on", 0.0f);
    for (int v = 0; v < ep::kNumVoices; ++v) {
        setPlain(a, voiceId(v, "tonechord"), 1.0f); // Chord 2 on every voice (the default is Chord 1)
        setPlain(a, voiceId(v, "tonenote"), static_cast<float>(1 + v % 3));
    }
    setPlain(a, "choir1_root", 52.0f); // chord 1 on E3 (the default, 11, is Follow)
    setPlain(a, "choir2_root", 60.0f);
    setPlain(a, voiceId(5, "tuning"), 4.0f); // the appended Choir mode round-trips too
    setPlain(a, voiceId(4, "tuning"), 5.0f); // and so does Chord Tone
    // The test must not pass vacuously: the non-default values really are in place.
    for (const auto& id : allExpectedIds(ep::kNumVoices)) {
        INFO(id);
        if (id.find("_latch") != std::string::npos && raw(a, id) == 0.0f) continue; // odd voices stay off
        CHECK(raw(a, id) != raw(defaults, id));
    }

    const auto saved = saveState(a);
    REQUIRE(saved.getSize() > 0);

    EthernautaAudioProcessor b;
    b.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (const auto& id : allExpectedIds(ep::kNumVoices)) {
        INFO(id);
        CHECK(raw(b, id) == raw(a, id));
    }

    // Schema version survives: present in the serialised blob and on the restored tree.
    const auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("schemaVersion", -1) == ep::kStateSchemaVersion);
    CHECK(static_cast<int>(b.getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);

    // Saving the restored processor reproduces the same blob.
    const auto again = saveState(b);
    CHECK(again == saved);
}

TEST_CASE("Older and newer schema versions load without losing parameters", "[plugin][state]")
{
    EthernautaAudioProcessor a;
    setPlain(a, "v3_gain", -20.0f);
    setPlain(a, "v6_pitch", 80.0f);
    const auto saved = saveState(a);
    auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    REQUIRE(xml != nullptr);

    for (const int version : {0, 99}) {
        xml->setAttribute("schemaVersion", version);
        juce::MemoryBlock blob;
        juce::AudioProcessor::copyXmlToBinary(*xml, blob);
        EthernautaAudioProcessor b;
        b.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        CHECK(raw(b, "v3_gain") == Catch::Approx(-20.0f));
        CHECK(raw(b, "v6_pitch") == Catch::Approx(80.0f));
        // The loaded tree is re-stamped with the current schema version.
        CHECK(static_cast<int>(b.getValueTreeState().state.getProperty("schemaVersion", -1))
              == ep::kStateSchemaVersion);
    }
}

TEST_CASE("State saved by schema 1 (before the tuning engine) loads with tuning defaults", "[plugin][state][migration]")
{
    // Build the XML exactly as schema 1 wrote it: version 1 and only the four per-voice parameters.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 1);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    for (int v = 0; v < ep::kNumVoices; ++v) {
        add(voiceId(v, "wave"), 2.0);
        add(voiceId(v, "latch"), v % 2 == 0 ? 1.0 : 0.0);
        add(voiceId(v, "gain"), -9.0 - v);
        add(voiceId(v, "pitch"), 40.0 + v);
    }
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    // The target processor already has non-default tuning, which an old preset must reset.
    EthernautaAudioProcessor p;
    setPlain(p, "root", 60.0f);
    for (int v = 0; v < ep::kNumVoices; ++v) {
        setPlain(p, voiceId(v, "tuning"), 2.0f);
        setPlain(p, voiceId(v, "degree"), 10.0f);
        setPlain(p, voiceId(v, "octave"), 2.0f);
    }
    p.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));

    EthernautaAudioProcessor defaults;
    for (const auto& id : expectedTuningIds(ep::kNumVoices)) {
        INFO(id);
        CHECK(raw(p, id) == raw(defaults, id));
    }
    for (int v = 0; v < ep::kNumVoices; ++v) {
        INFO("voice " << v + 1);
        CHECK(raw(p, voiceId(v, "wave")) == 2.0f);
        CHECK(raw(p, voiceId(v, "latch")) == (v % 2 == 0 ? 1.0f : 0.0f));
        CHECK(raw(p, voiceId(v, "gain")) == Catch::Approx(-9.0f - static_cast<float>(v)));
        CHECK(raw(p, voiceId(v, "pitch")) == Catch::Approx(40.0f + static_cast<float>(v)));
    }
    CHECK(static_cast<int>(p.getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
    CHECK(ep::kStateSchemaVersion == 10);

    // Re-saving writes the new schema.
    juce::MemoryBlock again;
    p.getStateInformation(again);
    const auto saved = juce::AudioProcessor::getXmlFromBinary(again.getData(), static_cast<int>(again.getSize()));
    REQUIRE(saved != nullptr);
    CHECK(saved->getIntAttribute("schemaVersion", -1) == ep::kStateSchemaVersion);
}

TEST_CASE("State saved before the snap controls (schema 2) loads with snap defaults", "[plugin][state][migration]")
{
    // Build the XML exactly as schema 2 wrote it: version 2, no snap parameters at all.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 2);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    for (int v = 0; v < ep::kNumVoices; ++v) {
        add(voiceId(v, "gain"), -9.0 - v);
        add(voiceId(v, "tuning"), 2.0);
    }
    add("root", 50.0);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    // A fresh instance (what a host creates) and one that already has non-default snap values.
    EthernautaAudioProcessor fresh;
    EthernautaAudioProcessor used;
    for (int v = 0; v < ep::kNumVoices; ++v) setPlain(used, voiceId(v, "snap"), 0.25f);
    setPlain(used, "snap_hysteresis", 20.0f);

    for (auto* p : {&fresh, &used}) {
        p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        for (int v = 0; v < ep::kNumVoices; ++v) {
            INFO("voice " << v + 1);
            CHECK(raw(*p, voiceId(v, "snap")) == Catch::Approx(1.0f));
            CHECK(raw(*p, voiceId(v, "gain")) == Catch::Approx(-9.0f - static_cast<float>(v)));
            CHECK(raw(*p, voiceId(v, "tuning")) == 2.0f);
        }
        CHECK(raw(*p, "snap_hysteresis") == Catch::Approx(3.0f));
        CHECK(raw(*p, "root") == Catch::Approx(50.0f));
    }
}

TEST_CASE("State saved before choir tuning (schema 3) loads with choir defaults", "[plugin][state][migration]")
{
    // Build the XML exactly as schema 3 wrote it: version 3, snap controls present, no choir chords.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 3);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    for (int v = 0; v < ep::kNumVoices; ++v) {
        add(voiceId(v, "gain"), -9.0 - v);
        add(voiceId(v, "tuning"), 3.0); // Degree: an old index that must keep its meaning
        add(voiceId(v, "snap"), 0.5);
    }
    add("root", 50.0);
    add("snap_hysteresis", 12.0);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    EthernautaAudioProcessor fresh;
    EthernautaAudioProcessor used;
    setPlain(used, "choir1_chord", 3.0f);
    setPlain(used, "choir2_chord", 1.0f);

    for (auto* p : {&fresh, &used}) {
        p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        CHECK(raw(*p, "choir1_chord") == 0.0f);
        CHECK(raw(*p, "choir2_chord") == 0.0f);
        for (int v = 0; v < ep::kNumVoices; ++v) {
            INFO("voice " << v + 1);
            CHECK(raw(*p, voiceId(v, "tuning")) == 3.0f);
            CHECK(raw(*p, voiceId(v, "snap")) == Catch::Approx(0.5f));
            CHECK(raw(*p, voiceId(v, "gain")) == Catch::Approx(-9.0f - static_cast<float>(v)));
        }
        CHECK(raw(*p, "snap_hysteresis") == Catch::Approx(12.0f));
        CHECK(raw(*p, "root") == Catch::Approx(50.0f));
        CHECK(static_cast<int>(p->getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
    }
}

TEST_CASE("State saved before choir drift (schema 4) loads with drift off", "[plugin][state][migration][drift]")
{
    // Build the XML exactly as schema 4 wrote it: version 4, choir chords present, no choir_drift.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 4);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    for (int v = 0; v < ep::kNumVoices; ++v) {
        add(voiceId(v, "gain"), -9.0 - v);
        add(voiceId(v, "tuning"), 4.0); // Choir
    }
    add("root", 50.0);
    add("choir1_chord", 2.0);
    add("choir2_chord", 3.0);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    EthernautaAudioProcessor fresh;
    EthernautaAudioProcessor used;
    setPlain(used, "choir_drift", 5.0f); // a non-default value that an older preset must reset

    for (auto* p : {&fresh, &used}) {
        p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        CHECK(raw(*p, "choir_drift") == 0.0f);
        CHECK(raw(*p, "choir1_chord") == 2.0f);
        CHECK(raw(*p, "choir2_chord") == 3.0f);
        for (int v = 0; v < ep::kNumVoices; ++v) {
            INFO("voice " << v + 1);
            CHECK(raw(*p, voiceId(v, "tuning")) == 4.0f);
            CHECK(raw(*p, voiceId(v, "gain")) == Catch::Approx(-9.0f - static_cast<float>(v)));
        }
        CHECK(raw(*p, "root") == Catch::Approx(50.0f));
        CHECK(raw(*p, "master_gain") == 0.0f);
        CHECK(static_cast<int>(p->getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
    }
}

TEST_CASE("State saved before the master volume (schema 5) loads with master at 0 dB",
          "[plugin][state][migration][master]")
{
    // Build the XML exactly as schema 5 wrote it: version 5, choir drift present, no master_gain.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 5);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    for (int v = 0; v < ep::kNumVoices; ++v) {
        add(voiceId(v, "gain"), -9.0 - v);
        add(voiceId(v, "latch"), 1.0);
    }
    add("root", 50.0);
    add("choir_drift", 3.5);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    EthernautaAudioProcessor fresh;
    EthernautaAudioProcessor used;
    setPlain(used, "master_gain", -20.0f); // a non-default value that an older preset must reset

    for (auto* p : {&fresh, &used}) {
        p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        CHECK(raw(*p, "master_gain") == 0.0f);
        CHECK(raw(*p, "choir_drift") == Catch::Approx(3.5f)); // the schema-5 parameters are kept
        CHECK(raw(*p, "root") == Catch::Approx(50.0f));
        CHECK(p->allVoicesLatched());
        for (int v = 0; v < ep::kNumVoices; ++v)
            CHECK(raw(*p, voiceId(v, "gain")) == Catch::Approx(-9.0f - static_cast<float>(v)));
        CHECK(static_cast<int>(p->getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
    }
}

TEST_CASE("State saved before voice linking (schema 6) loads with every link at None",
          "[plugin][state][migration][link]")
{
    // Build the XML exactly as schema 6 wrote it: version 6, master volume present, no link parameters.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 6);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    for (int v = 0; v < ep::kNumVoices; ++v) {
        add(voiceId(v, "gain"), -9.0 - v);
        add(voiceId(v, "latch"), 1.0);
    }
    add("master_gain", -6.0);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    EthernautaAudioProcessor fresh;
    EthernautaAudioProcessor used;
    for (int v = 0; v < ep::kNumVoices; ++v) setPlain(used, voiceId(v, "link"), 2.0f); // must be reset to None

    for (auto* p : {&fresh, &used}) {
        p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        for (int v = 0; v < ep::kNumVoices; ++v) {
            CHECK(raw(*p, voiceId(v, "link")) == 0.0f);
            CHECK(raw(*p, voiceId(v, "gain")) == Catch::Approx(-9.0f - static_cast<float>(v))); // schema-6 values kept
        }
        CHECK(raw(*p, "master_gain") == Catch::Approx(-6.0f));
        CHECK(p->allVoicesLatched());
        CHECK(static_cast<int>(p->getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
    }
}

TEST_CASE("Voice links round-trip through the state", "[plugin][state][link]")
{
    EthernautaAudioProcessor a;
    for (int v = 0; v < ep::kNumVoices; ++v) setPlain(a, voiceId(v, "link"), static_cast<float>((v + 2) % 7));
    const auto saved = saveState(a);
    EthernautaAudioProcessor b;
    b.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (int v = 0; v < ep::kNumVoices; ++v)
        CHECK(raw(b, voiceId(v, "link")) == static_cast<float>((v + 2) % 7));
}

TEST_CASE("State saved before the chord toggles (schema 7) loads with both chords on",
          "[plugin][state][migration][choir][toggle]")
{
    // Build the XML exactly as schema 7 wrote it: version 7, links present, no choir1_on / choir2_on.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 7);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    add(voiceId(0, "link"), 2.0);
    add("choir1_chord", 8.0);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    EthernautaAudioProcessor fresh;
    EthernautaAudioProcessor used;
    setPlain(used, "choir1_on", 0.0f); // must be reset to on
    setPlain(used, "choir2_on", 0.0f);
    for (auto* p : {&fresh, &used}) {
        p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        CHECK(raw(*p, "choir1_on") == 1.0f);
        CHECK(raw(*p, "choir2_on") == 1.0f);
        CHECK(raw(*p, voiceId(0, "link")) == 2.0f); // the schema-7 values are kept
        CHECK(raw(*p, "choir1_chord") == 8.0f);
        CHECK(static_cast<int>(p->getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
    }
}

TEST_CASE("The chord toggles round-trip through the state", "[plugin][state][choir][toggle]")
{
    EthernautaAudioProcessor a;
    setPlain(a, "choir1_on", 0.0f);
    const auto saved = saveState(a);
    EthernautaAudioProcessor b;
    b.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(raw(b, "choir1_on") == 0.0f);
    CHECK(raw(b, "choir2_on") == 1.0f);
}

TEST_CASE("Empty, null and malformed state leaves defaults untouched", "[plugin][state]")
{
    EthernautaAudioProcessor p;

    p.setStateInformation(nullptr, 0);
    p.setStateInformation(nullptr, 16);
    const char byte = 'x';
    p.setStateInformation(&byte, 0);
    p.setStateInformation(&byte, -5);
    expectAllDefaults(p);

    unsigned char garbage[64];
    for (std::size_t i = 0; i < sizeof(garbage); ++i) garbage[i] = static_cast<unsigned char>(i * 37u + 11u);
    p.setStateInformation(garbage, static_cast<int>(sizeof(garbage)));
    expectAllDefaults(p);

    // Truncated valid blob.
    EthernautaAudioProcessor src;
    setPlain(src, "v1_gain", -30.0f);
    const auto saved = saveState(src);
    p.setStateInformation(saved.getData(), static_cast<int>(saved.getSize() / 2));
    expectAllDefaults(p);
}

TEST_CASE("Foreign XML state is ignored", "[plugin][state]")
{
    EthernautaAudioProcessor p;
    juce::XmlElement foreign("SomeOtherPlugin");
    foreign.setAttribute("schemaVersion", 1);
    auto* child = foreign.createNewChildElement("PARAM");
    child->setAttribute("id", "v1_gain");
    child->setAttribute("value", -40.0);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(foreign, blob);
    p.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    expectAllDefaults(p);

    // Plain (non-binary-wrapped) XML text is not the plugin's format either.
    const juce::String text = "<EthernautaState/>";
    p.setStateInformation(text.toRawUTF8(), static_cast<int>(text.getNumBytesAsUTF8()));
    expectAllDefaults(p);
}

TEST_CASE("Right tag with unknown and out-of-range parameters is handled safely", "[plugin][state]")
{
    EthernautaAudioProcessor p;
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", ep::kStateSchemaVersion);
    auto add = [&xml](const char* id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", id);
        e->setAttribute("value", value);
    };
    add("v1_gain", 1.0e9);
    add("v2_pitch", -1.0e9);
    add("v3_wave", 77.0);
    add("v99_gain", 3.0); // no such voice
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);
    p.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));

    CHECK(raw(p, "v1_gain") <= 6.0f);
    CHECK(raw(p, "v2_pitch") >= ep::kPitchMinNote);
    CHECK(raw(p, "v3_wave") >= 0.0f);
    CHECK(raw(p, "v3_wave") <= static_cast<float>(ethernauta::kNumWaveforms - 1));
    CHECK(p.getParameters().size() == ep::kTotalParams);

    // And the processor still renders finite audio afterwards.
    prepare(p, 48000.0, 512);
    CHECK(allFinite(render(p, 4096, 512).left));
}

TEST_CASE("Appended chord choices keep every stored chord index and round-trip the new ones",
          "[plugin][state][choir]")
{
    // The chord list grew without a schema bump of its own: APVTS stores the denormalised choice index, so a state written when the
    // list had four chords loads to the same chord now that it has ten.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 7);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    add("choir1_chord", 3.0); // Supermajor, the last chord of the original list
    add("choir2_chord", 2.0); // Septimal Minor
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    EthernautaAudioProcessor p;
    p.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(raw(p, "choir1_chord") == 3.0f);
    CHECK(raw(p, "choir2_chord") == 2.0f);
    const auto& c1 = *p.getValueTreeState().getParameter("choir1_chord");
    CHECK(c1.getText(c1.convertTo0to1(raw(p, "choir1_chord")), 32) == "Supermajor");

    // The new chords survive a save/load round trip.
    EthernautaAudioProcessor src;
    setPlain(src, "choir1_chord", 9.0f);
    setPlain(src, "choir2_chord", 6.0f);
    juce::MemoryBlock saved;
    src.getStateInformation(saved);
    EthernautaAudioProcessor dst;
    dst.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(raw(dst, "choir1_chord") == 9.0f);
    CHECK(raw(dst, "choir2_chord") == 6.0f);
    CHECK(static_cast<int>(dst.getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
}

TEST_CASE("State saved before Chord Tone (schema 8) loads with every voice on Chord 1, Note 1",
          "[plugin][state][migration][tone]")
{
    // Build the XML exactly as schema 8 wrote it: version 8, chord toggles present, no tonechord/tonenote.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 8);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    for (int v = 0; v < ep::kNumVoices; ++v) {
        add(voiceId(v, "tuning"), 4.0); // Choir
        add(voiceId(v, "gain"), -9.0 - v);
    }
    add("choir1_on", 0.0);
    add("choir2_chord", 7.0);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    EthernautaAudioProcessor fresh;
    EthernautaAudioProcessor used;
    for (int v = 0; v < ep::kNumVoices; ++v) { // non-default values that an older preset must reset
        setPlain(used, voiceId(v, "tonechord"), 1.0f);
        setPlain(used, voiceId(v, "tonenote"), 3.0f);
    }
    for (auto* p : {&fresh, &used}) {
        p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        for (int v = 0; v < ep::kNumVoices; ++v) {
            INFO("voice " << v + 1);
            CHECK(raw(*p, voiceId(v, "tonechord")) == 0.0f); // Chord 1
            CHECK(raw(*p, voiceId(v, "tonenote")) == 0.0f);  // Note 1
            CHECK(raw(*p, voiceId(v, "tuning")) == 4.0f);    // the schema-8 values are kept
            CHECK(raw(*p, voiceId(v, "gain")) == Catch::Approx(-9.0f - static_cast<float>(v)));
        }
        CHECK(raw(*p, "choir1_on") == 0.0f);
        CHECK(raw(*p, "choir2_chord") == 7.0f);
        CHECK(static_cast<int>(p->getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
    }
}

TEST_CASE("State saved before the chord roots (schema 9) loads with both chords on Follow",
          "[plugin][state][migration][chordroot]")
{
    // Build the XML as schema 9 wrote it: version 9, no choir*_root entries at all.
    juce::XmlElement xml("EthernautaState");
    xml.setAttribute("schemaVersion", 9);
    auto add = [&xml](const std::string& id, double value) {
        auto* e = xml.createNewChildElement("PARAM");
        e->setAttribute("id", juce::String(id));
        e->setAttribute("value", value);
    };
    for (int v = 0; v < ep::kNumVoices; ++v) {
        add(voiceId(v, "tuning"), 4.0); // Choir
        add(voiceId(v, "gain"), -9.0 - v);
    }
    add("choir1_chord", 3.0);
    add("choir2_on", 0.0);
    add("root", 50.0);
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);

    EthernautaAudioProcessor fresh;
    EthernautaAudioProcessor used;
    setPlain(used, "choir1_root", 52.0f); // non-default values that an older preset must reset
    setPlain(used, "choir2_root", 60.0f);
    REQUIRE(raw(used, "choir1_root") == 52.0f);
    for (auto* p : {&fresh, &used}) {
        p->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        CHECK(raw(*p, "choir1_root") == static_cast<float>(ethernauta::kChordRootFollow));
        CHECK(raw(*p, "choir2_root") == static_cast<float>(ethernauta::kChordRootFollow));
        // The rest of the schema-9 state is preserved.
        for (int v = 0; v < ep::kNumVoices; ++v) {
            INFO("voice " << v + 1);
            CHECK(raw(*p, voiceId(v, "tuning")) == 4.0f);
            CHECK(raw(*p, voiceId(v, "gain")) == Catch::Approx(-9.0f - static_cast<float>(v)));
        }
        CHECK(raw(*p, "choir1_chord") == 3.0f);
        CHECK(raw(*p, "choir2_on") == 0.0f);
        CHECK(raw(*p, "root") == 50.0f);
        CHECK(static_cast<int>(p->getValueTreeState().state.getProperty("schemaVersion", -1)) == ep::kStateSchemaVersion);
    }
}

TEST_CASE("Chord roots round-trip through the state and schema 10 state keeps them on load",
          "[plugin][state][chordroot]")
{
    EthernautaAudioProcessor a;
    setPlain(a, "choir1_root", 52.0f); // E3
    // choir2_root stays on Follow: both an explicit root and the sentinel must survive.
    const auto saved = saveState(a);
    EthernautaAudioProcessor b;
    setPlain(b, "choir2_root", 70.0f); // a stale value the load must overwrite
    b.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(raw(b, "choir1_root") == 52.0f);
    CHECK(raw(b, "choir2_root") == static_cast<float>(ethernauta::kChordRootFollow));

    // And the other way round.
    EthernautaAudioProcessor c;
    setPlain(c, "choir2_root", 96.0f);
    const auto saved2 = saveState(c);
    EthernautaAudioProcessor d;
    setPlain(d, "choir1_root", 40.0f);
    d.setStateInformation(saved2.getData(), static_cast<int>(saved2.getSize()));
    CHECK(raw(d, "choir1_root") == static_cast<float>(ethernauta::kChordRootFollow));
    CHECK(raw(d, "choir2_root") == 96.0f);
}

TEST_CASE("Chord Tone choices round-trip through the state, and schema 9 state keeps them on load",
          "[plugin][state][tone]")
{
    EthernautaAudioProcessor a;
    for (int v = 0; v < ep::kNumVoices; ++v) {
        setPlain(a, voiceId(v, "tuning"), 5.0f);
        setPlain(a, voiceId(v, "tonechord"), static_cast<float>(v % 2));
        setPlain(a, voiceId(v, "tonenote"), static_cast<float>(v % 4));
    }
    const auto saved = saveState(a);
    EthernautaAudioProcessor b;
    b.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (int v = 0; v < ep::kNumVoices; ++v) {
        CHECK(raw(b, voiceId(v, "tuning")) == 5.0f);
        CHECK(raw(b, voiceId(v, "tonechord")) == static_cast<float>(v % 2));
        CHECK(raw(b, voiceId(v, "tonenote")) == static_cast<float>(v % 4));
    }
}
