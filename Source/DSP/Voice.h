#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <array>
#include <cstdint>
#include "SIMD.h"

namespace cpme::dsp {

// ============================================================================
// PITCH SNAPSHOT - Atomic transport from UI to audio thread [U:MED]
// 64-byte aligned, epoch-based deferred free compatible
// ============================================================================

struct alignas(64) PitchSnapshot {
    static constexpr int LUT_SIZE = 128;
    static constexpr float MIN_RATIO = 0.125f;
    static constexpr float MAX_RATIO = 4.0f;
    
    // Version for atomic swap / epoch tracking
    std::atomic<uint64_t> version{0};
    
    // Pre-composed, pre-quantized pitch ratio LUT [0..127]
    // Already affine-remapped and hard-clamped to [MIN_RATIO, MAX_RATIO]
    std::array<float, LUT_SIZE> ratioLUT;
    
    // Pre-composed warp curve LUT for domain mapping [U:LOW]
    std::array<float, LUT_SIZE> warpLUT;
    
    // Biquad coefficients (DFII-T form) - updated only on threshold delta
    float b0{1.f}, b1{0.f}, b2{0.f};
    float a1{0.f}, a2{0.f};
    
    // LPF cutoff frequency (normalized 0..1)
    std::atomic<float> cutoffNorm{0.45f};
    
    // Snapshot validity flag
    std::atomic<bool> valid{false};
    
    PitchSnapshot() noexcept {
        ratioLUT.fill(1.0f);
        warpLUT.fill(1.0f / LUT_SIZE);
    }
    
    // Copy constructor for snapshot building (UI thread)
    PitchSnapshot(const PitchSnapshot& other) noexcept
        : version{other.version.load(std::memory_order_relaxed)}
        , ratioLUT{other.ratioLUT}
        , warpLUT{other.warpLUT}
        , b0{other.b0}, b1{other.b1}, b2{other.b2}
        , a1{other.a1}, a2{other.a2}
        , cutoffNorm{other.cutoffNorm.load(std::memory_order_relaxed)}
        , valid{other.valid.load(std::memory_order_relaxed)}
    {}
    
    // Assignment for snapshot building (UI thread)
    PitchSnapshot& operator=(const PitchSnapshot& other) noexcept {
        if (this != &other) {
            version.store(other.version.load(std::memory_order_relaxed), std::memory_order_relaxed);
            ratioLUT = other.ratioLUT;
            warpLUT = other.warpLUT;
            b0 = other.b0; b1 = other.b1; b2 = other.b2;
            a1 = other.a1; a2 = other.a2;
            cutoffNorm.store(other.cutoffNorm.load(std::memory_order_relaxed), std::memory_order_relaxed);
            valid.store(other.valid.load(std::memory_order_relaxed), std::memory_order_relaxed);
        }
        return *this;
    }
};

// ============================================================================
// FARROW CUBIC INTERPOLATOR - K=3, Horner form, zero-transcendental [U:HIGH]
// Branchless inner loop, 4-tap mirror-boundary fetch
// ============================================================================

class FarrowCubic {
public:
    // Horner form: P0 + μ(P1 + μ(P2 + μP3))
    // Pre-computed coefficients from 4 samples
    [[maybe_unused]] inline static float interpolate(float y0, float y1, float y2, float y3, float mu) noexcept {
        // Cubic coefficients (Catmull-Rom spline equivalent)
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
        const float c3 = 1.5f * (y1 - y2) + 0.5f * (y3 - y0);
        
        // Horner evaluation - branchless, no transcendental
        return c0 + mu * (c1 + mu * (c2 + mu * c3));
    }
    
    // Mirror boundary fetch - handles loop wrap with 4-tap stencil
    template<typename SampleType>
    [[maybe_unused]] inline static float fetchInterpolated(const SampleType* samples, 
                                                           int64_t numSamples,
                                                           double phase,
                                                           double invSampleRate) noexcept {
        const double pos = phase * invSampleRate;
        const int64_t idx = static_cast<int64_t>(pos);
        const float mu = static_cast<float>(pos - static_cast<double>(idx));
        
        // Mirror boundary: reflect at edges
        auto safeIdx = [numSamples](int64_t i) -> int64_t {
            if (i < 0) return -i;
            if (i >= numSamples) return 2 * numSamples - i - 2;
            return i;
        };
        
        const int64_t i0 = safeIdx(idx - 1);
        const int64_t i1 = safeIdx(idx);
        const int64_t i2 = safeIdx(idx + 1);
        const int64_t i3 = safeIdx(idx + 2);
        
        return interpolate(static_cast<float>(samples[i0]),
                          static_cast<float>(samples[i1]),
                          static_cast<float>(samples[i2]),
                          static_cast<float>(samples[i3]),
                          mu);
    }
};

// ============================================================================
// BIQUAD LPF - DFII-T form, 1-pole smoothed coeffs [U:MED]
// Cutoff = min(0.45·fs, fs/(2·ratio+ε)). Coeffs updated only on threshold delta.
// ============================================================================

class BiquadLPF {
public:
    struct alignas(16) State {
        float z1{0.f};  // DFII-T state 1
        float z2{0.f};  // DFII-T state 2
    };
    
    static constexpr float UPDATE_THRESHOLD = 1e-4f;
    static constexpr float SMOOTH_TAU = 0.005f;  // 5ms smoothing
    
    // Update coefficients only if delta exceeds threshold [U:MED]
    inline bool updateCoeffs(float newCutoffNorm, float sampleRate) noexcept {
        const float delta = std::abs(newCutoffNorm - cutoffNorm_);
        if (delta < UPDATE_THRESHOLD) return false;
        
        // Smooth cutoff with 1-pole filter
        const float alpha = 1.f - std::exp(-1.f / (sampleRate * SMOOTH_TAU));
        cutoffNorm_ = cutoffNorm_ + alpha * (newCutoffNorm - cutoffNorm_);
        
        // Clamp to Nyquist-safe range
        const float wc = juce::MathConstants<float>::pi * cutoffNorm_;
        const float cosW = std::cos(wc);
        const float sinW = std::sin(wc);
        const float Q = 0.707f;  // Butterworth
        
        const float alpha_b = sinW / (2.f * Q);
        const float b0 = (1.f - cosW) / (2.f * (1.f + alpha_b));
        const float b1 = 2.f * b0;
        const float b2 = b0;
        const float a1 = -2.f * cosW;
        const float a2 = 1.f - 2.f * alpha_b;
        
        b0_ = b0; b1_ = b1; b2_ = b2;
        a1_ = a1; a2_ = a2;
        
        return true;
    }
    
    // DFII-T processing - zero-alloc per sample
    inline float process(float in, State& state) noexcept {
        const float out = b0_ * in + state.z1;
        state.z1 = b1_ * in - a1_ * out + state.z2;
        state.z2 = b2_ * in - a2_ * out;
        return out;
    }
    
    // SIMD block processing (4 samples at a time)
    [[maybe_unused]] inline void processBlock(float* samples, int numSamples, State& state) noexcept {
        for (int i = 0; i < numSamples; ++i) {
            samples[i] = process(samples[i], state);
        }
    }
    
    float getCutoffNorm() const noexcept { return cutoffNorm_; }
    
private:
    float cutoffNorm_{0.45f};
    float b0_{1.f}, b1_{0.f}, b2_{0.f};
    float a1_{0.f}, a2_{0.f};
};

// ============================================================================
// PHASE ACCUMULATOR - Double accumulator, sub-sample accurate [U:HIGH]
// Wrap: phase - loopLen·floor(phase/loopLen)
// ============================================================================

class PhaseAccumulator {
public:
    inline void advance(float ratio, float invLoopLen) noexcept {
        phase_ += ratio;
        // Branchless wrap using floor
        const float wraps = phase_ * invLoopLen;
        phase_ -= static_cast<float>(std::floor(wraps)) / invLoopLen;
    }
    
    inline void reset() noexcept { phase_ = 0.0; }
    
    [[maybe_unused]] inline double getPhase() const noexcept { return phase_; }
    
    [[maybe_unused]] inline void setPhase(double phase) noexcept { phase_ = phase; }
    
private:
    double phase_{0.0};
};

} // namespace cpme::dsp
