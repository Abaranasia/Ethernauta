#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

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
    // The Chord and Note selectors are additionally disabled whenever the tuning shown is not Chord Tone, so this
    // is also the refresh to call when the voice's tuning changes.
    void showLinkSource(juce::AudioProcessorValueTreeState& apvts, int sourceVoice);

private:
    int voiceIndex_ = 0;
    bool linkLocked_ = false;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    juce::Label title_;
    juce::ComboBox waveform_;
    juce::ToggleButton latch_{"Latch"};
    // Tuning: mode and degree are choice parameters, the octave an integer slider. The pitch dial stays
    // enabled in every mode: Free, 12-TET and Just use it as the value to tune; only Degree ignores it.
    juce::ComboBox tuning_;
    juce::ComboBox degree_;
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
