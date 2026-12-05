#include "SpectralBalancer.h"
#include <algorithm>
#include <cmath>

namespace swell
{
namespace
{
    inline double smoothstep (double x, double e0, double e1) noexcept
    {
        const double t = juce::jlimit (0.0, 1.0, (x - e0) / (e1 - e0));
        return t * t * (3.0 - 2.0 * t);
    }

    // quadratic soft knee: 0 below -k/2, identity above +k/2
    inline double softKnee (double e, double k) noexcept
    {
        if (e <= -0.5 * k) return 0.0;
        if (e >= 0.5 * k)  return e;
        const double t = e + 0.5 * k;
        return t * t / (2.0 * k);
    }

    inline double raisedCos (double t) noexcept   // t in [0,1] -> 0..1
    {
        t = juce::jlimit (0.0, 1.0, t);
        return 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t);
    }

    inline double toDb (double p) noexcept { return 10.0 * std::log10 (p + 1.0e-20); }

    constexpr double kRegionSigmaOct = 0.85;
}

//==============================================================================
void SpectralBalancer::prepare (double sampleRate, int order, int numChannels)
{
    sr = sampleRate;
    fftOrder = order;
    fftSize = 1 << order;
    hop = fftSize / 4;
    mask = fftSize - 1;
    numBins = fftSize / 2 + 1;
    preparedChannels = juce::jlimit (1, kMaxChannels, numChannels);
    fft = std::make_unique<juce::dsp::FFT> (order);

    window.assign ((size_t) fftSize, 0.0f);
    for (int n = 0; n < fftSize; ++n)
        window[(size_t) n] = (float) std::sin (juce::MathConstants<double>::pi * n / fftSize);

    for (int c = 0; c < kMaxChannels; ++c)
    {
        inRing[(size_t) c].assign ((size_t) fftSize, 0.0f);
        detRing[(size_t) c].assign ((size_t) fftSize, 0.0f);
        acc[(size_t) c].assign ((size_t) fftSize, 0.0f);
        spec[(size_t) c].assign ((size_t) fftSize * 2, 0.0f);
    }
    work.assign ((size_t) fftSize * 2, 0.0f);
    power.assign ((size_t) numBins, 0.0f);
    powerTmp.assign ((size_t) numBins, 0.0f);
    binGain.assign ((size_t) numBins, 1.0f);

    // ---- band layout (1/6 octave, triangular weights in log-frequency)
    const double binHz = sr / fftSize;
    const double topHz = std::min (20000.0, 0.45 * sr);
    numBands = 0;
    while (numBands < kMaxBands && kFirstBandHz * std::pow (2.0, (double) numBands / kBandsPerOctave) <= topHz)
        ++numBands;

    bandStart.assign ((size_t) numBands, 0);
    bandCount.assign ((size_t) numBands, 0);
    wIdx.clear(); wVal.clear();
    wIdx.reserve ((size_t) numBins * 4); wVal.reserve ((size_t) numBins * 4);

    for (int k = 0; k < numBands; ++k)
    {
        const double fc = kFirstBandHz * std::pow (2.0, (double) k / kBandsPerOctave);
        bandHz[(size_t) k] = fc;
        const double bwHz = fc * (std::pow (2.0, 0.5 / kBandsPerOctave) - std::pow (2.0, -0.5 / kBandsPerOctave));
        nominalBins[(size_t) k] = bwHz / binHz;
        const double delta = std::max (1.0 / kBandsPerOctave, std::log2 ((fc + 1.5 * binHz) / fc));

        bandStart[(size_t) k] = (int) wIdx.size();
        double sum = 0.0;
        for (int b = 1; b < numBins; ++b)
        {
            const double x = std::abs (std::log2 (b * binHz / fc)) / delta;
            if (x < 1.0)
            {
                wIdx.push_back (b);
                wVal.push_back ((float) (1.0 - x));
                sum += 1.0 - x;
            }
        }
        if (sum <= 0.0)
        {
            wIdx.push_back (juce::jlimit (1, numBins - 1, (int) std::lround (fc / binHz)));
            wVal.push_back (1.0f);
            sum = 1.0;
        }
        bandCount[(size_t) k] = (int) wIdx.size() - bandStart[(size_t) k];
        for (int i = bandStart[(size_t) k]; i < (int) wIdx.size(); ++i)
            wVal[(size_t) i] = (float) (wVal[(size_t) i] / sum);
    }

    binBandPos.assign ((size_t) numBins, 0.0f);
    for (int b = 0; b < numBins; ++b)
    {
        const double f = std::max (1, b) * binHz;
        binBandPos[(size_t) b] = (float) juce::jlimit (0.0, (double) (numBands - 1), kBandsPerOctave * std::log2 (f / kFirstBandHz));
    }

    for (auto& v : regBinW)
        v.assign ((size_t) numBins, 0.0f);

    // gaussian kernel, sigma = 2 bands = 1/3 octave
    for (int i = -kKernelRadius; i <= kKernelRadius; ++i)
        smoothKernel[(size_t) (i + kKernelRadius)] = std::exp (-0.5 * (i / 2.0) * (i / 2.0));

    // loudness weighting for the makeup (rough K-weighting: low end discounted, presence lifted)
    for (int k = 0; k < numBands; ++k)
    {
        const double lf = std::log2 (bandHz[(size_t) k]);
        const double lowCut = 0.05 + 0.95 * smoothstep (lf, std::log2 (40.0), std::log2 (250.0));
        const double presence = 1.0 + 0.6 * smoothstep (lf, std::log2 (1000.0), std::log2 (3000.0));
        kWeight[(size_t) k] = lowCut * presence;
    }

    // per-band correction-smoothing kernels
    gKernStart.assign ((size_t) numBands, 0); gKernCount.assign ((size_t) numBands, 0); gKernFirst.assign ((size_t) numBands, 0);
    gKernW.clear();
    for (int k = 0; k < numBands; ++k)
    {
        const double spacingHz = bandHz[(size_t) k] * (std::pow (2.0, 1.0 / kBandsPerOctave) - 1.0);
        const double sigma = juce::jlimit (2.0, 8.0, 2.0 * binHz / spacingHz);
        const int rad = (int) std::ceil (2.5 * sigma);
        const int j0 = juce::jmax (0, k - rad), j1 = juce::jmin (numBands - 1, k + rad);
        gKernStart[(size_t) k] = (int) gKernW.size();
        gKernFirst[(size_t) k] = j0;
        gKernCount[(size_t) k] = j1 - j0 + 1;
        double wsum = 0.0;
        for (int j = j0; j <= j1; ++j) { const double w = std::exp (-0.5 * ((j - k) / sigma) * ((j - k) / sigma)); gKernW.push_back ((float) w); wsum += w; }
        for (int i = gKernStart[(size_t) k]; i < (int) gKernW.size(); ++i) gKernW[(size_t) i] = (float) (gKernW[(size_t) i] / wsum);
    }

    reset();
}

void SpectralBalancer::reset()
{
    for (int c = 0; c < kMaxChannels; ++c)
    {
        std::fill (inRing[(size_t) c].begin(), inRing[(size_t) c].end(), 0.0f);
        std::fill (detRing[(size_t) c].begin(), detRing[(size_t) c].end(), 0.0f);
        std::fill (acc[(size_t) c].begin(), acc[(size_t) c].end(), 0.0f);
        an[(size_t) c] = Analysis {};
    }
    pos = 0;
    hopCount = 0;
    sm.init = false;
    for (int k = 0; k < kMaxBands; ++k)
    {
        dispGain[(size_t) k].store (0.0f);
        dispLevel[(size_t) k].store (-120.0f);
    }
    dispMakeup.store (0.0f);
}

//==============================================================================
void SpectralBalancer::process (const float* const* in, float* const* out, int numChannels,
                                const float* const* det, int numDet, int numSamples,
                                const BalanceSettings& s) noexcept
{
    numChannels = juce::jlimit (1, preparedChannels, numChannels);
    const bool useDet = det != nullptr && numDet > 0;
    numDet = useDet ? juce::jlimit (1, kMaxChannels, numDet) : 0;

    for (int i = 0; i < numSamples; ++i)
    {
        for (int c = 0; c < numChannels; ++c)
        {
            inRing[(size_t) c][(size_t) pos] = in[c][i];
            auto& a = acc[(size_t) c][(size_t) pos];
            out[c][i] = a;
            a = 0.0f;
        }
        for (int d = 0; d < numDet; ++d)
            detRing[(size_t) d][(size_t) pos] = det[d][i];

        pos = (pos + 1) & mask;

        if (++hopCount == hop)
        {
            hopCount = 0;
            processFrame (s, numChannels, useDet, numDet);
        }
    }
}

//==============================================================================
void SpectralBalancer::smoothSettings (const BalanceSettings& s, bool snap) noexcept
{
    const double framesPerSec = sr / hop;
    const double c = snap ? 0.0 : std::exp (-1.0 / (0.04 * framesPerSec)); // 40 ms
    auto sm1 = [c] (double& v, double target) { v = target + (v - target) * c; };

    sm1 (sm.amount, s.amount / 10.0);
    sm1 (sm.squash, s.squash / 10.0);
    sm1 (sm.cal, s.squashCal);
    sm1 (sm.lo, std::log2 (std::max (10.0f, s.rangeLo)));
    sm1 (sm.hi, std::log2 (std::max (10.0f, s.rangeHi)));
    for (int r = 0; r < kNumRegions; ++r)
    {
        sm1 (sm.pref[(size_t) r], s.pref[(size_t) r]);
        sm1 (sm.logFreq[(size_t) r], std::log2 (std::max (10.0f, s.freq[(size_t) r])));
        sm1 (sm.en[(size_t) r], s.enabled[(size_t) r] ? 1.0 : 0.0);
    }

    // region weights: partition of unity over the band grid
    for (int k = 0; k < numBands; ++k)
    {
        const double lf = std::log2 (bandHz[(size_t) k]);
        std::array<double, kNumRegions> b {};
        double sum = 0.0;
        for (int r = 0; r < kNumRegions; ++r)
        {
            const double x = (lf - sm.logFreq[(size_t) r]) / kRegionSigmaOct;
            double v = std::exp (-0.5 * x * x);
            if (r == 0 && x < 0.0) v = 1.0;                       // lows: shelf below its point
            if (r == kNumRegions - 1 && x > 0.0) v = 1.0;         // highs: shelf above its point
            b[(size_t) r] = v + 1.0e-12;
            sum += b[(size_t) r];
        }
        double en = 0.0;
        for (int r = 0; r < kNumRegions; ++r)
        {
            regW[(size_t) r][(size_t) k] = b[(size_t) r] / sum;
            en += regW[(size_t) r][(size_t) k] * sm.en[(size_t) r];
        }
        enableW[(size_t) k] = en;

        // processed range with half-octave raised-cosine tapers at both ends
        const double wLo = raisedCos ((lf - (sm.lo - 0.5)) / 0.5);
        const double wHi = raisedCos (((sm.hi + 0.5) - lf) / 0.5);
        rangeW[(size_t) k] = wLo * wHi;
    }
}

//==============================================================================
void SpectralBalancer::processFrame (const BalanceSettings& s, int numChannels, bool useDet, int numDet) noexcept
{
    smoothSettings (s, ! sm.init);
    sm.init = true;

    const float powScale = 4.0f / ((float) fftSize * (float) fftSize); // sum of bins ~ mean square

    // forward transform of main channels
    for (int c = 0; c < numChannels; ++c)
    {
        auto* X = spec[(size_t) c].data();
        const auto* ring = inRing[(size_t) c].data();
        for (int n = 0; n < fftSize; ++n)
            X[n] = ring[(pos + n) & mask] * window[(size_t) n];
        std::fill (X + fftSize, X + 2 * fftSize, 0.0f);
        fft->performRealOnlyForwardTransform (X, true);
    }

    // detection spectra -> power
    auto powerOf = [&] (const float* X, float* P)
    {
        for (int b = 0; b < numBins; ++b)
            P[b] = (X[2 * b] * X[2 * b] + X[2 * b + 1] * X[2 * b + 1]) * powScale;
    };

    auto detPower = [&] (int ch, float* P)   // power of detection channel ch
    {
        if (! useDet)
        {
            powerOf (spec[(size_t) juce::jmin (ch, numChannels - 1)].data(), P);
            return;
        }
        const int d = juce::jmin (ch, numDet - 1);
        const auto* ring = detRing[(size_t) d].data();
        for (int n = 0; n < fftSize; ++n)
            work[(size_t) n] = ring[(pos + n) & mask] * window[(size_t) n];
        std::fill (work.begin() + fftSize, work.end(), 0.0f);
        fft->performRealOnlyForwardTransform (work.data(), true);
        powerOf (work.data(), P);
    };

    const bool linked = s.linked || numChannels == 1;
    if (! linked && lastLinked)
        an[1] = an[0];          // start independent mode from the linked state
    lastLinked = linked;

    const int numAnalyses = linked ? 1 : numChannels;
    for (int a = 0; a < numAnalyses; ++a)
    {
        if (linked)
        {
            const int nd = useDet ? numDet : numChannels;
            std::fill (power.begin(), power.end(), 0.0f);
            for (int ch = 0; ch < nd; ++ch)
            {
                detPower (ch, powerTmp.data());
                for (int b = 0; b < numBins; ++b)
                    power[(size_t) b] += powerTmp[(size_t) b] / (float) nd;
            }
        }
        else
        {
            detPower (a, power.data());
        }
        analyse (an[(size_t) a], power.data(), s);
    }

    bool anySolo = false;
    for (auto so : s.solo) anySolo = anySolo || so;
    if (anySolo)
        for (int r = 0; r < kNumRegions; ++r)
            for (int b = 0; b < numBins; ++b)
            {
                const float p = binBandPos[(size_t) b];
                const int k0 = (int) p;
                const int k1 = juce::jmin (k0 + 1, numBands - 1);
                const float fr = p - (float) k0;
                regBinW[(size_t) r][(size_t) b] = (float) (regW[(size_t) r][(size_t) k0] * (1.0f - fr) + regW[(size_t) r][(size_t) k1] * fr);
            }

    // apply, inverse, overlap-add
    for (int c = 0; c < numChannels; ++c)
    {
        const auto& A = an[(size_t) (linked ? 0 : c)];
        computeBandGainsToBins (A, binGain.data(), anySolo);
        if (anySolo)
            for (int b = 0; b < numBins; ++b)
            {
                float m = 0.0f;
                for (int r = 0; r < kNumRegions; ++r)
                    if (s.solo[(size_t) r]) m += regBinW[(size_t) r][(size_t) b];
                binGain[(size_t) b] *= m;
            }

        auto* X = spec[(size_t) c].data();
        for (int b = 0; b < numBins; ++b)
        {
            X[2 * b] *= binGain[(size_t) b];
            X[2 * b + 1] *= binGain[(size_t) b];
        }
        fft->performRealOnlyInverseTransform (X);   // JUCE scales by 1/N

        auto* ac = acc[(size_t) c].data();
        for (int n = 0; n < fftSize; ++n)           // sqrt-Hann^2 at 75 % overlap sums to 2
            ac[(pos + n) & mask] += X[n] * window[(size_t) n] * 0.5f;
    }

    // publish display data (analysis 0)
    const auto& A0 = an[0];
    for (int k = 0; k < numBands; ++k)
    {
        dispGain[(size_t) k].store ((float) (A0.g[(size_t) k] + A0.makeup * rangeW[(size_t) k] * enableW[(size_t) k]), std::memory_order_relaxed);
        dispLevel[(size_t) k].store ((float) toDb (A0.epow[(size_t) k]), std::memory_order_relaxed);
    }
    dispMakeup.store ((float) A0.makeup, std::memory_order_relaxed);
}

//==============================================================================
void SpectralBalancer::computeBandGainsToBins (const Analysis& a, float* bg, bool) const noexcept
{
    bool allZero = std::abs (a.makeup) < 1.0e-12;
    for (int k = 0; k < numBands && allZero; ++k)
        allZero = std::abs (a.g[(size_t) k]) < 1.0e-12;

    if (allZero)
    {
        std::fill (bg, bg + numBins, 1.0f);
        return;
    }
    for (int b = 0; b < numBins; ++b)
    {
        const float p = binBandPos[(size_t) b];
        const int k0 = (int) p;
        const int k1 = juce::jmin (k0 + 1, numBands - 1);
        const double fr = p - (double) k0;
        const double db = (a.g[(size_t) k0] + a.makeup * rangeW[(size_t) k0] * enableW[(size_t) k0]) * (1.0 - fr)
                        + (a.g[(size_t) k1] + a.makeup * rangeW[(size_t) k1] * enableW[(size_t) k1]) * fr;
        bg[b] = (float) std::pow (10.0, db / 20.0);
    }
}

double SpectralBalancer::getCorrectionAtHz (double hz) const noexcept
{
    if (numBands == 0) return 0.0;
    const double p = juce::jlimit (0.0, (double) (numBands - 1), kBandsPerOctave * std::log2 (std::max (1.0, hz) / kFirstBandHz));
    const int k0 = (int) p;
    const int k1 = juce::jmin (k0 + 1, numBands - 1);
    const double fr = p - k0;
    return dispGain[(size_t) k0].load() * (1.0 - fr) + dispGain[(size_t) k1].load() * fr;
}

//==============================================================================
double SpectralBalancer::weightedQuantile (const double* v, const double* w, int K, double q) noexcept
{
    int m = 0;
    double wTotal = 0.0;
    for (int k = 0; k < K; ++k)
        if (w[k] > 1.0e-3)
        {
            medianScratch[(size_t) m++] = { v[k], w[k] };
            wTotal += w[k];
        }
    if (m == 0) return 0.0;
    std::sort (medianScratch.begin(), medianScratch.begin() + m,
               [] (const auto& x, const auto& y) { return x.first < y.first; });
    double accW = 0.0;
    for (int i = 0; i < m; ++i)
    {
        accW += medianScratch[(size_t) i].second;
        if (accW >= q * wTotal) return medianScratch[(size_t) i].first;
    }
    return medianScratch[(size_t) (m - 1)].first;
}

//==============================================================================
void SpectralBalancer::analyse (Analysis& a, const float* P, const BalanceSettings& s) noexcept
{
    const double framesPerSec = sr / hop;
    auto coef = [framesPerSec] (double tauSec) { return std::exp (-1.0 / (tauSec * framesPerSec)); };
    const int K = numBands;

    // ---- 1. band powers (constant-Q equivalent), fast detector smoothing
    double totalPow = 0.0;
    for (int b = 1; b < numBins; ++b) totalPow += P[b];
    const double rmsDb = toDb (totalPow);
    const double cDet = coef (0.008);

    for (int k = 0; k < K; ++k)
    {
        double e = 0.0;
        const int st = bandStart[(size_t) k], n = bandCount[(size_t) k];
        for (int i = 0; i < n; ++i)
            e += wVal[(size_t) (st + i)] * P[wIdx[(size_t) (st + i)]];
        e *= nominalBins[(size_t) k];
        a.epow[(size_t) k] = e + (a.epow[(size_t) k] - e) * cDet;
        tmpL[(size_t) k] = toDb (a.epow[(size_t) k]);
    }

    // ---- 2. spectral envelope: smooth across frequency (1/3 octave gaussian)
    for (int k = 0; k < K; ++k)
    {
        double sum = 0.0, wsum = 0.0;
        for (int i = -kKernelRadius; i <= kKernelRadius; ++i)
        {
            const int j = k + i;
            if (j < 0 || j >= K) continue;
            const double w = smoothKernel[(size_t) (i + kKernelRadius)];
            sum += w * tmpL[(size_t) j];
            wsum += w;
        }
        tmpA[(size_t) k] = sum / wsum;      // S_k (absolute)
    }

    // ---- 3. global confidence (absolute gate + relative to the source's own loudness)
    if (rmsDb > -70.0)
        a.longDb = (a.longDb < -100.0) ? rmsDb : rmsDb + (a.longDb - rmsDb) * coef (3.0);
    const double cGlob = smoothstep (rmsDb, -66.0, -54.0) * smoothstep (rmsDb - a.longDb, -30.0, -18.0);

    if (! a.init)
    {
        if (cGlob <= 0.5)
        {
            for (int k = 0; k < K; ++k) a.g[(size_t) k] = 0.0;
            a.makeup = 0.0;
            return;
        }
        for (int k = 0; k < K; ++k)
        {
            a.ref[(size_t) k] = tmpL[(size_t) k];
            a.sqRef[(size_t) k] = tmpA[(size_t) k];
            a.prof[(size_t) k] = tmpA[(size_t) k];
        }
        a.init = true;
    }

    // ---- 4. level normalisation, robust to events that touch a minority of bands (a kick):
    //         level = median(long-term profile) + median(per-band deviation from that profile)
    //         Bands that are currently empty do not vote, and bands that fluctuate a lot
    //         (the low end of a kick, intermittent notes) vote much less than steady ones.
    for (int k = 0; k < K; ++k)
    {
        tmpB[(size_t) k] = tmpA[(size_t) k] - a.prof[(size_t) k];
        const double stability = 1.0 / (1.0 + a.var[(size_t) k] / 36.0);
        tmpStab[(size_t) k] = stability;
        tmpC[(size_t) k] = rangeW[(size_t) k] * stability * (0.02 + smoothstep (tmpB[(size_t) k], -18.0, -6.0));
    }
    const double profMedian = weightedQuantile (a.prof.data(), rangeW.data(), K, 0.5);
    const double shiftRaw = weightedQuantile (tmpB.data(), tmpC.data(), K, 0.5);
    if (a.ageFrames == 0) a.shift = shiftRaw;
    a.shift = shiftRaw + (a.shift - shiftRaw) * coef (0.03);
    const double shift = a.shift;
    for (int k = 0; k < K; ++k)
    {
        tmpP[(size_t) k] = a.prof[(size_t) k] - profMedian;         // A_k : average shape
        tmpB[(size_t) k] = tmpA[(size_t) k] - profMedian - shift;   // S'_k: current shape, level independent
    }

    // ---- 5. long-term memories: band reference level and absolute average envelope
    ++a.ageFrames;
    const double warm = juce::jlimit (0.0, 1.0, (double) a.ageFrames / (3.0 * framesPerSec));
    const double cRef = coef (3.0);
    const double cSqUp = coef (0.5);
    const double cVar = coef (2.0);
    const double cProf = coef (0.5 + 3.5 * warm);   // converges fast at start, 4 s afterwards
    for (int k = 0; k < K; ++k)
    {
        const double cAbs = smoothstep (tmpL[(size_t) k], -100.0, -84.0);
        a.ref[(size_t) k] += (tmpL[(size_t) k] - a.ref[(size_t) k]) * (1.0 - cRef) * cGlob;
        // Squash reference: the typical level of the band while it is playing. Frames far below it
        // (pauses between phrases, decays) barely pull it down, like LUFS gating, so the threshold
        // sits at "usual level + 3 dB + Cal" instead of being dragged down by the gaps.
        // It follows the 1/3-octave envelope (tmpA), not the raw 1/6-octave band, so a harmonic
        // moving in and out of a narrow band with the pitch is not mistaken for a swell.
        // Rises in 0.5 s, falls in 3 s: it settles around the upper part of the band's level
        // distribution, so Squash works on the loudest ~quarter of a phrase (loaded syllables,
        // accents, dominant notes) and not on every syllable.
        {
            double& sr_ = a.sqRef[(size_t) k];
            const double lv = tmpA[(size_t) k];
            if (lv > sr_) sr_ += (lv - sr_) * (1.0 - cSqUp) * cGlob;
            else          sr_ += (lv - sr_) * (1.0 - cRef) * cGlob * (0.03 + 0.97 * smoothstep (lv - sr_, -20.0, -8.0));
        }
        a.prof[(size_t) k] += (tmpA[(size_t) k] - a.prof[(size_t) k]) * (1.0 - cProf) * cGlob * cAbs;
        const double dv = tmpA[(size_t) k] - a.prof[(size_t) k];
        a.var[(size_t) k] += (dv * dv - a.var[(size_t) k]) * (1.0 - cVar) * cGlob;
    }

    // ---- 6. broad trend: weighted quadratic fit of the profile over log-frequency
    double S[5] = {}, T[3] = {};
    for (int k = 0; k < K; ++k)
    {
        const double w = rangeW[(size_t) k] * smoothstep (tmpP[(size_t) k], -30.0, -18.0);
        if (w <= 0.0) continue;
        const double x = std::log2 (bandHz[(size_t) k] / 1000.0);
        double xp = 1.0;
        for (int p = 0; p < 5; ++p) { S[p] += w * xp; if (p < 3) T[p] += w * xp * tmpP[(size_t) k]; xp *= x; }
    }
    double c0 = 0.0, c1 = 0.0, c2 = 0.0;
    {
        // solve [S0 S1 S2; S1 S2 S3; S2 S3 S4] c = T  (Cramer), fall back to line / mean
        auto det3 = [] (double a1, double b1, double c1_, double a2, double b2, double c2_, double a3, double b3, double c3)
        { return a1 * (b2 * c3 - c2_ * b3) - b1 * (a2 * c3 - c2_ * a3) + c1_ * (a2 * b3 - b2 * a3); };
        const double D = det3 (S[0], S[1], S[2], S[1], S[2], S[3], S[2], S[3], S[4]);
        if (S[0] > 1.0e-6 && std::abs (D) > 1.0e-9 * std::max (1.0, S[0] * S[2] * S[4]))
        {
            c0 = det3 (T[0], S[1], S[2], T[1], S[2], S[3], T[2], S[3], S[4]) / D;
            c1 = det3 (S[0], T[0], S[2], S[1], T[1], S[3], S[2], T[2], S[4]) / D;
            c2 = det3 (S[0], S[1], T[0], S[1], S[2], T[1], S[2], S[3], T[2]) / D;
        }
        else if (S[0] > 1.0e-6)
        {
            const double d2 = S[0] * S[2] - S[1] * S[1];
            if (std::abs (d2) > 1.0e-9) { c1 = (S[0] * T[1] - S[1] * T[0]) / d2; c0 = (T[0] - c1 * S[1]) / S[0]; }
            else c0 = T[0] / S[0];
        }
    }

    // ---- 7. correction law
    const double amt = sm.amount;
    const double sq = sm.squash * tuning::squashMaxRatio;
    // deviation from the reference, made zero-median over the confident part of the range:
    // the adaptive part only reshapes the spectrum, it never acts as a broadband gain
    for (int k = 0; k < K; ++k)
    {
        const double x = std::log2 (bandHz[(size_t) k] / 1000.0);
        const double trend = c0 + c1 * x + c2 * x * x;
        const double ref = tuning::profileWeight * tmpP[(size_t) k] + (1.0 - tuning::profileWeight) * trend;
        tmpC[(size_t) k] = ref - tmpB[(size_t) k];                     // + => region is lacking
        const double cB = smoothstep (tmpL[(size_t) k], -100.0, -84.0) * smoothstep (tmpL[(size_t) k] - a.ref[(size_t) k], -24.0, -12.0);
        tmpConf[(size_t) k] = rangeW[(size_t) k] * tmpStab[(size_t) k] * (0.02 + cB);
    }
    const double dBias = weightedQuantile (tmpC.data(), tmpConf.data(), K, 0.5);

    for (int k = 0; k < K; ++k)
    {
        const double d = tmpC[(size_t) k] - dBias;

        const double dz = (d >= 0.0 ? 1.0 : -1.0) * softKnee (std::abs (d) - tuning::deadbandDb, 1.0);
        const double adapt = dz >= 0.0 ? tuning::boostRatio * dz : tuning::cutRatio * dz;

        double pref = 0.0;
        for (int r = 0; r < kNumRegions; ++r)
            pref += regW[(size_t) r][(size_t) k] * sm.pref[(size_t) r];
        pref *= mapping::prefDbPerUnit;

        double g = amt * (adapt + pref);

        // squash: per-band downward control above (reference + headroom + cal)
        if (sq > 0.0)
        {
            const double e = tmpA[(size_t) k] - (a.sqRef[(size_t) k] + tuning::squashHeadroomDb + sm.cal);
            g -= sq * softKnee (e, tuning::squashKneeDb);
        }

        // confidence
        const double cAbs = smoothstep (tmpL[(size_t) k], -100.0, -84.0);
        const double cRel = smoothstep (tmpL[(size_t) k] - a.ref[(size_t) k], -24.0, -12.0);
        const double c = cAbs * cRel * cGlob;
        const double relevance = smoothstep (tmpP[(size_t) k], -30.0, -18.0);

        if (g > 0.0) g = tuning::boostCeilDb * std::tanh (g / tuning::boostCeilDb) * relevance;
        else         g = tuning::cutCeilDb * std::tanh (g / tuning::cutCeilDb);

        tmpC[(size_t) k] = c * g;      // low confidence => correction released towards 0
        tmpConf[(size_t) k] = c;
    }

    // ---- 8. continuity in frequency (at least 1/3 octave and >= 2 FFT bins, which keeps
    //         the equivalent filters short enough to avoid time-aliasing), range + enables
    for (int k = 0; k < K; ++k)
    {
        double sum = 0.0;
        const int st = gKernStart[(size_t) k], n = gKernCount[(size_t) k], first = gKernFirst[(size_t) k];
        for (int i = 0; i < n; ++i)
            sum += gKernW[(size_t) (st + i)] * tmpC[(size_t) (first + i)];
        tmpA[(size_t) k] = sum * rangeW[(size_t) k] * enableW[(size_t) k];
    }

    // ---- 9. attack / release
    const double cA = coef (mapping::attackMs (s.attack) / 1000.0);
    const double relMs = mapping::releaseMs (s.release);
    const double cR = coef (relMs / 1000.0);
    const double cGate = coef (std::min (relMs, 60.0) / 1000.0);   // faster return when the source stops
    for (int k = 0; k < K; ++k)
    {
        double& cur = a.g[(size_t) k];
        const double tgt = tmpA[(size_t) k];
        // Attack = reacting to a deviation, Release = returning to neutral. A boost that must turn
        // into a cut (consonant onset, then a loud vowel) is a new deviation: it uses Attack, so a
        // lingering boost can never ride on top of a loud event. A cut turning into a boost keeps
        // the gentler Release path.
        const bool growing = (tgt * cur >= 0.0 && std::abs (tgt) > std::abs (cur)) || (cur > 0.0 && tgt < 0.0);
        const double conf = tmpConf[(size_t) k];
        const double cf = growing ? cA : (conf * cR + (1.0 - conf) * cGate);
        cur = tgt + (cur - tgt) * cf;
        if (std::abs (cur) < 1.0e-9) cur = 0.0;
    }

    // ---- 10. loudness makeup: energy-weighted (LUFS-like) ratio of K-weighted input / output
    //          power over ~2 s, applied only while the source is playing (never lifts the gaps)
    double kin = 0.0, kout = 0.0;
    bool any = false;
    for (int k = 0; k < K; ++k)
    {
        any = any || a.g[(size_t) k] != 0.0;
        // The makeup is measured and applied where correction is allowed (range x enabled regions):
        // the corrected part keeps its loudness, a disabled region is left exactly as it is.
        const double w = a.epow[(size_t) k] * rangeW[(size_t) k] * enableW[(size_t) k] * kWeight[(size_t) k];
        kin += w;
        kout += w * (a.g[(size_t) k] == 0.0 ? 1.0 : std::pow (10.0, a.g[(size_t) k] / 10.0));
    }
    // per-frame ratio averaged in dB over ~2 s, gated relative to the source loudness
    // (like LUFS gating): a single loud hit cannot make the makeup pump
    const double frameLoud = toDb (kin);
    if (a.kin == 0.0) a.kin = frameLoud;                           // a.kin holds the long-term loudness (dB)
    a.kin = frameLoud + (a.kin - frameLoud) * coef (3.0);
    const double gateW = smoothstep (frameLoud - a.kin, -20.0, -10.0) * cGlob;
    const double mkFrame = (kin > 0.0 && kout > 0.0) ? 10.0 * std::log10 (kin / kout) : 0.0;
    a.kout += (mkFrame - a.kout) * (1.0 - coef (2.0)) * gateW;     // a.kout holds the averaged makeup (dB)
    if (! any) a.kout *= coef (0.3);
    const double mkLong = juce::jlimit (-tuning::makeupLimitDb, tuning::makeupLimitDb, a.kout);
    // the makeup comes in no faster than the correction it compensates: after a gap the
    // correction ramps in with the Attack time, so does the makeup (no overshoot on the onset)
    a.gate = cGlob + (a.gate - cGlob) * (cGlob > a.gate ? std::max (coef (0.02), cA) : coef (0.06));
    a.makeup = mkLong * a.gate;
    if (std::abs (a.makeup) < 1.0e-9) a.makeup = 0.0;
}

} // namespace swell
