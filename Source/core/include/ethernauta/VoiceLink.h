#pragma once

namespace ethernauta {

// Voice linking: a follower voice copies the settings of one source voice. The functions here are pure
// (no state, no allocation, no exceptions), so they are safe to call from the audio thread.
//
// A link choice is an integer per voice: 0 = None, k (1..numVoices) = follow voice k (1-based). Rules:
//  - a choice that is None, out of range, or names the voice itself is "no link";
//  - no chains: a voice that follows a source which itself has a valid link ignores its own link and
//    uses its own values;
//  - the follower's own stored values are never modified (the result is a copy), so unlinking brings
//    them back.

inline constexpr int kNoLinkSource = -1;

// Zero-based index of the voice that `voiceIndex` copies, or kNoLinkSource when it uses its own values.
// `linkChoices` holds the raw link choice of every voice.
inline int resolveLinkSource(int voiceIndex, const int* linkChoices, int numVoices) noexcept
{
    // The valid source of voice `v` if its choice names another voice, else kNoLinkSource.
    auto selected = [linkChoices, numVoices](int v) noexcept {
        const int choice = linkChoices[v];
        const int source = choice - 1;
        return (choice >= 1 && choice <= numVoices && source != v) ? source : kNoLinkSource;
    };
    const int source = selected(voiceIndex);
    if (source == kNoLinkSource) return kNoLinkSource;
    return selected(source) == kNoLinkSource ? source : kNoLinkSource;
}

// The per-voice values a link can copy (raw parameter values), plus the latch, which a link never copies.
struct LinkedVoiceSettings {
    float wave = 0.0f;
    float gain = 0.0f;
    float pitch = 0.0f;
    float tuning = 0.0f;
    float degree = 0.0f;
    float octave = 0.0f;
    float snap = 0.0f;
    float toneChord = 0.0f; // Chord Tone tuning: which choir's chord (0 = choir 1, 1 = choir 2)
    float toneNote = 0.0f;  // Chord Tone tuning: which note of that chord (0 = root)
    bool latch = false; // per voice, never taken from the source
};

// The settings voice `voiceIndex` should play: the source's linked values (own latch kept) when it has a
// valid link, otherwise its own settings. `own` holds the stored settings of every voice.
inline LinkedVoiceSettings resolveLinkedSettings(int voiceIndex, const int* linkChoices, const LinkedVoiceSettings* own,
                                                 int numVoices) noexcept
{
    LinkedVoiceSettings result = own[voiceIndex];
    const int source = resolveLinkSource(voiceIndex, linkChoices, numVoices);
    if (source == kNoLinkSource) return result;
    result = own[source];
    result.latch = own[voiceIndex].latch;
    return result;
}

} // namespace ethernauta
