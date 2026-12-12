#include "PluginEditor.h"

#include <ethernauta/VoiceLink.h>

EthernautaEditor::EthernautaEditor(EthernautaAudioProcessor& processor)
    : juce::AudioProcessorEditor(processor), processor_(processor)
{
    // Controls talk to the parameter tree through attachments. The one exception is Latch All, which
    // calls the processor's message-thread helpers (they too only go through the parameter tree).
    rootLabel_.setText("Root note (all voices tune to this)", juce::dontSendNotification);
    rootLabel_.setFont(juce::FontOptions(14.0f));
    addAndMakeVisible(rootLabel_);
    root_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 110, 24);
    addAndMakeVisible(root_);
    rootAttachment_ = std::make_unique<SliderAttachment>(processor.getValueTreeState(),
                                                         ethernauta::plugin::kRootParamId, root_);

    snapHysteresisLabel_.setText("Snap Hysteresis", juce::dontSendNotification);
    snapHysteresisLabel_.setFont(juce::FontOptions(14.0f));
    addAndMakeVisible(snapHysteresisLabel_);
    snapHysteresis_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 24);
    snapHysteresis_.setTextValueSuffix(" cents");
    addAndMakeVisible(snapHysteresis_);
    snapHysteresisAttachment_ = std::make_unique<SliderAttachment>(
        processor.getValueTreeState(), ethernauta::plugin::kSnapHysteresisParamId, snapHysteresis_);

    for (std::size_t c = 0; c < choirLabels_.size(); ++c) {
        const juce::String n(static_cast<int>(c) + 1);
        choirLabels_[c].setText("Chord " + n, juce::dontSendNotification);
        choirLabels_[c].setFont(juce::FontOptions(14.0f));
        addAndMakeVisible(choirLabels_[c]);
        // Item IDs are 1-based; the attachment maps them to the choice indices (Major first).
        choirChords_[c].addItemList(ethernauta::plugin::choirChordNames(), 1);
        choirChords_[c].setTooltip("Chord " + n + " chord type: voices set to 'In chord' fill it in order");
        addAndMakeVisible(choirChords_[c]);
        choirChordAttachments_[c] =
            std::make_unique<ComboAttachment>(processor.getValueTreeState(), ethernauta::plugin::kChoirChordParamIds[c], choirChords_[c]);
        choirOn_[c].setButtonText("On");
        choirOn_[c].setTooltip("Chord " + n + " on/off: an off chord takes no voices");
        addAndMakeVisible(choirOn_[c]);
        choirOnAttachments_[c] =
            std::make_unique<ButtonAttachment>(processor.getValueTreeState(), ethernauta::plugin::kChoirOnParamIds[c], choirOn_[c]);
        chordRootLabels_[c].setText("Chord " + n + " root", juce::dontSendNotification);
        chordRootLabels_[c].setFont(juce::FontOptions(14.0f));
        addAndMakeVisible(chordRootLabels_[c]);
        chordRoots_[c].setTextBoxStyle(juce::Slider::TextBoxRight, false, 100, 24);
        chordRoots_[c].setTooltip("Chord " + n + " root: Follow uses the global root; used by 'In chord' and 'Chord Tone' voices");
        addAndMakeVisible(chordRoots_[c]);
        chordRootAttachments_[c] = std::make_unique<SliderAttachment>(
            processor.getValueTreeState(), ethernauta::plugin::kChoirRootParamIds[c], chordRoots_[c]);
    }

    chordHint_.setText("Set a voice's Tuning to 'In chord' to join a chord. Chord 1 takes the first voices, then chord 2, in order.",
                       juce::dontSendNotification);
    chordHint_.setFont(juce::FontOptions(12.0f));
    chordHint_.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(0.55f));
    addAndMakeVisible(chordHint_);

    choirDriftLabel_.setText("Drift", juce::dontSendNotification);
    choirDriftLabel_.setFont(juce::FontOptions(14.0f));
    addAndMakeVisible(choirDriftLabel_);
    choirDrift_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 24);
    choirDrift_.setTextValueSuffix(" ct");
    addAndMakeVisible(choirDrift_);
    choirDriftAttachment_ = std::make_unique<SliderAttachment>(
        processor.getValueTreeState(), ethernauta::plugin::kChoirDriftParamId, choirDrift_);

    latchAll_.onClick = [this] {
        processor_.setAllVoicesLatched(!processor_.allVoicesLatched());
        refreshLatchAllButton();
    };
    addAndMakeVisible(latchAll_);
    // Keep the label in sync with the six latch parameters, and the panels with the links, however they change.
    for (const auto& id : watchedParameterIds()) processor.getValueTreeState().addParameterListener(id, this);
    refreshLatchAllButton();

    masterLabel_.setText("Master", juce::dontSendNotification);
    masterLabel_.setFont(juce::FontOptions(14.0f));
    addAndMakeVisible(masterLabel_);
    master_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 24);
    master_.setTextValueSuffix(" dB");
    master_.setDoubleClickReturnValue(true, static_cast<double>(ethernauta::plugin::kMasterGainDefaultDb));
    addAndMakeVisible(master_);
    masterAttachment_ = std::make_unique<SliderAttachment>(
        processor.getValueTreeState(), ethernauta::plugin::kMasterGainParamId, master_);

    for (int i = 0; i < kNumPanels; ++i) {
        panels_[static_cast<std::size_t>(i)] = std::make_unique<VoicePanel>(processor.getValueTreeState(), i);
        addAndMakeVisible(*panels_[static_cast<std::size_t>(i)]);
    }
    refreshLinks();
    setSize(kPanelWidth * kNumPanels + 2 * kMargin,
            kTopBarHeight + kChoirBarHeight + kChordRootBarHeight + kHintHeight + kMasterBarHeight + kPanelHeight + 2 * kMargin);
}

EthernautaEditor::~EthernautaEditor()
{
    // Stop the notifications first: after this nothing can call back into the half-destroyed editor.
    for (const auto& id : watchedParameterIds()) processor_.getValueTreeState().removeParameterListener(id, this);
    cancelPendingUpdate();
}

std::vector<juce::String> EthernautaEditor::watchedParameterIds()
{
    using ethernauta::plugin::VoiceParam;
    std::vector<juce::String> ids;
    for (int i = 0; i < kNumPanels; ++i)
        for (const auto which : {VoiceParam::Latch, VoiceParam::Wave, VoiceParam::Gain, VoiceParam::Pitch,
                                 VoiceParam::Tuning, VoiceParam::Degree, VoiceParam::Octave, VoiceParam::Snap,
                                 VoiceParam::Link, VoiceParam::ToneChord, VoiceParam::ToneNote})
            ids.emplace_back(ethernauta::plugin::parameterId(i, which));
    // The chord role badges depend on both chords and both chord toggles; the pitch knob readouts also on both
    // chord roots and on the global root.
    ids.emplace_back(ethernauta::plugin::kRootParamId);
    for (int c = 0; c < ethernauta::plugin::kNumChoirs; ++c) {
        ids.emplace_back(ethernauta::plugin::kChoirChordParamIds[c]);
        ids.emplace_back(ethernauta::plugin::kChoirOnParamIds[c]);
        ids.emplace_back(ethernauta::plugin::kChoirRootParamIds[c]);
    }
    return ids;
}

void EthernautaEditor::parameterChanged(const juce::String&, float)
{
    if (juce::MessageManager::getInstance()->isThisTheMessageThread()) {
        refreshLatchAllButton();
        refreshLinks();
    }
    // From any thread (the audio thread, a host thread): only post, never touch the UI there. On the message
    // thread this also re-applies the displayed values once the attachments have settled.
    triggerAsyncUpdate();
}

void EthernautaEditor::handleAsyncUpdate()
{
    refreshLatchAllButton();
    refreshLinks();
}

void EthernautaEditor::refreshLinks()
{
    std::array<int, kNumPanels> choices{};
    for (int i = 0; i < kNumPanels; ++i) {
        const auto* link = processor_.getValueTreeState().getRawParameterValue(
            ethernauta::plugin::parameterId(i, ethernauta::plugin::VoiceParam::Link));
        choices[static_cast<std::size_t>(i)] = juce::roundToInt(link->load());
    }
    for (int i = 0; i < kNumPanels; ++i)
        if (auto* panel = panels_[static_cast<std::size_t>(i)].get())
            panel->showLinkSource(processor_.getValueTreeState(),
                                  ethernauta::resolveLinkSource(i, choices.data(), kNumPanels));
}

void EthernautaEditor::refreshLatchAllButton()
{
    const bool all = processor_.allVoicesLatched();
    latchAll_.setButtonText(all ? "Unlatch All" : "Latch All");
    latchAll_.setToggleState(all, juce::dontSendNotification);
}

void EthernautaEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff15171c));
}

void EthernautaEditor::resized()
{
    auto area = getLocalBounds().reduced(kMargin);
    auto topBar = area.removeFromTop(kTopBarHeight);
    rootLabel_.setBounds(topBar.removeFromLeft(260));
    root_.setBounds(topBar.removeFromLeft(360));
    snapHysteresisLabel_.setBounds(topBar.removeFromLeft(120));
    snapHysteresis_.setBounds(topBar);
    auto choirBar = area.removeFromTop(kChoirBarHeight);
    for (std::size_t c = 0; c < choirLabels_.size(); ++c) {
        choirLabels_[c].setBounds(choirBar.removeFromLeft(70));
        choirChords_[c].setBounds(choirBar.removeFromLeft(160).reduced(0, 4));
        choirOn_[c].setBounds(choirBar.removeFromLeft(60));
        choirBar.removeFromLeft(20);
    }
    // Drift fills the rest of the second row: 960 - 2 * 310 = 340 px left, enough for the label and slider.
    choirDriftLabel_.setBounds(choirBar.removeFromLeft(50));
    choirDrift_.setBounds(choirBar.removeFromLeft(280));
    // Chord root row: per chord 90 px label + 360 px slider + 20 px gap (940 px in all).
    auto rootBar = area.removeFromTop(kChordRootBarHeight);
    for (std::size_t c = 0; c < chordRoots_.size(); ++c) {
        chordRootLabels_[c].setBounds(rootBar.removeFromLeft(90));
        chordRoots_[c].setBounds(rootBar.removeFromLeft(360));
        rootBar.removeFromLeft(20);
    }
    chordHint_.setBounds(area.removeFromTop(kHintHeight));
    // Third row: Latch All, then the master volume.
    auto masterBar = area.removeFromTop(kMasterBarHeight);
    latchAll_.setBounds(masterBar.removeFromLeft(140).reduced(0, 4));
    masterBar.removeFromLeft(20);
    masterLabel_.setBounds(masterBar.removeFromLeft(70));
    master_.setBounds(masterBar.removeFromLeft(360));
    for (int i = 0; i < kNumPanels; ++i)
        panels_[static_cast<std::size_t>(i)]->setBounds(area.removeFromLeft(kPanelWidth));
}
