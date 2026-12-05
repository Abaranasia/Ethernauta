#pragma once
#include <ethernauta/Choir.h>
#include <ethernauta/TuningEngine.h>

namespace ethernauta {

// What a voice is doing with respect to the two choirs, for display only (the voice panel's chord role badge).
struct VoiceChordRole {
    enum class Kind { Free, Member, FollowsNote };
    Kind kind = Kind::Free;
    int choir = -1;  // 0 or 1; -1 for Free
    int note = 0;    // zero-based chord member (Member) or effective chord note (FollowsNote)
    bool chordIsOff = false; // FollowsNote only: the followed chord is switched off
};

// The role of voice `voiceIndex` (zero-based) given its EFFECTIVE tuning mode and tone settings (the source's for a
// linked follower) and the global chord state:
//  - Choir tuning: Member of the chord slot the voice sits in (resolveChoirSlot), or Free when it is in no active slot;
//  - ChordTone tuning: FollowsNote of the chosen chord, with the effective note (a note past the chord's size, or a
//    negative one, is the root, as in chordToneRatio) and chordIsOff set when that chord is switched off (it keeps
//    following an off chord);
//  - any other tuning (or an out-of-range mode): Free.
// toneChoir 0 = choir 1, 1 = choir 2, anything else counts as choir 1. Pure, allocation-free, noexcept.
constexpr VoiceChordRole describeVoiceChordRole(int voiceIndex, TuningMode mode, ChoirChord chord1, ChoirChord chord2,
                                                bool choir1On, bool choir2On, int toneChoir, int toneNote) noexcept
{
    VoiceChordRole role{};
    if (mode == TuningMode::Choir) {
        const ChoirSlot slot = resolveChoirSlot(chord1, chord2, voiceIndex, choir1On, choir2On);
        if (slot.inChoir()) {
            role.kind = VoiceChordRole::Kind::Member;
            role.choir = slot.choir;
            role.note = slot.member;
        }
    } else if (mode == TuningMode::ChordTone) {
        const int choir = toneChoir == 1 ? 1 : 0;
        const ChoirChord chord = choir == 1 ? chord2 : chord1;
        role.kind = VoiceChordRole::Kind::FollowsNote;
        role.choir = choir;
        role.note = (toneNote >= 0 && toneNote < choirSize(chord)) ? toneNote : 0;
        role.chordIsOff = !(choir == 1 ? choir2On : choir1On);
    }
    return role;
}

} // namespace ethernauta
