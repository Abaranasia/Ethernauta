#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>
#include <vector>

#include "ParameterLayout.h"
#include "PluginProcessor.h"
#include "VoicePanel.h"

class EthernautaEditor : public juce::AudioProcessorEditor,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater {
public:
    explicit EthernautaEditor(EthernautaAudioProcessor&);
    ~EthernautaEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int kNumPanels = ethernauta::plugin::kNumVoices;
    static constexpr int kPanelWidth = 160;
    static constexpr int kPanelHeight = 658; // grew by the link row, the Chord Tone Chord and Note rows, the chord role badge and the Tuning/Degree captions
    static constexpr int kTopBarHeight = 40;
    static constexpr int kChoirBarHeight = 34; // second row: one chord selector per chord
    static constexpr int kChordRootBarHeight = 34; // row under the chord row: one root slider per chord
    static constexpr int kHintHeight = 20;    // one dimmed hint line under the chord row
    static constexpr int kMasterBarHeight = 34; // third row: Latch All button and master volume
    static constexpr int kMargin = 10;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // Parameter listener: any of the six latch parameters, or any parameter a link can copy or select, moved (UI, automation or a state load), on
    // whatever thread. On the message thread the button is refreshed at once; from any other thread the
    // refresh is deferred to the message thread (AsyncUpdater, which is safe to trigger from anywhere).
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    // Reads the latch parameters: "Unlatch All" when every voice is latched, "Latch All" otherwise.
    void refreshLatchAllButton();
    // Resolves every voice's link from the stored link choices and tells each panel whether to lock and
    // show its source's values. Display only: it never writes a parameter.
    void refreshLinks();
    // Every parameter id the listener watches (the six latches, all link-related ones and the chord and chord on/off parameters the badges show).
    static std::vector<juce::String> watchedParameterIds();

    EthernautaAudioProcessor& processor_;

    juce::Label rootLabel_;
    juce::Slider root_{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
    juce::Label snapHysteresisLabel_;
    juce::Slider snapHysteresis_{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};

    // Chords fill the voices in order (two triads: choir 1 = voices 1-3, choir 2 = voices 4-6); each selector
    // picks the chord its Choir-tuned voices sing.
    std::array<juce::Label, ethernauta::plugin::kNumChoirs> choirLabels_;
    std::array<juce::ComboBox, ethernauta::plugin::kNumChoirs> choirChords_;
    // One On toggle per chord: an off chord takes no voices (the other chord then fills from voice 1).
    std::array<juce::ToggleButton, ethernauta::plugin::kNumChoirs> choirOn_;
    // Per-chord root (11 shows as "Follow" = the global root); used by In chord and Chord Tone only.
    std::array<juce::Label, ethernauta::plugin::kNumChoirs> chordRootLabels_;
    std::array<juce::Slider, ethernauta::plugin::kNumChoirs> chordRoots_;
    // Explains how a voice joins a chord (shown under the chord row).
    juce::Label chordHint_;
    // Slow per-member pitch drift of the Choir-tuned voices (global depth in cents).
    juce::Label choirDriftLabel_;
    juce::Slider choirDrift_{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};

    // Latch All toggles every voice's latch at once; the master slider is the global output level in dB.
    juce::TextButton latchAll_{"Latch All"};
    juce::Label masterLabel_;
    juce::Slider master_{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};

    // Owned by the editor so tooltips (badge, selectors) show; without a TooltipWindow none ever appears.
    juce::TooltipWindow tooltipWindow_{this, 600};

    std::array<std::unique_ptr<VoicePanel>, kNumPanels> panels_;
    std::unique_ptr<SliderAttachment> rootAttachment_; // after the slider it points at
    std::unique_ptr<SliderAttachment> snapHysteresisAttachment_;
    std::array<std::unique_ptr<ComboAttachment>, ethernauta::plugin::kNumChoirs> choirChordAttachments_;
    std::array<std::unique_ptr<ButtonAttachment>, ethernauta::plugin::kNumChoirs> choirOnAttachments_;
    std::array<std::unique_ptr<SliderAttachment>, ethernauta::plugin::kNumChoirs> chordRootAttachments_; // after chordRoots_
    std::unique_ptr<SliderAttachment> choirDriftAttachment_;
    std::unique_ptr<SliderAttachment> masterAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EthernautaEditor)
};
