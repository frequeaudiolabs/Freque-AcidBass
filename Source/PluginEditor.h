#pragma once
#include "PluginProcessor.h"

class AcidBassEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AcidBassEditor (AcidBassProcessor&);
    ~AcidBassEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    void timerCallback() override;
    void addKnob (const char* id, const char* caption, const char* suffix, int decimals);

    AcidBassProcessor& proc;
    struct Knob { juce::Slider s; juce::String caption; std::unique_ptr<SA> att; };
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::TextButton wave { "SAW" }, dist { "DIST" }, dly { "DELAY" };
    std::unique_ptr<BA> distAtt, dlyAtt;
    std::unique_ptr<juce::ParameterAttachment> waveParam;
    int accLamp = 0, sldLamp = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidBassEditor)
};
