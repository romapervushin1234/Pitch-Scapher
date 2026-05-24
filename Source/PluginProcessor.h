#pragma once
#include <JuceHeader.h>
#include "DSP/CPMEEngine.h"
#include "DSP/CurveLUT.h"

class CPMEAudioProcessor : public juce::AudioProcessor {
public:
    CPMEAudioProcessor();
    ~CPMEAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // DSP engine access
    cpme::dsp::CPMEEngine& getEngine() noexcept { return engine_; }
    const cpme::dsp::CPMEEngine& getEngine() const noexcept { return engine_; }
    
    // Curve LUT access for UI
    cpme::dsp::CurveLUT& getCurveLUT() noexcept { return curveLUT_; }
    const cpme::dsp::CurveLUT& getCurveLUT() const noexcept { return curveLUT_; }

    // Transport controls
    void triggerStop() noexcept { engine_.triggerStop(); }
    void triggerPlay() noexcept { engine_.triggerPlay(); }

private:
    cpme::dsp::CPMEEngine engine_;
    cpme::dsp::CurveLUT curveLUT_;
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CPMEAudioProcessor)
};
