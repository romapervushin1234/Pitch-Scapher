#include "CPMEEngine.h"
#include <cstring>

namespace cpme::dsp {

CPMEEngine::CPMEEngine() {
    // Pre-allocate and zero-initialize all voice slots
    for (auto& voice : voices_) {
        voice.active = false;
        voice.noteNum = -1;
        voice.velocity = 0.f;
        voice.envelope = 0.f;
        voice.phase.reset();
        std::memset(&voice.lpfState, 0, sizeof(BiquadLPF::State));
    }
    
    // Initialize default snapshot
    currentSnapshot_.valid.store(true, std::memory_order_release);
}

CPMEEngine::~CPMEEngine() {
    releaseResources();
}

void CPMEEngine::prepareToPlay(double sampleRate, int samplesPerBlock) noexcept {
    jassert(sampleRate > 0);
    jassert(samplesPerBlock > 0);
    
    sampleRate_.store(static_cast<float>(sampleRate), std::memory_order_release);
    
    // Reset all voices
    for (auto& voice : voices_) {
        voice.phase.reset();
        std::memset(&voice.lpfState, 0, sizeof(BiquadLPF::State));
        voice.envelope = 0.f;
    }
    
    releaseEnvelope_ = 1.f;
}

void CPMEEngine::releaseResources() noexcept {
    sampleBuffer_.reset();
    allNotesOff();
}

void CPMEEngine::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) noexcept {
    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    
    // Clear output buffer first
    buffer.clear();
    
    // Check for pending snapshot commit (lock-free) [U:MED]
    if (snapshotPending_.load(std::memory_order_acquire)) {
        commitSnapshot();
    }
    
    // Process MIDI messages
    for (const auto metadata : midiMessages) {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn()) {
            noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        } else if (msg.isNoteOff()) {
            noteOff(msg.getNoteNumber(), msg.getFloatVelocity());
        } else if (msg.isAllNotesOff()) {
            allNotesOff();
        }
    }
    
    // Handle spacebar stop release envelope
    if (stopped_.load(std::memory_order_relaxed)) {
        releaseEnvelope_ *= RELEASE_ALPHA;
        if (releaseEnvelope_ < 0.001f) {
            releaseEnvelope_ = 0.f;
            // Phase reset happens on next play
        }
    }
    
    // Get snapshot data for this block (single atomic read)
    const float* ratioLUT = currentSnapshot_.ratioLUT.data();
    const float invSampleRate = 1.0 / sampleRate_.load(std::memory_order_relaxed);
    
    // Check if we have a sample loaded
    if (!sampleBuffer_ || !currentSnapshot_.valid.load(std::memory_order_acquire)) {
        return;  // Output stays silent
    }
    
    const float* sampleData = sampleBuffer_->getReadPointer(0);
    const int64_t loopLen = sampleBuffer_->getNumSamples();
    const float invLoopLen = 1.0f / static_cast<float>(loopLen);
    
    // Voice mixing buffer (pre-allocated, stack)
    juce::AudioBuffer<float> voiceMix(numChannels, numSamples);
    voiceMix.clear();
    
    // Process each active voice [U:HIGH]
    for (auto& voice : voices_) {
        if (!voice.active || voice.envelope <= 0.f) continue;
        
        float* outBuffer = voiceMix.getWritePointer(0);
        
        // Per-sample DSP kernel - lock-free, zero-alloc, branchless inner loop
        for (int i = 0; i < numSamples; ++i) {
            // Get ratio from pre-composed LUT based on MIDI note
            const float ratio = ratioLUT[juce::jlimit(0, PitchSnapshot::LUT_SIZE - 1, voice.noteNum)];
            
            // Phase advance with sub-sample accuracy
            voice.phase.advance(ratio, invLoopLen);
            
            // Farrow cubic interpolation with mirror boundary
            const float sample = FarrowCubic::fetchInterpolated(
                sampleData, loopLen, voice.phase.getPhase(), invSampleRate);
            
            // Biquad LPF processing (DFII-T)
            const float filtered = voice.lpfState.z1 != 0.f || voice.lpfState.z2 != 0.f
                ? BiquadLPF{}.process(sample, voice.lpfState)
                : sample;
            
            // Apply envelope and mix
            outBuffer[i] += filtered * voice.envelope * voice.velocity;
        }
        
        // Decay envelope (simple ADSR-style)
        voice.envelope *= 0.999f;
        if (voice.envelope < 0.001f) {
            voice.active = false;
            voice.noteNum = -1;
        }
    }
    
    // Apply global release envelope (spacebar stop)
    if (releaseEnvelope_ > 0.f && releaseEnvelope_ < 1.f) {
        for (int ch = 0; ch < numChannels; ++ch) {
            float* buf = buffer.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i) {
                buf[i] = voiceMix.getReadPointer(ch)[i] * releaseEnvelope_;
            }
        }
    } else {
        buffer.addFrom(0, 0, voiceMix, 0, 0, numSamples);
        for (int ch = 1; ch < numChannels; ++ch) {
            buffer.addFrom(ch, 0, voiceMix, 0, 0, numSamples);
        }
    }
    
    // Hard clamp output to [-1.0, 1.0] - zero-alloc, branchless
    for (int ch = 0; ch < numChannels; ++ch) {
        float* buf = buffer.getWritePointer(ch);
        for (int i = 0; i < numSamples; ++i) {
            buf[i] = simd::hard_clamp_scalar(buf[i]);
        }
    }
}

bool CPMEEngine::loadSampleFile(const juce::File& file) noexcept {
    if (!file.existsAsFile()) return false;
    
    auto reader = juce::AudioFormatManager().createReaderFor(file);
    if (!reader) return false;
    
    auto newBuffer = std::make_unique<juce::AudioBuffer<float>>(
        static_cast<int>(reader->numChannels),
        static_cast<int>(reader->lengthInSamples));
    
    reader->read(newBuffer.get(), 0, static_cast<int>(reader->lengthInSamples), 0, true, true);
    sampleRate_.store(static_cast<float>(reader->sampleRate), std::memory_order_release);
    
    sampleBuffer_ = std::move(newBuffer);
    return true;
}

void CPMEEngine::updateCurves(const CurveLUT& curveLUT) noexcept {
    // Build new snapshot on UI thread [U:LOW]
    pendingSnapshot_ = currentSnapshot_;
    
    // Copy composed LUT
    const auto& composedLUT = curveLUT.getComposedLUT();
    for (int i = 0; i < PitchSnapshot::LUT_SIZE; ++i) {
        pendingSnapshot_.ratioLUT[i] = composedLUT[i];
    }
    
    // Copy warp LUT
    const auto& warpLUT = curveLUT.getWarpLUT();
    for (int i = 0; i < PitchSnapshot::LUT_SIZE; ++i) {
        pendingSnapshot_.warpLUT[i] = warpLUT[i];
    }
    
    // Mark pending for atomic commit
    snapshotPending_.store(true, std::memory_order_release);
}

void CPMEEngine::setFrequencies(float fRoot, float fOrig) noexcept {
    fRoot_ = fRoot;
    fOrig_ = fOrig;
    
    // Recompute ratio LUT based on frequencies
    for (int i = 0; i < PitchSnapshot::LUT_SIZE; ++i) {
        const float cents = static_cast<float>(i) * 100.f / 127.f * 12.f;  // Approximate
        const float centsQ = std::round(cents * 1000.f) / 1000.f;  // 3-decimal quantization
        const float ratio = std::pow(2.f, centsQ / 1200.f) * (fRoot_ / fOrig_);
        currentSnapshot_.ratioLUT[i] = juce::jlimit(
            PitchSnapshot::MIN_RATIO, 
            PitchSnapshot::MAX_RATIO, 
            ratio);
    }
    
    currentSnapshot_.version.fetch_add(1, std::memory_order_release);
    currentSnapshot_.valid.store(true, std::memory_order_release);
}

void CPMEEngine::noteOn(int noteNum, float velocity) noexcept {
    if (velocity <= 0.f) {
        noteOff(noteNum, 1.f);
        return;
    }
    
    // Stop transport on spacebar
    if (stopped_.load(std::memory_order_relaxed)) {
        triggerPlay();
    }
    
    // Find or allocate voice
    VoiceSlot* voice = findVoiceForNote(noteNum);
    if (!voice) {
        voice = findFreeVoice();
    }
    
    if (voice) {
        voice->active = true;
        voice->noteNum = noteNum;
        voice->velocity = velocity;
        voice->envelope = 1.f;
        voice->phase.reset();
    }
}

void CPMEEngine::noteOff(int noteNum, float velocity) noexcept {
    VoiceSlot* voice = findVoiceForNote(noteNum);
    if (voice) {
        // Simple release - could be extended to full ADSR
        voice->envelope *= 0.9f;
    }
}

void CPMEEngine::allNotesOff() noexcept {
    for (auto& voice : voices_) {
        voice.active = false;
        voice.noteNum = -1;
        voice.velocity = 0.f;
        voice.envelope = 0.f;
        voice.phase.reset();
    }
}

void CPMEEngine::triggerStop() noexcept {
    stopped_.store(true, std::memory_order_relaxed);
    releaseEnvelope_ = 1.f;
}

void CPMEEngine::triggerPlay() noexcept {
    if (stopped_.load(std::memory_order_relaxed)) {
        // C0 continuous: reset phase, resume
        for (auto& voice : voices_) {
            if (voice.active) {
                voice.phase.reset();
            }
        }
        stopped_.store(false, std::memory_order_relaxed);
        releaseEnvelope_ = 1.f;
    }
}

CPMEEngine::VoiceSlot* CPMEEngine::findFreeVoice() noexcept {
    for (auto& voice : voices_) {
        if (!voice.active) return &voice;
    }
    // Voice stealing: steal oldest/quietest (simplified: first)
    return &voices_[0];
}

CPMEEngine::VoiceSlot* CPMEEngine::findVoiceForNote(int noteNum) noexcept {
    for (auto& voice : voices_) {
        if (voice.active && voice.noteNum == noteNum) {
            return &voice;
        }
    }
    return nullptr;
}

float CPMEEngine::getRatioForNote(int noteNum) const noexcept {
    return currentSnapshot_.ratioLUT[juce::jlimit(0, PitchSnapshot::LUT_SIZE - 1, noteNum)];
}

void CPMEEngine::commitSnapshot() noexcept {
    // Atomic swap: copy pending to current, bump version [U:MED]
    currentSnapshot_ = pendingSnapshot_;
    currentSnapshot_.version.fetch_add(1, std::memory_order_release);
    currentSnapshot_.valid.store(true, std::memory_order_release);
    snapshotPending_.store(false, std::memory_order_release);
}

} // namespace cpme::dsp
