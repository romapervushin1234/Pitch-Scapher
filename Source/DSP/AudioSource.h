#pragma once
#include <JuceHeader.h>

namespace cpme::dsp {

// ============================================================================
// AUDIO SOURCE - Sample buffer wrapper with metadata [U:LOW]
// Used for async file loading and multi-layer sample management
// ============================================================================

struct AudioSource {
    std::unique_ptr<juce::AudioBuffer<float>> buffer;
    juce::File sourceFile;
    double sampleRate{44100.0};
    int64 loopStart{0};
    int64 loopEnd{0};
    float rootNote{60.f};  // MIDI note
    float gain{1.f};
    bool looping{true};
    
    AudioSource() = default;
    ~AudioSource() = default;
    
    // Move semantics only (zero-copy transfer)
    AudioSource(AudioSource&& other) noexcept = default;
    AudioSource& operator=(AudioSource&& other) noexcept = default;
    
    // Non-copyable (large buffers)
    AudioSource(const AudioSource&) = delete;
    AudioSource& operator=(const AudioSource&) = delete;
    
    // Load from file (sync, call from worker thread)
    [[nodiscard]] static AudioSource loadFromFile(const juce::File& file) noexcept {
        AudioSource result;
        result.sourceFile = file;
        
        if (!file.existsAsFile()) return result;
        
        auto reader = juce::AudioFormatManager().createReaderFor(file);
        if (!reader) return result;
        
        result.buffer = std::make_unique<juce::AudioBuffer<float>>(
            static_cast<int>(reader->numChannels),
            static_cast<int>(reader->lengthInSamples));
        
        reader->read(result.buffer.get(), 0, static_cast<int>(reader->lengthInSamples), 0, true, true);
        result.sampleRate = reader->sampleRate;
        result.loopEnd = result.buffer->getNumSamples();
        
        return result;
    }
    
    // Check validity
    [[nodiscard]] bool isValid() const noexcept {
        return buffer != nullptr && buffer->getNumSamples() > 0;
    }
    
    // Get number of samples
    [[nodiscard]] int64 getNumSamples() const noexcept {
        return buffer ? buffer->getNumSamples() : 0;
    }
    
    // Get number of channels
    [[nodiscard]] int getNumChannels() const noexcept {
        return buffer ? buffer->getNumChannels() : 0;
    }
    
    // Set loop region (normalized 0..1)
    void setLoopRegion(float startNorm, float endNorm) noexcept {
        if (!buffer) return;
        const int64 len = buffer->getNumSamples();
        loopStart = static_cast<int64>(juce::jlimit(0.f, 1.f, startNorm) * len);
        loopEnd = static_cast<int64>(juce::jlimit(0.f, 1.f, endNorm) * len);
    }
};

} // namespace cpme::dsp
