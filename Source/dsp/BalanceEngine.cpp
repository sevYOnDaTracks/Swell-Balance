#include "BalanceEngine.h"

namespace swell
{
void BalanceEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    sr = sampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);
    prepChannels = juce::jlimit (1, kMaxChannels, numChannels);

    int maxLatency = 0;
    for (int q = 0; q < kNumQualities; ++q)
    {
        engines[(size_t) q].prepare (sr, fftOrderFor (q, sr), kMaxChannels);
        maxLatency = juce::jmax (maxLatency, engines[(size_t) q].getLatencySamples());
    }

    const int dlSize = juce::nextPowerOfTwo (maxLatency + maxBlock + 1);
    dlMask = dlSize - 1;
    for (int c = 0; c < kMaxChannels; ++c)
    {
        wet[(size_t) c].assign ((size_t) maxBlock, 0.0f);
        wetNext[(size_t) c].assign ((size_t) maxBlock, 0.0f);
        dryLine[(size_t) c].assign ((size_t) dlSize, 0.0f);
        detLine[(size_t) c].assign ((size_t) dlSize, 0.0f);
    }

    wetTrim.reset (sr, 0.02);
    mix.reset (sr, 0.02);
    outGain.reset (sr, 0.02);
    bypassMix.reset (sr, 0.02);
    reset();
}

void BalanceEngine::setQualityImmediate (int q) noexcept
{
    pendingQuality = juce::jlimit (0, kNumQualities - 1, q);
    activeQuality = pendingQuality;
    warmupLeft = xfadePos = 0;
}

int BalanceEngine::warmupLengthFor (int q) const noexcept
{
    // pipeline fill (latency) + two frames for the analysis and per-band envelopes to settle
    const auto& e = engines[(size_t) q];
    return e.getLatencySamples() + 2 * e.getFftSize();
}

void BalanceEngine::reset()
{
    for (auto& e : engines) e.reset();
    for (int c = 0; c < kMaxChannels; ++c)
    {
        std::fill (dryLine[(size_t) c].begin(), dryLine[(size_t) c].end(), 0.0f);
        std::fill (detLine[(size_t) c].begin(), detLine[(size_t) c].end(), 0.0f);
    }
    dlPos = 0;
    warmupLeft = xfadePos = 0;
    snapSmoothers = true;
    pendingQuality = activeQuality.load();
}

void BalanceEngine::process (float* const* io, int numChannels, const float* const* sc, int numSc,
                             int numSamples, const EngineParams& p) noexcept
{
    numChannels = juce::jlimit (1, prepChannels, numChannels);

    const int q = juce::jlimit (0, kNumQualities - 1, p.quality);
    if (q == activeQuality.load())
    {
        pendingQuality = q;                 // back to the current quality: cancel a switch in progress
        warmupLeft = xfadePos = 0;
    }
    else if (q != pendingQuality)
    {
        pendingQuality = q;                 // start (or restart) warming the requested engine
        engines[(size_t) q].reset();
        warmupLeft = warmupLengthFor (q);
        xfadePos = 0;
    }

    for (int off = 0; off < numSamples; off += maxBlock)
        processChunk (io, numChannels, sc, numSc, off, juce::jmin (maxBlock, numSamples - off), p);
}

void BalanceEngine::processChunk (float* const* io, int numChannels, const float* const* sc, int numSc,
                                  int offset, int n, const EngineParams& p) noexcept
{
    std::array<const float*, kMaxChannels> in {}, det {};
    std::array<float*, kMaxChannels> w {};
    for (int c = 0; c < numChannels; ++c)
    {
        in[(size_t) c] = io[c] + offset;
        w[(size_t) c] = wet[(size_t) c].data();
    }
    const bool useSc = p.sidechain && sc != nullptr && numSc > 0;
    const int nd = useSc ? juce::jmin (numSc, kMaxChannels) : 0;
    for (int d = 0; d < nd; ++d) det[(size_t) d] = sc[d] + offset;

    const int aq = activeQuality.load();
    const bool switching = pendingQuality != aq;
    std::array<float*, kMaxChannels> wn {};
    for (int c = 0; c < numChannels; ++c) wn[(size_t) c] = wetNext[(size_t) c].data();

    engines[(size_t) aq].process (in.data(), w.data(), numChannels, useSc ? det.data() : nullptr, nd, n, p);
    if (switching)
        engines[(size_t) pendingQuality].process (in.data(), wn.data(), numChannels, useSc ? det.data() : nullptr, nd, n, p);

    wetTrim.setTargetValue (juce::Decibels::decibelsToGain (p.wetTrimDb));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, p.mix));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (p.outputDb));
    bypassMix.setTargetValue (p.bypass ? 1.0f : 0.0f);
    if (snapSmoothers)   // after a reset the ramps start from the current settings (deterministic recall)
    {
        for (auto* sv : { &wetTrim, &mix, &outGain, &bypassMix })
            sv->setCurrentAndTargetValue (sv->getTargetValue());
        snapSmoothers = false;
    }

    const int latA = engines[(size_t) aq].getLatencySamples();
    const int latB = engines[(size_t) pendingQuality].getLatencySamples();
    bool switched = false;

    for (int i = 0; i < n; ++i)
    {
        const float wt = wetTrim.getNextValue();
        const float mx = mix.getNextValue();
        const float og = outGain.getNextValue();
        const float bp = bypassMix.getNextValue();

        // crossfade weight of the incoming engine (0 while it warms up)
        float gB = 0.0f;
        if (switching && ! switched)
        {
            if (warmupLeft > 0) --warmupLeft;
            else
            {
                const float t = (float) (xfadePos + 1) / (float) kXfadeLen;
                gB = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
                if (++xfadePos >= kXfadeLen) switched = true;
            }
        }

        for (int c = 0; c < numChannels; ++c)
        {
            const float x = in[(size_t) c][i];
            dryLine[(size_t) c][(size_t) dlPos] = x;
            detLine[(size_t) c][(size_t) dlPos] = useSc ? det[(size_t) juce::jmin (c, nd - 1)][i] : x;
        }

        auto compose = [&] (int c, float wetSample, int lat)
        {
            const int rd = (dlPos - lat) & dlMask;
            const float dry = dryLine[(size_t) c][(size_t) rd];
            const float mixed = dry + mx * (wetSample * wt - dry);
            float y = mixed;
            if (p.listen == Listen::delta)         y = mixed - dry;
            else if (p.listen == Listen::detector) y = detLine[(size_t) c][(size_t) rd];
            y *= og;
            return y + bp * (dry - y);       // bypass keeps the latency (aligned dry)
        };

        for (int c = 0; c < numChannels; ++c)
        {
            float y = compose (c, w[(size_t) c][i], latA);
            if (gB > 0.0f)
                y += gB * (compose (c, wn[(size_t) c][i], latB) - y);
            if (switched && i < n)   // crossfade complete within this chunk: the rest comes from the new engine
                y = compose (c, wn[(size_t) c][i], latB);
            io[c][offset + i] = y;
        }
        dlPos = (dlPos + 1) & dlMask;
    }

    if (switched)
    {
        activeQuality = pendingQuality;   // latency reported to the host follows
        warmupLeft = xfadePos = 0;
    }
}

} // namespace swell
