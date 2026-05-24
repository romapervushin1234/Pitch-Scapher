#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class CPMEAudioProcessorEditor : public juce::AudioProcessorEditor {
public:
    explicit CPMEAudioProcessorEditor(CPMEAudioProcessor&);
    ~CPMEAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    
    // Keyboard handling for spacebar stop
    bool keyPressed(const juce::KeyPress& key) override;

private:
    CPMEAudioProcessor& audioProcessor_;
    
    // UI components for curve editing [U:LOW]
    juce::Label titleLabel_;
    juce::TextButton loadSampleButton_;
    juce::TextButton stopButton_;
    juce::TextButton playButton_;
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CPMEAudioProcessorEditor)
};
