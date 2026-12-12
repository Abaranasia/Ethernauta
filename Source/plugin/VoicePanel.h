#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <ethernauta/ChordRole.h>

// Badge accent colours, one per chord plus a neutral one for free voices. Orange and sky blue come from the
// Okabe-Ito colour-blind-safe palette (distinct under every common colour vision deficiency); the neutral grey
// differs from both in saturation. The text always carries the meaning, the colour is only a scanning aid.
// All three are light enough for white text over their 25 % tinted fill on the dark panel.
namespace ethernauta::plugin::badgecolours {
inline constexpr juce::uint32 kChord1 = 0xffe69f00; // orange
inline constexpr juce::uint32 kChord2 = 0xff56b4e9; // sky blue
inline constexpr juce::uint32 kFree = 0xff9aa0a6;   // neutral grey
} // namespace ethernauta::plugin::badgecolours

// The badge text for a role: "Chord 1 <middle dot> Note 2", "<arrow> Chord 2 <middle dot> Note 3 (off)" or "Free".
juce::String chordRoleText(const ethernauta::VoiceChordRole& role);

// A small read-only label showing a voice's chord role: a tinted, outlined rounded box in the chord's colour.
// Display only: it holds no parameter and never writes one.
class ChordRoleBadge : public juce::Label {
public:
    ChordRoleBadge();
    // Updates the text, colour, tooltip and the accessible title/description from `role`. `choirTuned` says the
    // voice's tuning is Choir, which only changes the tooltip of a Free badge (the voice is in no chord slot).
    void setRole(const ethernauta::VoiceChordRole& role, bool choirTuned);
    juce::Colour getAccent() const { return accent_; }
    void paint(juce::Graphics&) override;

private:
    juce::Colour accent_{ethernauta::plugin::badgecolours::kFree};
};

// UI for ONE drone voice. It only talks to the parameter tree through attachments; it holds no
// reference to the processor. Instantiate it once per voice with the zero-based voice index.
class VoicePanel : public juce::Component {
public:
    VoicePanel(juce::AudioProcessorValueTreeState& apvts, int voiceIndex);
    void paint(juce::Graphics&) override;
    void resized() override;

    // Shows this voice as linked to `sourceVoice` (zero-based) or unlinked (-1). While linked, the controls the
    // link copies (waveform, tuning, degree, octave, snap, gain, pitch, chord tone choir and note) are disabled and display the source's
    // values; the latch and the link selector stay editable. This only changes what is displayed: it never
    // writes a parameter, so the voice's own stored values come back when the link is removed.
    // The Chord and Note selectors are additionally disabled whenever the tuning shown is not Chord Tone, and the
    // Degree selector whenever it is not Degree, so this is also the refresh to call when the voice's tuning changes.
    // In Degree, In chord (in a chord slot) and Chord Tone the pitch knob is disabled and shows the note played
    // (a follower: its own slot's note); it still never writes a parameter.
    void showLinkSource(juce::AudioProcessorValueTreeState& apvts, int sourceVoice);

    // Height of the chord role badge row: two lines of 12 pt text (the longest text, "-> Chord 1 . Note 3 (off)",
    // does not fit one line in the 140 px inside the panel).
    static constexpr int kBadgeHeight = 32;
    // Height of the caption above the Tuning and Degree combos.
    static constexpr int kCaptionHeight = 16;

private:
    // Re-derives the chord role badge from the parameters; `shownVoice` supplies the tuning and tone settings.
    void refreshChordBadge(juce::AudioProcessorValueTreeState& apvts, int shownVoice);
    // In Degree, In chord (in an active slot) and Chord Tone the engine ignores the stored pitch, so the knob shows
    // the note the voice plays instead and is disabled. Uses the shown voice's settings and this voice's own slot.
    // It only sets the knob (dontSendNotification); the stored pitch parameter is never written.
    void refreshPitchReadout(juce::AudioProcessorValueTreeState& apvts, int shownVoice, bool locked);

    int voiceIndex_ = 0;
    bool linkLocked_ = false;
    bool pitchShowsReadout_ = false; // the pitch knob currently shows the readout, not the stored pitch
    double readoutValue_ = 0.0;      // the knob value the readout set (after the knob's own range clamp)
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    juce::Label title_;
    ChordRoleBadge chordBadge_;
    juce::ComboBox waveform_;
    juce::ToggleButton latch_{"Latch"};
    // Tuning: mode and degree are choice parameters, the octave an integer slider. The pitch dial is enabled in
    // Free, 12-TET and Just (the value to tune) and for an In chord voice in no chord slot; in Degree, In chord (in
    // a slot) and Chord Tone it is disabled and shows the played note. The Degree selector is enabled in Degree only.
    juce::ComboBox tuning_;
    juce::Label tuningLabel_;
    juce::ComboBox degree_;
    juce::Label degreeLabel_;
    // Chord Tone tuning: which choir's chord (Chord 1 / Chord 2) and which note of it. Enabled only while the
    // voice's (effective) tuning is Chord Tone and the voice is not a linked follower.
    juce::ComboBox toneChord_;
    juce::Label toneChordLabel_;
    juce::ComboBox toneNote_;
    juce::Label toneNoteLabel_;
    juce::Slider octave_{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
    juce::Label octaveLabel_;
    // How strongly Just mode pulls the pitch onto the grid (0 = own pitch, 100 % = fully snapped).
    juce::Slider snap_{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
    juce::Label snapLabel_;
    juce::Slider gain_{juce::Slider::LinearVertical, juce::Slider::TextBoxBelow};
    juce::Slider pitch_{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow};
    // Which voice this one follows (None, V1..V6). Selecting the voice itself counts as None.
    juce::ComboBox link_;
    juce::Label linkLabel_;
    juce::Label gainLabel_;
    juce::Label pitchLabel_;

    // Declared last: attachments must be destroyed before the controls they point at.
    std::unique_ptr<ComboAttachment> waveformAttachment_;
    std::unique_ptr<ButtonAttachment> latchAttachment_;
    std::unique_ptr<ComboAttachment> tuningAttachment_;
    std::unique_ptr<ComboAttachment> degreeAttachment_;
    std::unique_ptr<ComboAttachment> toneChordAttachment_;
    std::unique_ptr<ComboAttachment> toneNoteAttachment_;
    std::unique_ptr<SliderAttachment> octaveAttachment_;
    std::unique_ptr<SliderAttachment> snapAttachment_;
    std::unique_ptr<SliderAttachment> gainAttachment_;
    std::unique_ptr<SliderAttachment> pitchAttachment_;
    std::unique_ptr<ComboAttachment> linkAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoicePanel)
};
