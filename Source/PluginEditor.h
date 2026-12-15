#pragma once
#include "PluginProcessor.h"
class T2FMasterMixEditor : public juce::GenericAudioProcessorEditor
{
public:
    explicit T2FMasterMixEditor (T2FMasterMixProcessor& p) : juce::GenericAudioProcessorEditor (p) {}
};
