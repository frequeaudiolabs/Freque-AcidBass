#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>
#include "AcidEngine.h"

class AcidBassProcessor : public juce::AudioProcessor
{
public:
    AcidBassProcessor();
    ~AcidBassProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Freque-AcidBass"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // MIDIのCC番号（ACID MACHINE が書き出すもの）
    static constexpr int kCcAccent = 16, kCcSlide = 65;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<bool> lampAccent { false }, lampSlide { false };   // 画面のランプ用

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void noteOn (int n, int vel);
    void noteOff (int n);

    AcidEngine engine;
    std::vector<int> held;           // 押さえている鍵盤（あとから押したものが優先）
    bool ccAccent = false, ccSlide = false;
    std::atomic<float>* pWave; std::atomic<float>* pTune; std::atomic<float>* pCut; std::atomic<float>* pRes; std::atomic<float>* pEnv;
    std::atomic<float>* pDec; std::atomic<float>* pAcc; std::atomic<float>* pVol; std::atomic<float>* pDist; std::atomic<float>* pDly;
    double hostBpm = 130;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidBassProcessor)
};
