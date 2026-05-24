# CPME - Curve-Programmable Multi-Layer Sampler Engine

## Architecture Overview

Pure JUCE C++17/20 real-time sampler with lock-free DSP, deterministic architecture, and TBR-VP compliance.

**Target:** <2.0ms WCET @ 48kHz/512 samples | Zero-alloc audio callback | Branchless inner loop

## Core Components

### Audio Thread (Lock-Free, Zero-Alloc)
- **Farrow Cubic Interpolator** (K=3): Horner form `P0 + μ(P1 + μ(P2 + μP3))`, 4-tap mirror boundary
- **Biquad LPF** (DFII-T): Dynamic cutoff `min(0.45·fs, fs/(2·ratio+ε))`, 1-pole smoothed (τ=5ms)
- **Phase Accumulator**: Double accumulator, sub-sample accurate, branchless wrap
- **Hard Clamp**: Output clamped to ±1.0, zero-alloc, branchless

### UI Thread (File I/O, Curve Editing)
- **Curve Composition**: `FinalPitch(x) = PitchCurve(WarpCurve(x))`, x ∈ [0,1] (key/127)
- **LUT Generation**: Full 128-point composed LUT, zero curve math in audio callback
- **Affine Remapping**: Scale/offset with hard anchoring to eliminate FP drift
- **3-Decimal Quantization**: `round(cents·1000)/1000` at parameter boundary only

### Worker Thread (Async Operations)
- **Sample Loading**: Async decode via `juce::Thread::launch()`
- **Adaptive LUT**: Optional GPU staging for future expansion

### Memory Model
- **64-byte Cache Alignment**: All DSP structs aligned to cache line
- **Pre-allocated Voices**: 64 voice slots, O(1) per sample/layer
- **Epoch-based Deferred Free**: Snapshot swaps via atomic version bump

## Atomic Snapshot Transport [U:MED]

```cpp
struct alignas(64) PitchSnapshot {
    std::atomic<uint64_t> version{0};
    std::array<float, 128> ratioLUT;   // Pre-composed, pre-quantized
    std::array<float, 128> warpLUT;    // Domain warping
    float b0, b1, b2, a1, a2;          // Biquad coeffs
    std::atomic<float> cutoffNorm;
    std::atomic<bool> valid{false};
};
```

**Protocol:**
1. UI thread builds `pendingSnapshot_`
2. Sets `snapshotPending_.store(true, release)`
3. Audio thread detects pending, calls `commitSnapshot()`
4. Atomic copy + version bump + `valid.store(true)`

## Elite Min/Max Enforcement

1. **Scan** composed LUT for true extrema: `raw_min, raw_max, min_idx, max_idx`
2. **Affine Remap**: `scale = (c_max - c_min)/(raw_max - raw_min + ε)`
3. **Hard Anchor**: `scaled[min_idx] = c_min, scaled[max_idx] = c_max`
4. **Degenerate Guard**: `|range| < 1e-9 → fixed pitch at midpoint`
5. **Quantize**: `cents_q = round(scaled·1000)/1000`
6. **Convert**: `ratio = 2^(cents_q/1200)·(f_root/f_orig)`, clamp [0.125, 4.0]

## Transport Controls

- **Default**: Looping, multi-file layers share ratio, independent phase accumulators
- **Spacebar Stop**: Exponential release (~5ms, α=exp(-1/(fs·0.005)))
  - `env → 0 → phase reset → resume`
  - C0 continuous (no clicks)
- **Polyphony**: 64 pre-allocated voices, voice stealing on exhaustion

## TBR-VP Protocol Tags

| Tag | Meaning | Usage |
|-----|---------|-------|
| `[U:LOW]` | Low uncertainty, well-understood | Curve LUT, AST |
| `[U:MED]` | Medium uncertainty, requires testing | Snapshot transport, biquad |
| `[U:HIGH]` | High uncertainty, benchmark required | Inner loop WCET |
| `[REQUIRES BENCHMARKING]` | Empirical validation needed | Alias rejection, CPU |

## Validation Gates

- [ ] **WCET Profiling**: Measure worst-case @ 48kHz/512
- [ ] **Aliasing Sweep**: Ratio ≤4, verify >-60dB rejection
- [ ] **Spacebar Stress**: Rapid stop/play, check for clicks
- [ ] **Degenerate Matrix**: Test edge cases (empty LUT, zero range)
- [ ] **Atomic Snapshot Spam**: Flood updates, verify no dropouts

## Building

```bash
# Clone JUCE submodule
git submodule update --init --recursive

# Build (Linux/macOS)
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)

# Build (Windows)
scripts/build.ps1
```

## Project Structure

```
/workspace
├── CMakeLists.txt          # JUCE plugin config, VST3/AU/CLAP export
├── Source/
│   ├── PluginProcessor.*   # JUCE AudioProcessor wrapper
│   ├── PluginEditor.*      # Basic UI with transport controls
│   └── DSP/
│       ├── SIMD.h          # SSE2/SSE3 primitives, hard clamp
│       ├── Voice.h         # PitchSnapshot, FarrowCubic, BiquadLPF, PhaseAccumulator
│       ├── CurveLUT.h      # UI-thread curve composition
│       ├── CPMEEngine.*    # Core sampler engine
│       ├── AudioSource.h   # Sample buffer wrapper
│       ├── Resampler.h     # Placeholder for async SRC
│       └── ExpressionAST.h # Future formula parsing
└── cue/                    # CUE validation scripts (future)
```

## License

TBD
