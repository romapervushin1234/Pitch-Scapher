#include "PluginProcessor.h"
#include "PluginEditor.h"

CPMEAudioProcessor::CPMEAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

CPMEAudioProcessor::~CPMEAudioProcessor()
{
}

void CPMEAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    engine_.prepareToPlay(sampleRate, samplesPerBlock);
}

void CPMEAudioProcessor::releaseResources()
{
    engine_.releaseResources();
}

void CPMEAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    
    // Zero-alloc, lock-free DSP kernel
    engine_.processBlock(buffer, midiMessages);
}

juce::AudioProcessorEditor* CPMEAudioProcessor::createEditor()
{
    return new CPMEAudioProcessorEditor(*this);
}

void CPMEAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    // Serialize curve LUT and snapshot state
    juce::ValueTree state("CPME");
    
    // Pitch curve
    for (int i = 0; i < cpme::dsp::CurveLUT::SIZE; ++i) {
        state.setProperty("pitch_" + juce::String(i), curveLUT_.getComposedLUT()[i], nullptr);
    }
    
    // Warp curve
    for (int i = 0; i < cpme::dsp::CurveLUT::SIZE; ++i) {
        state.setProperty("warp_" + juce::String(i), curveLUT_.getWarpLUT()[i], nullptr);
    }
    
    // Snapshot version
    state.setProperty("snapshotVersion", engine_.getCurrentSnapshot().version.load(), nullptr);
    
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyMemoryBlockFromXml(destData, xml.get());
}

void CPMEAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    
    if (xmlState != nullptr && xmlState->hasTagName("CPME")) {
        juce::ValueTree state(juce::ValueTree::fromXml(*xmlState));
        
        // Restore pitch curve
        std::array<float, cpme::dsp::CurveLUT::SIZE> pitchValues{};
        for (int i = 0; i < cpme::dsp::CurveLUT::SIZE; ++i) {
            pitchValues[i] = static_cast<float>(state.getProperty("pitch_" + juce::String(i), 0.0));
        }
        
        // Restore warp curve
        std::array<float, cpme::dsp::CurveLUT::SIZE> warpValues{};
        for (int i = 0; i < cpme::dsp::CurveLUT::SIZE; ++i) {
            warpValues[i] = static_cast<float>(state.getProperty("warp_" + juce::String(i), 0.0));
        }
        
        // Rebuild LUT (UI thread operation)
        curveLUT_.setPitchCurve(pitchValues.data(), cpme::dsp::CurveLUT::SIZE);
        curveLUT_.setWarpCurve(warpValues.data(), cpme::dsp::CurveLUT::SIZE);
        curveLUT_.composeCurves();
        
        // Update engine with restored curves
        engine_.updateCurves(curveLUT_);
    }
}

// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CPMEAudioProcessor();
}
