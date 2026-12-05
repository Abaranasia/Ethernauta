# VST3 + Standalone shell around ethernauta_core. JUCE comes from the root CMakeLists (local
# ETHERNAUTA_JUCE_DIR or pinned fetch).
# PLUGIN IDENTITY: COMPANY_NAME, PLUGIN_MANUFACTURER_CODE, PLUGIN_CODE and BUNDLE_ID feed the VST3
# class ID and the host's saved-project recall. They are frozen like the parameter IDs: never change
# them once a build has been released, or hosts will no longer find plugins in saved projects.
# Not yet checked against other developers' registered codes (Apple's registry is not queryable).
juce_add_plugin(EthernautaPlugin
  COMPANY_NAME "Alter"
  PLUGIN_MANUFACTURER_CODE Altr
  PLUGIN_CODE Ethn
  PRODUCT_NAME "Ethernauta"
  BUNDLE_ID com.alter.ethernauta
  FORMATS VST3 Standalone
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(EthernautaPlugin PRIVATE
  ParameterLayout.cpp
  ParameterLayout.h
  PluginEditor.cpp
  PluginEditor.h
  PluginProcessor.cpp
  PluginProcessor.h
  VoicePanel.cpp
  VoicePanel.h)

target_compile_definitions(EthernautaPlugin PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)

# Warnings: JUCE's recommended flags only. ethernauta_set_warnings (/WX, -Werror) is for first-party
# code; JUCE module sources compile inside this target.
target_link_libraries(EthernautaPlugin
  PRIVATE
    ethernauta_core
    juce::juce_audio_utils
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
