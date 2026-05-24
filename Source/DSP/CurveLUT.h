#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include "Voice.h"

namespace cpme::dsp {

// ============================================================================
// CURVE LUT - UI-thread composed, audio-thread sampled [U:LOW]
// FinalPitch(x) = PitchCurve(WarpCurve(x)), x ∈ [0,1] (key/127)
// ============================================================================

class CurveLUT {
public:
    static constexpr int SIZE = 128;
    
    CurveLUT() noexcept {
        reset();
    }
    
    void reset() noexcept {
        // Default: linear mapping
        for (int i = 0; i < SIZE; ++i) {
            pitchLUT_[i] = static_cast<float>(i) / (SIZE - 1);
            warpLUT_[i] = static_cast<float>(i) / (SIZE - 1);
            composedLUT_[i] = static_cast<float>(i) / (SIZE - 1);
        }
    }
    
    // Set pitch curve points (UI thread)
    void setPitchCurve(const float* values, int numPoints) noexcept {
        jassert(numPoints <= SIZE);
        for (int i = 0; i < numPoints && i < SIZE; ++i) {
            pitchLUT_[i] = juce::jlimit(0.f, 1.f, values[i]);
        }
    }
    
    // Set warp curve points (UI thread)
    void setWarpCurve(const float* values, int numPoints) noexcept {
        jassert(numPoints <= SIZE);
        for (int i = 0; i < numPoints && i < SIZE; ++i) {
            warpLUT_[i] = juce::jlimit(0.f, 1.f, values[i]);
        }
    }
    
    // Compose curves: FinalPitch(x) = PitchCurve(WarpCurve(x)) [U:LOW]
    void composeCurves() noexcept {
        for (int i = 0; i < SIZE; ++i) {
            // Warp index lookup
            const float warpedX = warpLUT_[i];
            const float warpedIdx = warpedX * (SIZE - 1);
            const int idxLo = static_cast<int>(warpedIdx);
            const int idxHi = juce::jlimit(0, SIZE - 1, idxLo + 1);
            const float mu = static_cast<float>(warpedIdx - idxLo);
            
            // Linear interpolate pitch curve at warped position
            const float p0 = pitchLUT_[idxLo];
            const float p1 = pitchLUT_[idxHi];
            composedLUT_[i] = p0 + mu * (p1 - p0);
        }
    }
    
    // Get composed LUT value at MIDI note index
    inline float getComposed(int noteIdx) const noexcept {
        return composedLUT_[juce::jlimit(0, SIZE - 1, noteIdx)];
    }
    
    // Get raw arrays for snapshot building
    const std::array<float, SIZE>& getComposedLUT() const noexcept { return composedLUT_; }
    const std::array<float, SIZE>& getWarpLUT() const noexcept { return warpLUT_; }
    
private:
    std::array<float, SIZE> pitchLUT_;
    std::array<float, SIZE> warpLUT_;
    std::array<float, SIZE> composedLUT_;
};

} // namespace cpme::dsp
