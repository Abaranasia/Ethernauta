#include "PluginEditor.h"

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
        choirLabels_[c].setText("Choir " + juce::String(static_cast<int>(c) + 1), juce::dontSendNotification);
        choirLabels_[c].setFont(juce::FontOptions(14.0f));
        addAndMakeVisible(choirLabels_[c]);
        // Item IDs are 1-based; the attachment maps them to the choice indices (Major first).
        choirChords_[c].addItemList(ethernauta::plugin::choirChordNames(), 1);
        addAndMakeVisible(choirChords_[c]);
        choirChordAttachments_[c] =
            std::make_unique<ComboAttachment>(processor.getValueTreeState(), ethernauta::plugin::kChoirChordParamIds[c], choirChords_[c]);
    }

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
    // Keep the label in sync with the six latch parameters, however they change.
    for (int i = 0; i < kNumPanels; ++i)
        processor.getValueTreeState().addParameterListener(
            ethernauta::plugin::parameterId(i, ethernauta::plugin::VoiceParam::Latch), this);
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
    setSize(kPanelWidth * kNumPanels + 2 * kMargin,
            kTopBarHeight + kChoirBarHeight + kMasterBarHeight + kPanelHeight + 2 * kMargin);
}

EthernautaEditor::~EthernautaEditor()
{
    // Stop the notifications first: after this nothing can call back into the half-destroyed editor.
    for (int i = 0; i < kNumPanels; ++i)
        processor_.getValueTreeState().removeParameterListener(
            ethernauta::plugin::parameterId(i, ethernauta::plugin::VoiceParam::Latch), this);
    cancelPendingUpdate();
}

void EthernautaEditor::parameterChanged(const juce::String&, float)
{
    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        refreshLatchAllButton();
    else
        triggerAsyncUpdate(); // may be the audio thread or a host thread: only post, never touch the UI here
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
        choirBar.removeFromLeft(20);
    }
    // Drift fills the rest of the second row: 960 - 2 * 250 = 460 px left, which is plenty.
    choirDriftLabel_.setBounds(choirBar.removeFromLeft(50));
    choirDrift_.setBounds(choirBar.removeFromLeft(280));
    // Third row: Latch All, then the master volume.
    auto masterBar = area.removeFromTop(kMasterBarHeight);
    latchAll_.setBounds(masterBar.removeFromLeft(140).reduced(0, 4));
    masterBar.removeFromLeft(20);
    masterLabel_.setBounds(masterBar.removeFromLeft(70));
    master_.setBounds(masterBar.removeFromLeft(360));
    for (int i = 0; i < kNumPanels; ++i)
        panels_[static_cast<std::size_t>(i)]->setBounds(area.removeFromLeft(kPanelWidth));
}
