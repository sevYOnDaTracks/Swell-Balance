// Swell Balance — complete audio path: spectral engine + latency-aligned dry, mix,
// wet trim, delta / detector listen, output, bypass and quality switching.
#pragma once

#include "SpectralBalancer.h"

namespace swell
{
enum class Listen { off = 0, detector = 1, delta = 2 };

struct EngineParams : BalanceSettings
{
    int quality = 1;            // 0 low latency, 1 normal, 2 high
    bool sidechain = false;
    Listen listen = Listen::off;
    float wetTrimDb = 0.0f;
    float mix = 1.0f;           // 0..1
    float outputDb = 0.0f;
    bool bypass = false;
};

class BalanceEngine
{
public:
    static constexpr int kNumQualities = 3;

    // FFT order for a quality at a sample rate (keeps the resolution in Hz roughly constant)
    static int fftOrderFor (int quality, double sampleRate) noexcept
    {
        const int base = quality == 0 ? 10 : (quality == 2 ? 12 : 11);  // at 44.1/48 kHz
        int extra = 0;
        for (double f = 48000.0 * 1.5; sampleRate > f && extra < 3; f *= 2.0) ++extra;
        return base + extra;
    }

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void setQualityImmediate (int quality) noexcept;   // call before reporting latency in prepare

    int getLatencySamples() const noexcept { return engines[(size_t) activeQuality.load (std::memory_order_relaxed)].getLatencySamples(); }
    int getActiveQuality() const noexcept  { return activeQuality.load (std::memory_order_relaxed); }
    const SpectralBalancer& getActiveBalancer() const noexcept { return engines[(size_t) activeQuality.load (std::memory_order_relaxed)]; }

    // io: numChannels in-place buffers. sc may be nullptr / numSc 0.
    void process (float* const* io, int numChannels, const float* const* sc, int numSc,
                  int numSamples, const EngineParams& p) noexcept;

private:
    void processChunk (float* const* io, int numChannels, const float* const* sc, int numSc,
                       int offset, int n, const EngineParams& p) noexcept;

    double sr = 48000.0;
    int maxBlock = 512, prepChannels = 2;
    std::array<SpectralBalancer, kNumQualities> engines;
    std::atomic<int> activeQuality { 1 };
    int pendingQuality = 1;
    bool snapSmoothers = true;

    // Gapless quality switch: the new engine runs in parallel (warm-up) while the current one is heard,
    // then the output crossfades to it. Each side keeps its own latency alignment for dry / delta / bypass.
    int warmupLeft = 0, xfadePos = 0;
    static constexpr int kXfadeLen = 1024;
    int warmupLengthFor (int quality) const noexcept;

    std::array<std::vector<float>, kMaxChannels> wet, wetNext, dryLine, detLine;
    int dlMask = 0, dlPos = 0;

    juce::SmoothedValue<float> wetTrim, mix, outGain, bypassMix;
};

} // namespace swell
