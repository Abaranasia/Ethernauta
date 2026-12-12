#include "VoicePanel.h"

#include "ParameterLayout.h"

#include <ethernauta/Tuning.h>
#include <ethernauta/TuningEngine.h>
#include <ethernauta/Waveform.h>

namespace {
void setupCaption(juce::Component& parent, juce::Label& label, const juce::String& text)
{
    label.setText(text, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setFont(juce::FontOptions(12.0f));
    parent.addAndMakeVisible(label);
}
} // namespace

juce::String chordRoleText(const ethernauta::VoiceChordRole& role)
{
    using Kind = ethernauta::VoiceChordRole::Kind;
    if (role.kind == Kind::Free) return "Free";
    // U+00B7 middle dot and U+2192 arrow, as UTF-8 escapes so the source stays ASCII.
    juce::String text = "Chord " + juce::String(role.choir + 1) + " " + juce::String::fromUTF8("\xc2\xb7") + " Note "
                        + juce::String(role.note + 1);
    if (role.kind == Kind::Member) return text;
    text = juce::String::fromUTF8("\xe2\x86\x92") + " " + text;
    return role.chordIsOff ? text + " (off)" : text;
}

ChordRoleBadge::ChordRoleBadge()
{
    setJustificationType(juce::Justification::centred);
    setFont(juce::FontOptions(12.0f, juce::Font::bold));
    setBorderSize(juce::BorderSize<int>(1, 4, 1, 4));
    setInterceptsMouseClicks(false, false);
    setRole({}, false);
}

void ChordRoleBadge::setRole(const ethernauta::VoiceChordRole& role, bool choirTuned)
{
    using Kind = ethernauta::VoiceChordRole::Kind;
    namespace colours = ethernauta::plugin::badgecolours;
    const juce::uint32 argb = role.kind == Kind::Free ? colours::kFree : (role.choir == 1 ? colours::kChord2 : colours::kChord1);
    const auto text = chordRoleText(role);
    // A Choir-tuned voice that is Free sits in no chord slot (worth explaining); other tunings are simply not chords.
    juce::String hint = choirTuned ? "No chord slot: playing own pitch" : "Not tied to a chord";
    if (role.kind == Kind::Member)
        hint = "Plays member " + juce::String(role.note + 1) + " of chord " + juce::String(role.choir + 1);
    else if (role.kind == Kind::FollowsNote)
        hint = "Follows note " + juce::String(role.note + 1) + " of chord " + juce::String(role.choir + 1)
               + (role.chordIsOff ? " (chord switched off)" : "");
    accent_ = juce::Colour(argb);
    setText(text, juce::dontSendNotification);
    setTooltip(hint);
    setTitle(text);
    setDescription(hint);
    repaint();
}

void ChordRoleBadge::paint(juce::Graphics& g)
{
    const auto box = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(accent_.withAlpha(0.25f));
    g.fillRoundedRectangle(box, 5.0f);
    g.setColour(accent_);
    g.drawRoundedRectangle(box, 5.0f, 1.5f);
    juce::Label::paint(g);
}

VoicePanel::VoicePanel(juce::AudioProcessorValueTreeState& apvts, int voiceIndex) : voiceIndex_(voiceIndex)
{
    using ethernauta::plugin::parameterId;
    using ethernauta::plugin::VoiceParam;

    title_.setText("Voice " + juce::String(voiceIndex + 1), juce::dontSendNotification);
    title_.setJustificationType(juce::Justification::centred);
    title_.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    addAndMakeVisible(title_);
    addAndMakeVisible(chordBadge_);

    // Item IDs are 1-based (0 means "no selection"); the attachment maps them to choice indices.
    for (int i = 0; i < ethernauta::kNumWaveforms; ++i)
        waveform_.addItem(ethernauta::waveformName(ethernauta::waveformFromIndex(i)), i + 1);
    addAndMakeVisible(waveform_);
    addAndMakeVisible(latch_);

    // Link selector: item IDs are 1-based, so item k+1 is "follow voice k" and the voice's own entry is
    // greyed out (a self-selection would be ignored anyway; it stays in the list so the choice list is stable).
    link_.addItemList(ethernauta::plugin::voiceLinkNames(), 1);
    link_.setItemEnabled(voiceIndex + 2, false);
    addAndMakeVisible(link_);
    setupCaption(*this, linkLabel_, "Link");

    tuning_.addItemList(ethernauta::plugin::tuningModeNames(), 1);
    tuning_.setTooltip("How this voice is tuned. 'In chord' makes it play a member of chord 1 or 2, by voice order.");
    addAndMakeVisible(tuning_);
    setupCaption(*this, tuningLabel_, "Tuning");
    setupCaption(*this, degreeLabel_, "Degree");
    for (int i = 0; i < ethernauta::kNumJustDegrees; ++i) {
        const auto& d = ethernauta::kJustTable[i];
        degree_.addItem(juce::String(d.num) + "/" + juce::String(d.den) + " " + d.name, i + 1);
    }
    addAndMakeVisible(degree_);
    const juce::String toneTip = "Which chord and which note this voice follows. Active when Tuning is Chord Tone.";
    toneChord_.addItemList(ethernauta::plugin::toneChordNames(), 1);
    toneChord_.setTooltip(toneTip);
    addAndMakeVisible(toneChord_);
    setupCaption(*this, toneChordLabel_, "Chord");
    toneNote_.addItemList(ethernauta::plugin::toneNoteNames(), 1);
    toneNote_.setTooltip(toneTip);
    addAndMakeVisible(toneNote_);
    setupCaption(*this, toneNoteLabel_, "Note");
    // Until the first showLinkSource() call (the editor makes one) the voice is unlinked on its own tuning.
    toneChord_.setEnabled(false);
    toneNote_.setEnabled(false);
    octave_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 36, 20);
    addAndMakeVisible(octave_);
    setupCaption(*this, octaveLabel_, "Oct");
    snap_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 20);
    snap_.setTextValueSuffix(" %");
    addAndMakeVisible(snap_);
    setupCaption(*this, snapLabel_, "Snap");

    gain_.setTextValueSuffix(" dB");
    addAndMakeVisible(gain_);
    pitch_.setTextValueSuffix("");
    addAndMakeVisible(pitch_);
    setupCaption(*this, gainLabel_, "Gain");
    setupCaption(*this, pitchLabel_, "Pitch");

    waveformAttachment_ = std::make_unique<ComboAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Wave), waveform_);
    latchAttachment_ = std::make_unique<ButtonAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Latch), latch_);
    gainAttachment_ = std::make_unique<SliderAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Gain), gain_);
    pitchAttachment_ = std::make_unique<SliderAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Pitch), pitch_);
    tuningAttachment_ = std::make_unique<ComboAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Tuning), tuning_);
    degreeAttachment_ = std::make_unique<ComboAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Degree), degree_);
    toneChordAttachment_ = std::make_unique<ComboAttachment>(apvts, parameterId(voiceIndex, VoiceParam::ToneChord), toneChord_);
    toneNoteAttachment_ = std::make_unique<ComboAttachment>(apvts, parameterId(voiceIndex, VoiceParam::ToneNote), toneNote_);
    octaveAttachment_ = std::make_unique<SliderAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Octave), octave_);
    snapAttachment_ = std::make_unique<SliderAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Snap), snap_);
    linkAttachment_ = std::make_unique<ComboAttachment>(apvts, parameterId(voiceIndex, VoiceParam::Link), link_);

    // Stale-push guard. SliderParameterAttachment pushes a host change into the knob with slider.setValue(v,
    // sendNotificationSync), which calls this synchronously (after the attachment's own listener). While the
    // readout is shown and the value differs from it, put the readout straight back: dontSendNotification does not
    // call onValueChange or the attachment again, so this cannot re-enter, and no async work is left behind.
    pitch_.onValueChange = [this] {
        if (!pitchShowsReadout_ || pitch_.getValue() == readoutValue_) return;
        pitch_.setValue(readoutValue_, juce::dontSendNotification);
        pitch_.repaint();
    };
}

void VoicePanel::showLinkSource(juce::AudioProcessorValueTreeState& apvts, int sourceVoice)
{
    using ethernauta::plugin::parameterId;
    using ethernauta::plugin::VoiceParam;
    const bool locked = sourceVoice >= 0;
    // The Degree selector and the pitch knob are enabled below: they depend on the tuning shown, not only on the link.
    for (juce::Component* c : std::initializer_list<juce::Component*>{&waveform_, &tuning_, &octave_, &snap_, &gain_})
        c->setEnabled(!locked);
    // The values this voice plays: the source's while linked, its own otherwise.
    const int shown = locked ? sourceVoice : voiceIndex_;
    auto plain = [&apvts, shown](VoiceParam which) {
        return apvts.getRawParameterValue(parameterId(shown, which))->load();
    };
    // Chord and Note matter only in Chord Tone tuning, and never on a follower (its values are display only).
    const int shownTuning = juce::roundToInt(plain(VoiceParam::Tuning));
    const bool toneActive = !locked && shownTuning == ethernauta::plugin::kTuningChordToneIndex;
    toneChord_.setEnabled(toneActive);
    toneNote_.setEnabled(toneActive);
    // The engine reads the degree only in Degree tuning (and never on a locked follower, whose values are display only).
    degree_.setEnabled(!locked && shownTuning == static_cast<int>(ethernauta::TuningMode::Degree));
    refreshChordBadge(apvts, shown);

    // While linked show the source's values; on the way back show this voice's own stored values again
    // (the attachments only push changes, so the controls are refreshed here by hand). Otherwise the
    // attachments keep the controls current and nothing is touched.
    if (locked || linkLocked_) {
        // dontSendNotification: the attachments are not told, so nothing is written to any parameter.
        waveform_.setSelectedItemIndex(juce::roundToInt(plain(VoiceParam::Wave)), juce::dontSendNotification);
        tuning_.setSelectedItemIndex(juce::roundToInt(plain(VoiceParam::Tuning)), juce::dontSendNotification);
        degree_.setSelectedItemIndex(juce::roundToInt(plain(VoiceParam::Degree)), juce::dontSendNotification);
        toneChord_.setSelectedItemIndex(juce::roundToInt(plain(VoiceParam::ToneChord)), juce::dontSendNotification);
        toneNote_.setSelectedItemIndex(juce::roundToInt(plain(VoiceParam::ToneNote)), juce::dontSendNotification);
        octave_.setValue(static_cast<double>(plain(VoiceParam::Octave)), juce::dontSendNotification);
        snap_.setValue(static_cast<double>(plain(VoiceParam::Snap)), juce::dontSendNotification);
        gain_.setValue(static_cast<double>(plain(VoiceParam::Gain)), juce::dontSendNotification);
        pitch_.setValue(static_cast<double>(plain(VoiceParam::Pitch)), juce::dontSendNotification);
    }
    linkLocked_ = locked;
    // Last, so the readout wins over the link push above (a follower shows the note it plays, not the source's pitch).
    refreshPitchReadout(apvts, shown, locked);
}

void VoicePanel::refreshPitchReadout(juce::AudioProcessorValueTreeState& apvts, int shownVoice, bool locked)
{
    namespace ep = ethernauta::plugin;
    using ep::VoiceParam;
    auto plain = [&apvts](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };

    // Build this voice's effective VoiceTuning exactly as processBlock does: the shown voice's (link-resolved)
    // settings, plus the global chord inputs. The editor never calls the engine; it only uses the pure helpers.
    ethernauta::LinkedVoiceSettings s;
    s.tuning = plain(ep::parameterId(shownVoice, VoiceParam::Tuning));
    s.degree = plain(ep::parameterId(shownVoice, VoiceParam::Degree));
    s.octave = plain(ep::parameterId(shownVoice, VoiceParam::Octave));
    s.toneChord = plain(ep::parameterId(shownVoice, VoiceParam::ToneChord));
    s.toneNote = plain(ep::parameterId(shownVoice, VoiceParam::ToneNote));
    ep::ChordGlobals globals;
    for (int c = 0; c < ep::kNumChoirs; ++c) {
        globals.chords[c] = ep::chordFromRaw(plain(ep::kChoirChordParamIds[c]));
        globals.on[c] = plain(ep::kChoirOnParamIds[c]) >= 0.5f;
        globals.roots[c] = static_cast<double>(plain(ep::kChoirRootParamIds[c]));
    }
    const ethernauta::VoiceTuning tuning = ep::makeVoiceTuning(s, globals, 0.0);
    const double rootHz = ethernauta::TuningEngine::rootNoteToHz(static_cast<double>(plain(ep::kRootParamId)));
    // The chord slot is this voice's OWN position, also for a follower. 0 = no structural target (stay editable).
    const double targetHz = ethernauta::structuralTargetHz(voiceIndex_, tuning, rootHz);
    const bool readout = targetHz > 0.0;

    if (readout) {
        const double note = ethernauta::hzToMidiNote(targetHz);
        // The knob clamps to its range; the tooltip keeps the exact note and frequency.
        pitch_.setValue(note, juce::dontSendNotification);
        readoutValue_ = pitch_.getValue();
        pitch_.setTooltip("Played note " + juce::String(note, 2) + " = " + juce::String(targetHz, 2)
                          + " Hz. Set by the tuning mode; the stored pitch is kept.");
    } else if (pitchShowsReadout_) {
        // Leaving readout: show the stored pitch again (the attachment only pushes changes).
        pitch_.setValue(static_cast<double>(plain(ep::parameterId(shownVoice, VoiceParam::Pitch))), juce::dontSendNotification);
        pitch_.setTooltip(juce::String());
    }
    pitchShowsReadout_ = readout;
    pitch_.setEnabled(!locked && !readout);
}

void VoicePanel::refreshChordBadge(juce::AudioProcessorValueTreeState& apvts, int shownVoice)
{
    using ethernauta::plugin::parameterId;
    using ethernauta::plugin::VoiceParam;
    auto plainInt = [&apvts](const juce::String& id) {
        return juce::roundToInt(apvts.getRawParameterValue(id)->load());
    };
    // Tuning and tone settings come from the voice that is shown (the source while linked); the chord slot is
    // always this voice's own position.
    const auto mode = static_cast<ethernauta::TuningMode>(plainInt(parameterId(shownVoice, VoiceParam::Tuning)));
    namespace ep = ethernauta::plugin;
    const auto role = ethernauta::describeVoiceChordRole(
        voiceIndex_, mode, static_cast<ethernauta::ChoirChord>(plainInt(ep::kChoirChordParamIds[0])),
        static_cast<ethernauta::ChoirChord>(plainInt(ep::kChoirChordParamIds[1])), plainInt(ep::kChoirOnParamIds[0]) != 0,
        plainInt(ep::kChoirOnParamIds[1]) != 0, plainInt(parameterId(shownVoice, VoiceParam::ToneChord)),
        plainInt(parameterId(shownVoice, VoiceParam::ToneNote)));
    chordBadge_.setRole(role, mode == ethernauta::TuningMode::Choir);
}

void VoicePanel::paint(juce::Graphics& g)
{
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(2.0f), 6.0f);
}

void VoicePanel::resized()
{
    auto area = getLocalBounds().reduced(10);
    title_.setBounds(area.removeFromTop(24));
    area.removeFromTop(4);
    chordBadge_.setBounds(area.removeFromTop(kBadgeHeight));
    area.removeFromTop(6);
    waveform_.setBounds(area.removeFromTop(26));
    area.removeFromTop(6);
    latch_.setBounds(area.removeFromTop(28));
    area.removeFromTop(4);
    auto linkRow = area.removeFromTop(26);
    linkLabel_.setBounds(linkRow.removeFromLeft(36));
    link_.setBounds(linkRow);
    area.removeFromTop(8);

    tuningLabel_.setBounds(area.removeFromTop(kCaptionHeight));
    tuning_.setBounds(area.removeFromTop(26));
    area.removeFromTop(4);
    degreeLabel_.setBounds(area.removeFromTop(kCaptionHeight));
    degree_.setBounds(area.removeFromTop(26));
    area.removeFromTop(4);
    auto toneChordRow = area.removeFromTop(26);
    toneChordLabel_.setBounds(toneChordRow.removeFromLeft(40));
    toneChord_.setBounds(toneChordRow);
    area.removeFromTop(4);
    auto toneNoteRow = area.removeFromTop(26);
    toneNoteLabel_.setBounds(toneNoteRow.removeFromLeft(40));
    toneNote_.setBounds(toneNoteRow);
    area.removeFromTop(4);
    auto octaveRow = area.removeFromTop(24);
    octaveLabel_.setBounds(octaveRow.removeFromLeft(30));
    octave_.setBounds(octaveRow);
    area.removeFromTop(4);
    auto snapRow = area.removeFromTop(24);
    snapLabel_.setBounds(snapRow.removeFromLeft(36));
    snap_.setBounds(snapRow);
    area.removeFromTop(8);

    auto pitchArea = area.removeFromBottom(120);
    pitchLabel_.setBounds(pitchArea.removeFromTop(16));
    pitch_.setBounds(pitchArea);
    area.removeFromBottom(8);

    gainLabel_.setBounds(area.removeFromTop(16));
    gain_.setBounds(area);
}
