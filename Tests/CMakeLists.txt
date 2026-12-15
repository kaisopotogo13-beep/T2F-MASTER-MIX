juce_add_console_app(T2FTests PRODUCT_NAME "T2FTests")
target_sources(T2FTests PRIVATE TestMain.cpp)
target_compile_definitions(T2FTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_link_libraries(T2FTests PRIVATE T2FMasterMix juce::juce_audio_utils juce::juce_dsp)
