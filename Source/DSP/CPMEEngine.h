#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include "Voice.h"
#include "CurveLUT.h"

namespace cpme::dsp {

// ============================================================================
// CPME ENGINE - Core sampler engine with atomic snapshot transport [U:HIGH]
// Lock-free, zero-alloc audio callback. Reads atomic<PitchSnapshot>.
// ============================================================================

class CPMEEngine {
public:
    CPMEEngine();
    ~CPMEEngine();
    
    // ========================================================================
    // AUDIO THREAD API - Lock-free, zero-alloc
    // ========================================================================
    
    void prepareToPlay(double sampleRate, int samplesPerBlock) noexcept;
    void releaseResources() noexcept;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) noexcept;
    
    // ========================================================================
    // UI/WORKER THREAD API - File I/O, curve editing, LUT composition
    // ========================================================================
    
    // Load sample file (async, worker thread)
    bool loadSampleFile(const juce::File& file) noexcept;
    
    // Update pitch/warp curves and commit snapshot (UI thread)
    void updateCurves(const CurveLUT& curveLUT) noexcept;
    
    // Set root frequency and original sample frequency
    void setFrequencies(float fRoot, float fOrig) noexcept;
    
    // Get current snapshot for UI display
    const PitchSnapshot& getCurrentSnapshot() const noexcept { return currentSnapshot_; }
    
    // ========================================================================
    // TRANSPORT CONTROLS
    // ========================================================================
    
    void noteOn(int noteNum, float velocity) noexcept;
    void noteOff(int noteNum, float velocity) noexcept;
    void allNotesOff() noexcept;
    
    // Spacebar stop with exponential release (~5ms)
    void triggerStop() noexcept;
    void triggerPlay() noexcept;
    
private:
    struct VoiceSlot {
        PhaseAccumulator phase;
        BiquadLPF::State lpfState;
        bool active{false};
        int noteNum{-1};
        float velocity{0.f};
        float envelope{0.f};
    };
    
    // Pre-allocated voice pool [U:MED]
    static constexpr int MAX_VOICES = 64;
    std::array<VoiceSlot, MAX_VOICES> voices_;
    
    // Atomic snapshot for lock-free audio/UI communication
    PitchSnapshot currentSnapshot_;
    PitchSnapshot pendingSnapshot_;
    std::atomic<bool> snapshotPending_{false};
    
    // Sample data (loaded async)
    std::unique_ptr<juce::AudioBuffer<float>> sampleBuffer_;
    std::atomic<float> sampleRate_{44100.f};
    
    // Frequency tracking
    float fRoot_{440.f};
    float fOrig_{440.f};
    
    // Transport state
    std::atomic<bool> stopped_{false};
    float releaseEnvelope_{1.f};
    static constexpr float RELEASE_ALPHA = 0.999f;  // ~5ms @ 48kHz
    
    // Internal helpers
    VoiceSlot* findFreeVoice() noexcept;
    VoiceSlot* findVoiceForNote(int noteNum) noexcept;
    inline float getRatioForNote(int noteNum) const noexcept;
    void commitSnapshot() noexcept;
};

} // namespace cpme::dsp
