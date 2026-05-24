#pragma once
#include <JuceHeader.h>
#include <emmintrin.h>  // SSE2
#include <pmmintrin.h>  // SSE3

namespace cpme::simd {

// 64-byte cache line alignment for all DSP structs [U:MED]
struct alignas(64) SIMDAlign {};

// Fallback scalar implementations when SIMD unavailable
inline float fast_clamp(float x, float lo, float hi) noexcept {
    return x < lo ? lo : (x > hi ? hi : x);
}

inline float fast_abs(float x) noexcept { return x < 0.f ? -x : x; }

// Branchless sign/mask operations
[[maybe_unused]] inline __m128 mmask_le_ps(__m128 a, __m128 b) noexcept {
    return _mm_cmple_ps(a, b);
}

[[maybe_unused]] inline __m128 mmask_and_ps(__m128 a, __m128 b) noexcept {
    return _mm_and_ps(a, b);
}

[[maybe_unused]] inline __m128 mmin_ps(__m128 a, __m128 b) noexcept {
    return _mm_min_ps(a, b);
}

[[maybe_unused]] inline __m128 mmax_ps(__m128 a, __m128 b) noexcept {
    return _mm_max_ps(a, b);
}

// Hard clamp to [-1.0, 1.0] - zero-alloc, branchless inner loop primitive
[[maybe_unused]] inline __m128 hard_clamp_unit(__m128 x) noexcept {
    const __m128 one = _mm_set1_ps(1.0f);
    const __m128 neg_one = _mm_set1_ps(-1.0f);
    __m128 clamped = mmax_ps(x, neg_one);
    return mmin_ps(clamped, one);
}

inline float hard_clamp_scalar(float x) noexcept {
    return fast_clamp(x, -1.0f, 1.0f);
}

// Load/store with alignment hints
[[maybe_unused]] inline __m128 load_aligned(const float* p) noexcept {
    return _mm_load_ps(p);
}

[[maybe_unused]] inline void store_aligned(float* p, __m128 v) noexcept {
    _mm_store_ps(p, v);
}

[[maybe_unused]] inline __m128 loadu(const float* p) noexcept {
    return _mm_loadu_ps(p);
}

[[maybe_unused]] inline void storeu(float* p, __m128 v) noexcept {
    _mm_storeu_ps(p, v);
}

} // namespace cpme::simd
