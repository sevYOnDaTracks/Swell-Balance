// Swell Balance — adaptive spectral balancer (Swell Audio)
// STFT / weighted overlap-add engine. No allocation, locks or I/O after prepare().
#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace swell
{
constexpr int kNumRegions = 4;
constexpr int kMaxChannels = 2;
constexpr int kBandsPerOctave = 6;   // internal analysis grid: 1/6 octave
constexpr int kMaxBands = 64;
constexpr double kFirstBandHz = 20.0;

struct BalanceSettings
{
    float amount = 5.0f;                 // 0..10
    float attack = 5.0f;                 // 0..10 -> mapping::attackMs
    float release = 3.0f;                // 0..10 -> mapping::releaseMs
    float squash = 0.0f;                 // 0..10
    float squashCal = 0.0f;              // dB, shifts squash detector reference
    std::array<float, kNumRegions> pref { 0.0f, 0.0f, 0.0f, 0.0f };          // -10..+10
    std::array<float, kNumRegions> freq { 120.0f, 500.0f, 2500.0f, 8000.0f }; // Hz
    std::array<bool, kNumRegions> enabled { true, true, true, true };
    std::array<bool, kNumRegions> solo { false, false, false, false };
    float rangeLo = 20.0f, rangeHi = 20000.0f;
    bool linked = true;
};

namespace mapping
{
    inline double attackMs (double v)  { return 5.0  * std::pow (60.0,  juce::jlimit (0.0, 10.0, v) / 10.0); } // 5 ms .. 300 ms
    inline double releaseMs (double v) { return 30.0 * std::pow (100.0, juce::jlimit (0.0, 10.0, v) / 10.0); } // 30 ms .. 3 s
    constexpr double prefDbPerUnit = 0.8;   // preference +-10 -> +-8 dB at Amount 10
}

// Tuning constants of the correction law (documented in docs/DESIGN.md)
namespace tuning
{
    constexpr double profileWeight = 0.2;   // reference = 0.2 * long-term profile + 0.8 * broad trend
    constexpr double deadbandDb = 0.75;     // neutral zone
    constexpr double boostRatio = 0.8;      // boosts are gentler than cuts
    constexpr double cutRatio = 1.0;
    constexpr double boostCeilDb = 8.0;     // soft ceilings
    constexpr double cutCeilDb = 12.0;
    constexpr double squashMaxRatio = 0.75; // Squash 10 => 4:1 above threshold
    constexpr double squashHeadroomDb = 3.0;
    constexpr double squashKneeDb = 6.0;
    constexpr double makeupLimitDb = 6.0;
}

class SpectralBalancer
{
public:
    SpectralBalancer() = default;

    void prepare (double sampleRate, int fftOrder, int numChannels);
    void reset();

    int getLatencySamples() const noexcept { return fftSize; }
    int getFftSize() const noexcept        { return fftSize; }
    int getHopSize() const noexcept        { return hop; }

    // in/out: numChannels (<= prepared). det: detection channels (nullptr => main input)
    void process (const float* const* in, float* const* out, int numChannels,
                  const float* const* det, int numDet, int numSamples,
                  const BalanceSettings& settings) noexcept;

    // Display / test access (analysis channel 0), thread-safe reads
    int getNumBands() const noexcept { return numBands; }
    double getBandFrequency (int k) const noexcept { return bandHz[(size_t) juce::jlimit (0, kMaxBands - 1, k)]; }
    float getDisplayGainDb (int k) const noexcept  { return dispGain[(size_t) k].load (std::memory_order_relaxed); }
    float getDisplayLevelDb (int k) const noexcept { return dispLevel[(size_t) k].load (std::memory_order_relaxed); }
    float getDisplayMakeupDb() const noexcept      { return dispMakeup.load (std::memory_order_relaxed); }
    // Correction in dB at an arbitrary frequency (interpolated, analysis channel 0, incl. makeup)
    double getCorrectionAtHz (double hz) const noexcept;

private:
    struct Analysis
    {
        std::array<double, kMaxBands> epow {}, ref {}, prof {}, g {}, var {}, sqRef {};
        double longDb = -120.0, makeup = 0.0, shift = 0.0, kin = 0.0, kout = 0.0, gate = 0.0;
        bool init = false;
        int64_t ageFrames = 0;
    };

    void processFrame (const BalanceSettings& s, int numChannels, bool useDet, int numDet) noexcept;
    void analyse (Analysis& a, const float* power, const BalanceSettings& s) noexcept;
    double weightedQuantile (const double* v, const double* w, int numBands, double q) noexcept;
    void smoothSettings (const BalanceSettings& s, bool snap) noexcept;
    void computeBandGainsToBins (const Analysis& a, float* binGain, bool anySolo) const noexcept;

    double sr = 48000.0;
    int fftOrder = 11, fftSize = 2048, hop = 512, mask = 2047, numBins = 1025;
    int preparedChannels = 2;
    std::unique_ptr<juce::dsp::FFT> fft;

    std::vector<float> window;                     // sqrt-Hann (periodic)
    std::array<std::vector<float>, kMaxChannels> inRing, detRing, acc, spec;
    std::vector<float> work, power, powerTmp, binGain;
    int pos = 0, hopCount = 0;

    // band layout
    int numBands = 0;
    std::array<double, kMaxBands> bandHz {}, nominalBins {}, kWeight {};
    std::vector<int> bandStart, bandCount, wIdx;
    std::vector<float> wVal;
    std::vector<float> binBandPos;                 // fractional band index per bin
    std::array<double, 13> smoothKernel {};        // gaussian, sigma = 2 bands (1/3 oct)
    static constexpr int kKernelRadius = 6;
    std::vector<int> gKernStart, gKernCount, gKernFirst;
    std::vector<float> gKernW;

    // smoothed settings (per frame)
    struct Smoothed
    {
        double amount = 0, squash = 0, cal = 0, lo = 20, hi = 20000;
        std::array<double, kNumRegions> pref {}, logFreq {}, en {};
        bool init = false;
    } sm;

    std::array<std::array<double, kMaxBands>, kNumRegions> regW {};
    std::array<double, kMaxBands> rangeW {}, enableW {};
    std::array<std::vector<float>, kNumRegions> regBinW;   // per-bin region weight (solo)

    std::array<Analysis, kMaxChannels> an;
    bool lastLinked = true;

    // scratch (no allocation in process)
    std::array<double, kMaxBands> tmpA {}, tmpB {}, tmpC {}, tmpL {}, tmpP {}, tmpConf {}, tmpStab {};
    std::array<std::pair<double, double>, kMaxBands> medianScratch {};

    std::array<std::atomic<float>, kMaxBands> dispGain {}, dispLevel {};
    std::atomic<float> dispMakeup { 0.0f };
};

} // namespace swell
