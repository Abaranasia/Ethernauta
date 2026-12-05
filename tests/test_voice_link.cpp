#include <catch2/catch_test_macros.hpp>

#include <ethernauta/VoiceLink.h>

#include <array>

using namespace ethernauta;

namespace {
constexpr int kN = 6;
using Settings = std::array<LinkedVoiceSettings, kN>;
using Links = std::array<int, kN>;

// Every voice gets distinct values, so a copy from the wrong voice is visible.
Settings distinctSettings()
{
    Settings s{};
    for (int i = 0; i < kN; ++i) {
        const float f = static_cast<float>(i);
        auto& v = s[static_cast<std::size_t>(i)];
        v = LinkedVoiceSettings{};
        v.wave = f;
        v.gain = f + 0.5f;
        v.pitch = -10.0f - f;
        v.tuning = 40.0f + f;
        v.degree = f + 1.0f;
        v.octave = f - 3.0f;
        v.snap = 0.1f * f;
        v.toneChord = static_cast<float>(i % 2);
        v.toneNote = static_cast<float>(i % 4);
        v.latch = i % 2 == 0;
    }
    return s;
}

bool sameLinkedValues(const LinkedVoiceSettings& a, const LinkedVoiceSettings& b)
{
    return a.wave == b.wave && a.gain == b.gain && a.pitch == b.pitch && a.tuning == b.tuning
           && a.degree == b.degree && a.octave == b.octave && a.snap == b.snap && a.toneChord == b.toneChord
           && a.toneNote == b.toneNote;
}
} // namespace

TEST_CASE("resolveLinkSource: None and out-of-range choices mean no source", "[link]")
{
    Links links{};
    for (int i = 0; i < kN; ++i) CHECK(resolveLinkSource(i, links.data(), kN) == kNoLinkSource);
    links[2] = -1;
    CHECK(resolveLinkSource(2, links.data(), kN) == kNoLinkSource);
    links[2] = kN + 1;
    CHECK(resolveLinkSource(2, links.data(), kN) == kNoLinkSource);
}

TEST_CASE("resolveLinkSource: choice k means voice k (1-based) and returns its zero-based index", "[link]")
{
    Links links{};
    links[3] = 1; // voice 4 follows voice 1
    CHECK(resolveLinkSource(3, links.data(), kN) == 0);
    links[3] = kN; // voice 4 follows voice 6
    CHECK(resolveLinkSource(3, links.data(), kN) == kN - 1);
}

TEST_CASE("resolveLinkSource: selecting itself is ignored", "[link]")
{
    Links links{};
    links[2] = 3; // voice 3 selects "V3"
    CHECK(resolveLinkSource(2, links.data(), kN) == kNoLinkSource);
}

TEST_CASE("resolveLinkSource: no chains, a follower of a linked voice uses its own values", "[link]")
{
    Links links{};
    links[1] = 3; // voice 2 follows voice 3 ...
    links[2] = 1; // ... which itself follows voice 1
    CHECK(resolveLinkSource(1, links.data(), kN) == kNoLinkSource);
    CHECK(resolveLinkSource(2, links.data(), kN) == 0); // voice 3 follows voice 1, which is a plain source
}

TEST_CASE("resolveLinkSource: a source whose own selection is itself counts as unlinked", "[link]")
{
    Links links{};
    links[0] = 1; // voice 1 selects itself: ignored, so it is a plain source
    links[1] = 1; // voice 2 follows voice 1
    CHECK(resolveLinkSource(1, links.data(), kN) == 0);
}

TEST_CASE("resolveLinkSource: two voices following each other are both ignored", "[link]")
{
    Links links{};
    links[0] = 2;
    links[1] = 1;
    CHECK(resolveLinkSource(0, links.data(), kN) == kNoLinkSource);
    CHECK(resolveLinkSource(1, links.data(), kN) == kNoLinkSource);
}

TEST_CASE("resolveLinkedSettings: with no link every voice keeps its own settings", "[link]")
{
    const Settings own = distinctSettings();
    const Links links{};
    for (int i = 0; i < kN; ++i) {
        const auto r = resolveLinkedSettings(i, links.data(), own.data(), kN);
        CHECK(sameLinkedValues(r, own[static_cast<std::size_t>(i)]));
        CHECK(r.latch == own[static_cast<std::size_t>(i)].latch);
    }
}

TEST_CASE("resolveLinkedSettings: a valid link copies every linked value but not the latch", "[link]")
{
    const Settings own = distinctSettings();
    Links links{};
    links[1] = 1; // voice 2 follows voice 1 (voice 1 is latched, voice 2 is not)
    const auto r = resolveLinkedSettings(1, links.data(), own.data(), kN);
    CHECK(sameLinkedValues(r, own[0]));
    CHECK(r.latch == own[1].latch);
    CHECK(r.latch != own[0].latch);
    // The source and unrelated voices are untouched.
    CHECK(sameLinkedValues(resolveLinkedSettings(0, links.data(), own.data(), kN), own[0]));
    CHECK(sameLinkedValues(resolveLinkedSettings(4, links.data(), own.data(), kN), own[4]));
}

TEST_CASE("resolveLinkedSettings: self link and link to a linked voice keep the own values", "[link]")
{
    const Settings own = distinctSettings();
    Links links{};
    links[2] = 3; // self
    CHECK(sameLinkedValues(resolveLinkedSettings(2, links.data(), own.data(), kN), own[2]));
    links[4] = 2; // voice 5 follows voice 2 ...
    links[1] = 6; // ... which follows voice 6
    CHECK(sameLinkedValues(resolveLinkedSettings(4, links.data(), own.data(), kN), own[4]));
    CHECK(sameLinkedValues(resolveLinkedSettings(1, links.data(), own.data(), kN), own[5]));
}

TEST_CASE("resolveLinkedSettings: several followers of one source all copy it", "[link]")
{
    const Settings own = distinctSettings();
    Links links{};
    links[1] = 1;
    links[2] = 1;
    links[5] = 1;
    for (const int f : {1, 2, 5})
        CHECK(sameLinkedValues(resolveLinkedSettings(f, links.data(), own.data(), kN), own[0]));
}

TEST_CASE("resolveLinkedSettings: the inputs are never modified", "[link]")
{
    const Settings own = distinctSettings();
    Settings copy = own;
    Links links{};
    links[1] = 1;
    (void)resolveLinkedSettings(1, links.data(), copy.data(), kN);
    for (int i = 0; i < kN; ++i)
        CHECK(sameLinkedValues(copy[static_cast<std::size_t>(i)], own[static_cast<std::size_t>(i)]));
}

TEST_CASE("resolveLinkedSettings: a follower copies the chord tone choir and note too", "[link][tone]")
{
    Settings own = distinctSettings();
    own[0].tuning = 5.0f; // Chord Tone
    own[0].toneChord = 1.0f;
    own[0].toneNote = 2.0f;
    own[1].toneChord = 0.0f;
    own[1].toneNote = 0.0f;
    Links links{};
    links[1] = 1;
    const auto r = resolveLinkedSettings(1, links.data(), own.data(), kN);
    CHECK(r.tuning == 5.0f);
    CHECK(r.toneChord == 1.0f);
    CHECK(r.toneNote == 2.0f);
    // Unlinked voices keep their own chord tone values.
    CHECK(resolveLinkedSettings(3, links.data(), own.data(), kN).toneNote == own[3].toneNote);
}
