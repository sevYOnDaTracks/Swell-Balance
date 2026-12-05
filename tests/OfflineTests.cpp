// Swell Balance — offline render tests of the DSP engine.
// Usage: SwellBalanceTests <music.wav> <outputDir>
#include "dsp/BalanceEngine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include <functional>
#include <random>

using namespace swell;

namespace
{
int failures = 0;
juce::File outDir;
juce::String report;

void log (const juce::String& s)
{
    std::printf ("%s\n", s.toRawUTF8());
    report << s << "\n";
}

void check (bool ok, const juce::String& what)
{
    log ((ok ? "  [PASS] " : "  [FAIL] ") + what);
    if (! ok) ++failures;
}

double db (double x) { return 20.0 * std::log10 (std::abs (x) + 1.0e-30); }

using Buffer = juce::AudioBuffer<float>;

struct RenderOpts
{
    double sr = 48000.0;
    int block = 256;
    bool randomBlocks = false;
    EngineParams p;
    const Buffer* sc = nullptr;
    std::function<void (int64_t, EngineParams&)> automation;     // called before each block
    std::function<void (double, const BalanceEngine&)> probe;     // called after each block
};

Buffer render (const Buffer& in, RenderOpts o, BalanceEngine* engOut = nullptr)
{
    BalanceEngine eng;
    eng.prepare (o.sr, 2048, in.getNumChannels());
    eng.setQualityImmediate (o.p.quality);
    eng.reset();
    Buffer out (in);
    std::mt19937 rng (1234);
    int64_t posn = 0;
    const int n = in.getNumSamples();
    while (posn < n)
    {
        int bs = o.randomBlocks ? (int) (rng() % 1024) + 1 : o.block;
        bs = (int) std::min<int64_t> (bs, n - posn);
        if (o.automation) o.automation (posn, o.p);
        std::array<float*, 2> io {};
        std::array<const float*, 2> sc {};
        for (int c = 0; c < out.getNumChannels(); ++c) io[(size_t) c] = out.getWritePointer (c, (int) posn);
        int nsc = 0;
        if (o.sc != nullptr)
        {
            nsc = o.sc->getNumChannels();
            for (int c = 0; c < nsc; ++c) sc[(size_t) c] = o.sc->getReadPointer (c, (int) posn);
        }
        eng.process (io.data(), out.getNumChannels(), nsc ? sc.data() : nullptr, nsc, bs, o.p);
        posn += bs;
        if (o.probe) o.probe ((double) posn / o.sr, eng);
    }
    if (engOut != nullptr) { /* not copyable; caller uses probe */ }
    return out;
}

int latencyFor (int quality, double sr) { return 1 << BalanceEngine::fftOrderFor (quality, sr); }

void writeWav (const Buffer& b, double sr, const juce::String& name)
{
    auto f = outDir.getChildFile (name);
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (auto* w = wav.createWriterFor (os.get(), sr, (unsigned) b.getNumChannels(), 24, {}, 0))
    {
        os.release();
        std::unique_ptr<juce::AudioFormatWriter> writer (w);
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

// residual between output (delayed by latency) and reference input
struct Residual { double peakDb, rmsDb; };
Residual residual (const Buffer& out, const Buffer& ref, int latency, int skipStart = 0)
{
    double peak = 0.0, sum = 0.0;
    int64_t cnt = 0;
    for (int c = 0; c < out.getNumChannels(); ++c)
        for (int i = skipStart; i + latency < out.getNumSamples(); ++i)
        {
            const double r = (double) out.getSample (c, i + latency) - (double) ref.getSample (c, i);
            peak = std::max (peak, std::abs (r));
            sum += r * r;
            ++cnt;
        }
    return { db (peak), 10.0 * std::log10 (sum / std::max<int64_t> (1, cnt) + 1.0e-30) };
}

bool allFinite (const Buffer& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

// pink noise (Paul Kellet filter), unit-ish RMS scaled to rmsDb
Buffer pinkNoise (double sr, double seconds, int channels, double rmsDb, unsigned seed = 7)
{
    const int n = (int) (sr * seconds);
    Buffer b (channels, n);
    std::mt19937 rng (seed);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    for (int c = 0; c < channels; ++c)
    {
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
        for (int i = 0; i < n; ++i)
        {
            const double w = nd (rng);
            b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759;
            b2 = 0.96900 * b2 + w * 0.1538520; b3 = 0.86650 * b3 + w * 0.3104856;
            b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
            b.setSample (c, i, (float) (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362));
            b6 = w * 0.115926;
        }
    }
    double sum = 0;
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i) sum += b.getSample (c, i) * b.getSample (c, i);
    const double rms = std::sqrt (sum / ((double) n * channels));
    b.applyGain ((float) (std::pow (10.0, rmsDb / 20.0) / rms));
    return b;
}

// peaking EQ (RBJ) applied with a time-varying mix: y = x + amt(t) * (peak(x) - x)
void applyBump (Buffer& b, double sr, double hz, double gainDb, double q, std::function<double (double)> amt)
{
    const double A = std::pow (10.0, gainDb / 40.0), w0 = 2 * juce::MathConstants<double>::pi * hz / sr;
    const double alpha = std::sin (w0) / (2 * q), cw = std::cos (w0);
    const double a0 = 1 + alpha / A;
    const double b0 = (1 + alpha * A) / a0, b1 = -2 * cw / a0, b2 = (1 - alpha * A) / a0;
    const double a1 = -2 * cw / a0, a2 = (1 - alpha / A) / a0;
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double x = b.getSample (c, i);
            const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            const double m = amt ((double) i / sr);
            b.setSample (c, i, (float) (x + m * (y - x)));
        }
    }
}

Buffer loadWav (const juce::File& f, double& srOut)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return {};
    Buffer b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    srOut = r->sampleRate;
    return b;
}

double bandRms (const Buffer& b, int c, int start, int len)
{
    double s = 0;
    start = juce::jlimit (0, b.getNumSamples(), start);
    len = juce::jlimit (0, b.getNumSamples() - start, len);
    for (int i = start; i < start + len; ++i) s += b.getSample (c, i) * b.getSample (c, i);
    return 10.0 * std::log10 (s / std::max (1, len) + 1.0e-30);
}

// ungated BS.1770-style loudness (K-weighting via RBJ shelf + high-pass), LUFS-like
double kLoudness (const Buffer& b, double sr, int start, int len)
{
    auto biquad = [] (std::vector<double>& v, double b0, double b1, double b2, double a1, double a2)
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto& x : v) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; x = y; }
    };
    const double pi = juce::MathConstants<double>::pi;
    double total = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        std::vector<double> v ((size_t) len);
        for (int i = 0; i < len; ++i) v[(size_t) i] = b.getSample (c, start + i);
        { // high shelf +4 dB @ 1681 Hz
            const double A = std::pow (10.0, 4.0 / 40.0), w0 = 2 * pi * 1681.0 / sr, al = std::sin (w0) / (2 * 0.7071), cw = std::cos (w0);
            const double a0 = (A + 1) - (A - 1) * cw + 2 * std::sqrt (A) * al;
            biquad (v, A * ((A + 1) + (A - 1) * cw + 2 * std::sqrt (A) * al) / a0, -2 * A * ((A - 1) + (A + 1) * cw) / a0,
                    A * ((A + 1) + (A - 1) * cw - 2 * std::sqrt (A) * al) / a0, 2 * ((A - 1) - (A + 1) * cw) / a0,
                    ((A + 1) - (A - 1) * cw - 2 * std::sqrt (A) * al) / a0);
        }
        { // high-pass 38 Hz, Q 0.5
            const double w0 = 2 * pi * 38.0 / sr, al = std::sin (w0) / (2 * 0.5), cw = std::cos (w0), a0 = 1 + al;
            biquad (v, (1 + cw) / 2 / a0, -(1 + cw) / a0, (1 + cw) / 2 / a0, -2 * cw / a0, (1 - al) / a0);
        }
        double ms = 0; for (auto x : v) ms += x * x;
        total += ms / len;
    }
    return -0.691 + 10.0 * std::log10 (total + 1.0e-30);
}

double avgCorrection (const BalanceEngine& e, double lo, double hi, bool includeMakeup = true)
{
    const auto& sb = e.getActiveBalancer();
    double s = 0; int n = 0;
    for (int k = 0; k < sb.getNumBands(); ++k)
        if (sb.getBandFrequency (k) >= lo && sb.getBandFrequency (k) <= hi)
        {
            s += sb.getDisplayGainDb (k) - (includeMakeup ? 0.0 : sb.getDisplayMakeupDb());
            ++n;
        }
    return n ? s / n : 0.0;
}

//==============================================================================
void testLatencyAndTransparency (const Buffer& music, double musicSr)
{
    log ("\n== 1. Latency and transparency ==");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int q = 0; q < 3; ++q)
        {
            Buffer imp (2, (int) sr * 2);
            imp.clear();
            imp.setSample (0, 1000, 1.0f); imp.setSample (1, 1000, 1.0f);
            RenderOpts o; o.sr = sr; o.p.quality = q; o.p.amount = 0.0f;
            auto out = render (imp, o);
            int peakIdx = 0; float pk = 0;
            for (int i = 0; i < out.getNumSamples(); ++i)
                if (std::abs (out.getSample (0, i)) > pk) { pk = std::abs (out.getSample (0, i)); peakIdx = i; }
            const int lat = latencyFor (q, sr);
            const auto r = residual (out, imp, lat);
            check (peakIdx - 1000 == lat && r.peakDb < -100.0,
                   juce::String::formatted ("impulse sr=%.0f q=%d: measured latency %d (declared %d), null residual peak %.1f dBFS",
                                            sr, q, peakIdx - 1000, lat, r.peakDb));
        }

    {
        RenderOpts o; o.sr = musicSr; o.p.amount = 0.0f; o.p.squash = 0.0f;
        auto out = render (music, o);
        const auto r = residual (out, music, latencyFor (1, musicSr));
        check (r.peakDb < -100.0, juce::String::formatted ("music, Amount 0: residual peak %.1f dBFS, rms %.1f dBFS", r.peakDb, r.rmsDb));
    }
    {
        RenderOpts o; o.sr = musicSr; o.p.amount = 10.0f; o.p.squash = 6.0f; o.p.pref = { 5, -3, 2, 6 }; o.p.mix = 0.0f;
        auto out = render (music, o);
        const auto r = residual (out, music, latencyFor (1, musicSr));
        check (r.peakDb < -140.0, juce::String::formatted ("music, Amount 10 + Squash + prefs, Mix 0 %%: residual peak %.1f dBFS", r.peakDb));
    }
    {
        RenderOpts o; o.sr = musicSr; o.p.amount = 10.0f; o.p.bypass = true;
        auto out = render (music, o);
        const auto r = residual (out, music, latencyFor (1, musicSr), 4096);
        check (r.peakDb < -140.0, juce::String::formatted ("bypass keeps latency-aligned dry: residual peak %.1f dBFS", r.peakDb));
    }
}

//==============================================================================
void testAdaptive()
{
    log ("\n== 2. Adaptive: temporary +8 dB bump at 300 Hz (4 s -> 7 s) on steady pink noise ==");
    const double sr = 48000.0;
    auto x = pinkNoise (sr, 13.0, 2, -20.0);
    auto ramp = [] (double t, double a, double b) { return juce::jlimit (0.0, 1.0, (t - a) / (b - a)); };
    applyBump (x, sr, 300.0, 8.0, 1.0, [&] (double t) { return ramp (t, 4.0, 4.05) * (1.0 - ramp (t, 7.0, 7.05)); });

    juce::String csv ("time_s,corr_300Hz_dB,corr_1kHz_dB,corr_5kHz_dB\n");
    std::vector<std::pair<double, double>> trace;
    double nextT = 0.0;
    RenderOpts o; o.sr = sr; o.p.amount = 8.0f; o.p.attack = 5.0f; o.p.release = 3.0f;
    o.probe = [&] (double t, const BalanceEngine& e)
    {
        if (t < nextT) return;
        nextT += 0.05;
        const auto& sb = e.getActiveBalancer();
        const double c300 = sb.getCorrectionAtHz (300.0);
        trace.push_back ({ t, c300 });
        csv << juce::String (t, 3) << "," << juce::String (c300, 3) << "," << juce::String (sb.getCorrectionAtHz (1000.0), 3)
            << "," << juce::String (sb.getCorrectionAtHz (5000.0), 3) << "\n";
    };
    auto out = render (x, o);
    outDir.getChildFile ("adaptive_300Hz.csv").replaceWithText (csv);

    auto meanIn = [&] (double a, double b) { double s = 0; int n = 0; for (auto& p : trace) if (p.first >= a && p.first <= b) { s += p.second; ++n; } return n ? s / n : 0.0; };
    const double before = meanIn (2.5, 3.9), during = meanIn (4.3, 5.0), late = meanIn (6.5, 7.0), after = meanIn (11.5, 13.0);
    double tReact = -1;
    for (auto& p : trace) if (p.first > 4.0 && p.second < before - 0.63 * (before - during)) { tReact = p.first - 4.0; break; }
    double tBack = -1;
    for (auto& p : trace) if (p.first > 7.0 && p.second > after - 0.37 * (after - during)) { tBack = p.first - 7.0; break; }
    log (juce::String::formatted ("  correction @300 Hz: before %.2f dB | early bump %.2f dB | late bump %.2f dB | after %.2f dB",
                                  before, during, late, after));
    log (juce::String::formatted ("  reaction (63 %%) %.0f ms after onset, recovery (63 %%) %.0f ms after removal",
                                  tReact * 1000, tBack * 1000));
    check (during < before - 2.5, "correction follows the imbalance (cut >= 2.5 dB vs before)");
    check (std::abs (after - before) < 1.0, "correction returns to the pre-bump state (< 1 dB)");
    check (tReact > 0 && tReact < 0.3, "reaction within 300 ms");
    check (allFinite (out), "output finite");
    writeWav (x, sr, "adaptive_in.wav");
    writeWav (out, sr, "adaptive_out.wav");
}

//==============================================================================
void testSilence (const Buffer& music, double sr)
{
    log ("\n== 3. Silence / low noise between phrases (Amount 10, Highs +10) ==");
    // phrase 3 s | noise -70 dBFS 2.5 s | digital silence 1 s, repeated 3 times
    const int ph = (int) (3.0 * sr), nz = (int) (2.5 * sr), si = (int) (1.0 * sr);
    const int seg = ph + nz + si;
    Buffer x (2, seg * 3);
    x.clear();
    auto noise = pinkNoise (sr, 2.5, 2, -70.0, 99);
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 2; ++c)
        {
            x.copyFrom (c, r * seg, music, juce::jmin (c, music.getNumChannels() - 1), (int) (sr * (5 + r * 4)), ph);
            x.copyFrom (c, r * seg + ph, noise, c, 0, nz);
        }
    RenderOpts o; o.sr = sr; o.p.amount = 10.0f; o.p.pref = { 0, 0, 0, 10 };
    double nt = 0;
    if (std::getenv ("SWELL_DEBUG") != nullptr)
    {
        o.probe = [&] (double t, const BalanceEngine& e)
        {
            const double t0 = std::atof (std::getenv ("SWELL_DEBUG"));
            if (t < t0 || t < nt || t > t0 + 1.0) return; nt = t + 0.02;
            const auto& sb = e.getActiveBalancer();
            std::printf ("    t=%.1f c100=%.2f c1k=%.2f c8k=%.2f mk=%.2f lvl8k=%.1f\n", t, sb.getCorrectionAtHz (100), sb.getCorrectionAtHz (1000),
                         sb.getCorrectionAtHz (8000), sb.getDisplayMakeupDb(), sb.getDisplayLevelDb (52));
        };
    }
    auto out = render (x, o);
    const int L = latencyFor (1, sr);
    check (allFinite (out), "no NaN / Inf");

    // Gap windows: the first 20 ms after a hard phrase cut contain the zero-phase filter's
    // post-ringing of the phrase itself (forward-masked); they are reported separately.
    double worstFull = -100, worstSteady = -100, worstRing = -100;
    const int ring = (int) (0.02 * sr);
    for (int r = 0; r < 3; ++r)
    {
        const int s0 = r * seg + ph;
        const double inR = bandRms (x, 0, s0, ring), outR = bandRms (out, 0, s0 + L, ring);
        const double inFull = bandRms (x, 0, s0 + ring, nz - ring), outFull = bandRms (out, 0, s0 + L + ring, nz - ring);
        const int skip = (int) (0.5 * sr);
        const double inSt = bandRms (x, 0, s0 + skip, nz - skip), outSt = bandRms (out, 0, s0 + L + skip, nz - skip);
        worstFull = std::max (worstFull, outFull - inFull);
        worstSteady = std::max (worstSteady, outSt - inSt);
        worstRing = std::max (worstRing, outR - inR);
        log (juce::String::formatted ("  gap %d: noise %.1f dBFS | first 20 ms %+.1f dB | 20 ms-end %+.2f dB | after 0.5 s %+.2f dB",
                                      r + 1, inFull, outR - inR, outFull - inFull, outSt - inSt));
    }
    log (juce::String::formatted ("  post-ringing in the first 20 ms after a hard 45 dB phrase cut: up to %+.1f dB over the noise floor (masked by the phrase)", worstRing));
    check (worstFull < 1.0, juce::String::formatted ("noise not lifted from 20 ms after the phrase (worst %+.2f dB < 1 dB)", worstFull));
    check (worstSteady < 0.2, juce::String::formatted ("noise untouched once settled (worst %+.2f dB < 0.2 dB)", worstSteady));

    // output sample t depends on input in [t - 2L + 1, t - 1]: check the part of each silence not touched by a frame edge
    double maxSil = 0, maxPre = 0, phrasePeak = 0;
    for (int r = 0; r < 3; ++r)
    {
        for (int i = r * seg + ph + nz + 2 * L; i < (r + 1) * seg && i < out.getNumSamples(); ++i)
            maxSil = std::max (maxSil, (double) std::abs (out.getSample (0, i)));
        if (r > 0)   // pre-echo: aligned output 40 ms .. 5 ms before the next phrase onset (input is digital silence there)
            for (int i = r * seg + L - (int) (0.04 * sr); i < r * seg + L - (int) (0.005 * sr); ++i)
                maxPre = std::max (maxPre, (double) std::abs (out.getSample (0, i)));
        for (int i = r * seg; i < r * seg + ph; ++i) phrasePeak = std::max (phrasePeak, (double) std::abs (x.getSample (0, i)));
    }
    check (db (maxSil) < -120.0, juce::String::formatted ("digital silence stays silent (peak %.1f dBFS)", db (maxSil)));
    log (juce::String::formatted ("  pre-echo before phrase onsets: peak %.1f dBFS (%.1f dB below the phrase peak)", db (maxPre), db (phrasePeak) - db (maxPre)));
    check (db (phrasePeak) - db (maxPre) > 50.0, "pre-echo stays > 50 dB below the phrase peak");

    // click detector: largest jump in the (output - aligned input) difference signal, relative to signal slope
    double maxJumpOut = 0, maxJumpIn = 0;
    for (int i = L + 1; i < out.getNumSamples(); ++i)
    {
        maxJumpOut = std::max (maxJumpOut, (double) std::abs (out.getSample (0, i) - out.getSample (0, i - 1)));
        maxJumpIn = std::max (maxJumpIn, (double) std::abs (x.getSample (0, i - L) - x.getSample (0, i - L - 1)));
    }
    check (maxJumpOut < 2.0 * maxJumpIn, juce::String::formatted ("no clicks: max sample step out %.4f vs in %.4f", maxJumpOut, maxJumpIn));
    writeWav (x, sr, "silence_in.wav");
    writeWav (out, sr, "silence_out.wav");
}

//==============================================================================
void testLevelInvariance()
{
    log ("\n== 4. Level invariance: coloured noise, input level step +12 dB then -24 dB ==");
    const double sr = 48000.0;
    auto x = pinkNoise (sr, 18.0, 2, -32.0, 3);
    applyBump (x, sr, 400.0, 6.0, 0.8, [] (double) { return 1.0; });
    applyBump (x, sr, 6000.0, -6.0, 0.7, [] (double) { return 1.0; });
    for (int c = 0; c < 2; ++c)
    {
        x.applyGain (c, (int) (6 * sr), (int) (6 * sr), 4.0f);         // +12 dB
        x.applyGain (c, (int) (12 * sr), (int) (6 * sr), 0.25f);       // -12 dB vs start
    }
    std::array<std::vector<double>, 3> snap;
    std::array<double, 3> at { 5.8, 11.8, 17.8 };
    int si = 0;
    RenderOpts o; o.sr = sr; o.p.amount = 8.0f;
    std::vector<double> stepDev;  // max shape change during the 0.5 s after each step
    std::vector<double> lastShape;
    o.probe = [&] (double t, const BalanceEngine& e)
    {
        const auto& sb = e.getActiveBalancer();
        std::vector<double> v;
        for (int k = 0; k < sb.getNumBands(); ++k)
            if (sb.getBandFrequency (k) > 40 && sb.getBandFrequency (k) < 16000) v.push_back (sb.getDisplayGainDb (k));
        // average the curve over the 0.6 s before each snapshot time (noise estimates fluctuate)
        if (si < 3 && t >= at[(size_t) si] - 0.6)
        {
            auto& sn = snap[(size_t) si];
            if (sn.empty()) { sn.assign (v.size() + 1, 0.0); }
            for (size_t i = 0; i < v.size(); ++i) sn[i] += v[i];
            sn.back() += 1.0;
            if (t >= at[(size_t) si])
            {
                const double cnt = sn.back(); sn.pop_back();
                for (auto& q : sn) q /= cnt;
                ++si;
            }
        }
        if ((t > 5.8 && t < 6.5) || (t > 11.8 && t < 12.5))
        {
            if (! lastShape.empty())
            {
                double mx = 0; for (size_t i = 0; i < v.size(); ++i) mx = std::max (mx, std::abs (v[i] - lastShape[i]));
                stepDev.push_back (mx);
            }
        }
        lastShape = v;
    };
    auto out = render (x, o);
    auto maxDiff = [] (const std::vector<double>& a, const std::vector<double>& b)
    { double m = 0; for (size_t i = 0; i < a.size() && i < b.size(); ++i) m = std::max (m, std::abs (a[i] - b[i])); return m; };
    double peakCorr = 0; for (auto v : snap[0]) peakCorr = std::max (peakCorr, std::abs (v));
    const double d1 = maxDiff (snap[0], snap[1]), d2 = maxDiff (snap[0], snap[2]);
    double worstStep = 0; for (auto d : stepDev) worstStep = std::max (worstStep, d);
    log (juce::String::formatted ("  steady correction peak %.2f dB; curve change after +12 dB: %.2f dB, after -12 dB: %.2f dB; worst block-to-block change at steps %.2f dB",
                                  peakCorr, d1, d2, worstStep));
    check (peakCorr > 1.5, "the coloured source gets a real correction");
    check (d1 < 1.0 && d2 < 1.0, "same colour at -32, -20 and -44 dBFS input (< 1 dB curve difference)");
    check (worstStep < 1.0, "no abrupt colour change at the level steps (< 1 dB per block)");
    check (allFinite (out), "output finite");
}

//==============================================================================
void testSquashCal()
{
    log ("\n== 5. Squash calibration: steady pink noise, Amount 0, Squash 10 ==");
    const double sr = 48000.0;
    auto x = pinkNoise (sr, 8.0, 2, -20.0, 11);
    log ("  cal (dB) | expected static cut (dB) | measured cut 0.5-8 kHz (dB, before makeup)");
    bool ok = true;
    double prevCut = 1e9;
    for (float cal : { 6.0f, 0.0f, -3.0f, -6.0f, -9.0f, -12.0f })
    {
        RenderOpts o; o.sr = sr; o.p.amount = 0.0f; o.p.squash = 10.0f; o.p.squashCal = cal;
        double s = 0; int n = 0;
        o.probe = [&] (double t, const BalanceEngine& e) { if (t > 5.0) { s += avgCorrection (e, 500, 8000, false); ++n; } };
        render (x, o);
        const double meas = s / n;
        const double e = -tuning::squashHeadroomDb - cal;
        double kn = e <= -3 ? 0 : (e >= 3 ? e : (e + 3) * (e + 3) / 12.0);
        const double expected = -12.0 * std::tanh (tuning::squashMaxRatio * kn / 12.0);
        log (juce::String::formatted ("  %+6.1f | %6.2f | %6.2f", cal, expected, meas));
        ok = ok && std::abs (meas - expected) < 1.5;
        ok = ok && meas <= prevCut + 0.05;   // monotonic
        prevCut = meas;
    }
    check (ok, "squash cut follows (reference + 3 dB + cal) within 1.5 dB, monotonic in cal");
}

//==============================================================================
Buffer drumLoop (double sr, double seconds)
{
    const int n = (int) (sr * seconds);
    Buffer b (2, n);
    b.clear();
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> ud (-1.0f, 1.0f);
    const double beat = 0.5; // 120 BPM
    double hpState = 0, prevIn = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const double tb = std::fmod (t, beat), t8 = std::fmod (t, beat / 2), tbar = std::fmod (t, 4 * beat);
        double v = 0;
        // kick on beats 1 and 3
        const double tk = std::fmod (t, 2 * beat);
        const double f = 45.0 + 80.0 * std::exp (-tk * 30.0);
        static double ph = 0; ph += 2 * juce::MathConstants<double>::pi * f / sr;
        v += 0.8 * std::sin (ph) * std::exp (-tk * 9.0);
        // hats on the off-beats: high-passed noise
        const double w = ud (rng);
        hpState = 0.6 * (hpState + w - prevIn); prevIn = w;
        const double th = std::fmod (t, beat / 4);            // 16th-note hats + constant shaker bed
        v += 0.10 * hpState * std::exp (-th * 25.0) + 0.02 * hpState;
        juce::ignoreUnused (tb, t8);
        // snare on 2 and 4
        const double ts = std::fmod (tbar - beat + 4 * beat, 2 * beat);
        v += (0.25 * ud (rng) + 0.2 * std::sin (2 * juce::MathConstants<double>::pi * 190 * ts)) * std::exp (-ts * 18.0);
        b.setSample (0, i, (float) v);
        b.setSample (1, i, (float) v);
    }
    return b;
}

void testDrums()
{
    log ("\n== 6. Drum loop: the kick must not pull the top end down ==");
    const double sr = 48000.0;
    auto x = drumLoop (sr, 12.0);
    for (float sq : { 0.0f, 6.0f })
    {
        RenderOpts o; o.sr = sr; o.block = 64; o.p.amount = 7.0f; o.p.squash = sq;
        double sKick = 0, sGap = 0; int nK = 0, nG = 0;
        o.probe = [&] (double t, const BalanceEngine& e)
        {
            if (t < 4.0) return;
            const double L = latencyFor (1, sr) / sr;
            const double tb = std::fmod (t - L, 1.0);      // kick every 1 s (beats 1 and 3); state lags audio by ~L
            const double hf = avgCorrection (e, 3000, 12000);
            if (std::getenv ("SWELL_DEBUG_DRUMS") && sq == 0.0f && t > 6.0 && t < 7.05)
            {
                const auto& sb = e.getActiveBalancer();
                std::printf ("    t=%.3f tb=%.2f g60=%5.1f g150=%5.1f g1k=%5.1f g5k=%5.1f g10k=%5.1f mk=%5.2f L60=%5.1f L5k=%5.1f\n", t, tb,
                             sb.getCorrectionAtHz (60), sb.getCorrectionAtHz (150), sb.getCorrectionAtHz (1000), sb.getCorrectionAtHz (5000),
                             sb.getCorrectionAtHz (10000), sb.getDisplayMakeupDb(), sb.getDisplayLevelDb (12), sb.getDisplayLevelDb (48));
            }
            if (tb > 0.0 && tb < 0.06) { sKick += hf; ++nK; }
            else if (tb > 0.85 && tb < 0.98) { sGap += hf; ++nG; }
        };
        auto out = render (x, o);
        const double k = sKick / juce::jmax (1, nK), g = sGap / juce::jmax (1, nG);
        log (juce::String::formatted ("  Squash %.0f: correction 3-12 kHz on kick hits %.2f dB, between kicks %.2f dB, difference %.2f dB",
                                      sq, k, g, k - g));
        check (std::abs (k - g) < 1.0, juce::String::formatted ("top end stable under the kick, Squash %.0f (< 1 dB)", sq));
        check (allFinite (out), "output finite");
        if (sq == 0.0f) { writeWav (x, sr, "drums_in.wav"); writeWav (out, sr, "drums_out_amount7.wav"); }
    }
}

//==============================================================================
void testBuffersAndRates()
{
    log ("\n== 7. Sample rates and buffer sizes (bit-exact across block sizes, automation finite) ==");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        auto x = pinkNoise (sr, 4.0, 2, -18.0, 21);
        applyBump (x, sr, 250.0, 6.0, 1.0, [] (double t) { return std::fmod (t, 1.0) < 0.5 ? 1.0 : 0.0; });
        RenderOpts o; o.sr = sr; o.p.amount = 7.0f; o.p.squash = 4.0f; o.p.pref = { 3, 0, -2, 4 };
        o.block = 512;
        auto ref = render (x, o);
        double worst = 0;
        bool finite = allFinite (ref);
        for (int bs : { 1, 32, 64, 441, 1024, 2048, -1 })
        {
            RenderOpts ob = o;
            if (bs < 0) ob.randomBlocks = true; else ob.block = bs;
            auto y = render (x, ob);
            finite = finite && allFinite (y);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < y.getNumSamples(); ++i)
                    worst = std::max (worst, (double) std::abs (y.getSample (c, i) - ref.getSample (c, i)));
        }
        check (worst == 0.0 && finite, juce::String::formatted ("sr %.0f: blocks 1/32/64/441/512/1024/2048/random -> max difference %.3g", sr, worst));

        RenderOpts oa = o; oa.randomBlocks = true;
        oa.automation = [sr] (int64_t posn, EngineParams& p)
        {
            const double t = posn / sr;
            p.amount = (float) (5.0 + 5.0 * std::sin (t * 3.0));
            p.mix = (float) (0.5 + 0.5 * std::sin (t * 1.7));
            p.quality = t > 2.0 ? 2 : 1;           // quality switch mid-stream
        };
        auto ya = render (x, oa);
        check (allFinite (ya), juce::String::formatted ("sr %.0f: Amount/Mix automation + quality switch -> finite output", sr));
    }

    // mono
    auto m = pinkNoise (48000.0, 3.0, 1, -20.0, 4);
    RenderOpts om; om.p.amount = 0.0f;
    auto ym = render (m, om);
    const auto r = residual (ym, m, latencyFor (1, 48000.0));
    check (r.peakDb < -100.0, juce::String::formatted ("mono track, Amount 0: residual peak %.1f dBFS", r.peakDb));
    om.p.amount = 8.0f;
    check (allFinite (render (m, om)), "mono track, Amount 8: finite");
}

//==============================================================================
void testRoutingDeltaSidechainStereo (const Buffer& music, double sr)
{
    log ("\n== 8. Delta, detector listen, sidechain, linked stereo ==");
    const int L = latencyFor (1, sr);
    Buffer clip (2, (int) (sr * 8));
    for (int c = 0; c < 2; ++c) clip.copyFrom (c, 0, music, juce::jmin (c, music.getNumChannels() - 1), 0, clip.getNumSamples());

    RenderOpts o; o.sr = sr; o.p.amount = 8.0f; o.p.pref = { 2, 0, 3, 5 };
    auto wet = render (clip, o);
    o.p.listen = Listen::delta;
    auto delta = render (clip, o);
    double worst = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i + L < clip.getNumSamples(); ++i)
            worst = std::max (worst, (double) std::abs ((wet.getSample (c, i + L) - clip.getSample (c, i)) - delta.getSample (c, i + L)));
    check (worst < 1.0e-6, juce::String::formatted ("Delta = output - aligned input (max error %.2g)", worst));
    log (juce::String::formatted ("  delta level %.1f dBFS rms vs input %.1f dBFS rms", bandRms (delta, 0, L, clip.getNumSamples() - L), bandRms (clip, 0, 0, clip.getNumSamples())));
    writeWav (wet, sr, "music_amount8_prefs.wav");
    writeWav (delta, sr, "music_amount8_prefs_DELTA.wav");

    // sidechain: main = steady pink, key = pink with a 300 Hz bump -> main gets the cut, detector listen = aligned key
    auto mainSig = pinkNoise (sr, 8.0, 2, -20.0, 31);
    auto key = pinkNoise (sr, 8.0, 2, -20.0, 32);
    applyBump (key, sr, 300.0, 9.0, 1.0, [] (double t) { return t > 4.0 ? 1.0 : 0.0; });
    RenderOpts os; os.sr = sr; os.p.amount = 8.0f; os.p.sidechain = true; os.sc = &key;
    double before = 0, after = 0; int nb = 0, na = 0;
    os.probe = [&] (double t, const BalanceEngine& e)
    {
        const double c = e.getActiveBalancer().getCorrectionAtHz (300.0);
        if (t > 3.0 && t < 3.9) { before += c; ++nb; }
        if (t > 4.5 && t < 5.5) { after += c; ++na; }
    };
    render (mainSig, os);
    before /= nb; after /= na;
    log (juce::String::formatted ("  sidechain: correction @300 Hz on main %.2f dB before the key bump, %.2f dB during it", before, after));
    check (after < before - 2.0, "external key drives the detector");
    os.probe = nullptr;
    os.p.listen = Listen::detector;
    auto lis = render (mainSig, os);
    const auto rr = residual (lis, key, L);
    check (rr.peakDb < -140.0, juce::String::formatted ("detector listen = key signal aligned by latency (residual %.1f dBFS)", rr.peakDb));

    // linked stereo keeps a panned source's balance: L = v, R = 0.5 v  =>  out R = 0.5 out L
    Buffer pan (2, clip.getNumSamples());
    pan.copyFrom (0, 0, clip, 0, 0, clip.getNumSamples());
    pan.copyFrom (1, 0, clip, 0, 0, clip.getNumSamples());
    pan.applyGain (1, 0, pan.getNumSamples(), 0.5f);
    RenderOpts ol; ol.sr = sr; ol.p.amount = 9.0f; ol.p.linked = true;
    auto yl = render (pan, ol);
    double dev = 0;
    for (int i = 0; i < yl.getNumSamples(); ++i) dev = std::max (dev, (double) std::abs (yl.getSample (1, i) - 0.5f * yl.getSample (0, i)));
    check (dev < 1.0e-6, juce::String::formatted ("linked mode preserves stereo placement (max deviation %.2g)", dev));

    // region solo: soloing lows only leaves little high-frequency energy
    RenderOpts oso; oso.sr = sr; oso.p.amount = 5.0f; oso.p.solo = { true, false, false, false };
    auto ys = render (clip, oso);
    check (allFinite (ys), "region solo renders");
    writeWav (ys, sr, "music_solo_lows.wav");

    // range handles: limiting to 200 Hz - 4 kHz leaves the extremes untouched
    RenderOpts orh; orh.sr = sr; orh.p.amount = 10.0f; orh.p.pref = { 10, 0, 0, 10 }; orh.p.rangeLo = 200.0f; orh.p.rangeHi = 4000.0f;
    double outside = 0;
    orh.probe = [&] (double t, const BalanceEngine& e)
    {
        if (t < 2.0) return;
        const auto& sb = e.getActiveBalancer();
        outside = std::max ({ outside, std::abs (sb.getCorrectionAtHz (60.0)), std::abs (sb.getCorrectionAtHz (14000.0)) });
    };
    render (clip, orh);
    check (outside < 0.05, juce::String::formatted ("range handles 200 Hz-4 kHz: total correction (makeup included) at 60 Hz / 14 kHz <= %.3f dB", outside));
}

//==============================================================================
void testQualitySwitch (const Buffer& music, double sr)
{
    log ("\n== Quality switch (gapless)");
    const int n = juce::jmin (music.getNumSamples(), (int) (sr * 12.0));
    Buffer x (2, n);
    for (int c = 0; c < 2; ++c) x.copyFrom (c, 0, music, juce::jmin (c, music.getNumChannels() - 1), 0, n);
    auto qAt = [] (double t) { return t < 3.0 ? 1 : (t < 6.0 ? 2 : (t < 9.0 ? 0 : 1)); };

    auto rmsDb = [] (const Buffer& b, int start, int len)
    {
        double e = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = start; i < start + len; ++i) e += (double) b.getSample (c, i) * b.getSample (c, i);
        return 10.0 * std::log10 (e / (len * b.getNumChannels()) + 1e-20);
    };

    for (float amount : { 0.0f, 6.0f })
    {
        RenderOpts o; o.sr = sr; o.block = 256; o.p.amount = amount; o.p.squash = amount > 0 ? 3.0f : 0.0f;
        o.automation = [&] (int64_t posn, EngineParams& p) { p.quality = qAt ((double) posn / sr); };
        int finalQuality = -1;
        o.probe = [&] (double, const BalanceEngine& e) { finalQuality = e.getActiveQuality(); };
        auto y = render (x, o);
        RenderOpts oc = o; oc.automation = nullptr; oc.probe = nullptr; oc.p.quality = 1;
        const auto yc = render (x, oc);   // same settings, no switch: baseline for the lowest-window figure

        // gap = a 10 ms output window more than 20 dB below the quietest input window of the preceding 120 ms
        const int win = (int) (sr * 0.01), look = 12;
        int gaps = 0; double worst = 100.0, worstBase = 100.0;
        for (int w = look; (w + 1) * win <= n; ++w)
        {
            double inMin = 1000.0;
            for (int k = 0; k <= look; ++k) inMin = std::min (inMin, rmsDb (x, (w - k) * win, win));
            if (inMin < -45.0) continue;
            const double d = rmsDb (y, w * win, win) - inMin;
            worst = std::min (worst, d);
            worstBase = std::min (worstBase, rmsDb (yc, w * win, win) - inMin);
            if (d < -20.0) ++gaps;
        }
        check (gaps == 0 && worst > worstBase - 3.0,
               juce::String::formatted ("Amount %.0f, quality 1>2>0>1 at 3/6/9 s: no gap (%d windows; lowest output vs input %.1f dB, %.1f dB without switching)", amount, gaps, worst, worstBase));
        check (finalQuality == 1, "switch completes: active quality back to Normal");

        if (amount == 0.0f)
        {
            // after the last switch the output is the dry signal at the new latency again
            const int L = latencyFor (1, sr), from = (int) (sr * 10.0);
            double peak = 0;
            for (int c = 0; c < 2; ++c)
                for (int i = from; i < n; ++i) peak = std::max (peak, (double) std::abs (y.getSample (c, i) - x.getSample (c, i - L)));
            check (20.0 * std::log10 (peak + 1e-20) < -100.0, juce::String::formatted ("Amount 0: transparent and aligned after the switches (residual %.1f dBFS)", 20.0 * std::log10 (peak + 1e-20)));
        }
    }
}

void renderListeningFiles (const Buffer& music, double sr)
{
    log ("\n== Listening renders (equal-loudness comparison values) ==");
    double loudDiff = 0;
    struct V { const char* name; float amount; std::array<float, 4> pref; float squash; };
    for (auto v : { V { "music_amount5", 5, { 0, 0, 0, 0 }, 0 }, V { "music_amount10", 10, { 0, 0, 0, 0 }, 0 },
                    V { "music_body", 6, { 6, 3, 0, 0 }, 0 }, V { "music_presence", 6, { 0, 0, 6, 0 }, 0 },
                    V { "music_air", 6, { 0, 0, 0, 7 }, 0 }, V { "music_squash6", 5, { 0, 0, 0, 0 }, 6 } })
    {
        RenderOpts o; o.sr = sr; o.p.amount = v.amount; o.p.pref = v.pref; o.p.squash = v.squash;
        double smk = 0, sg = 0, sgk = 0; int nmk = 0;
        o.probe = [&] (double, const BalanceEngine& e)
        {
            const auto& sb = e.getActiveBalancer();
            smk += sb.getDisplayMakeupDb(); sg += avgCorrection (e, 200, 8000, false); sgk += avgCorrection (e, 200, 8000, true); ++nmk;
        };
        auto y = render (music, o);
        log (juce::String::formatted ("    mean makeup %.2f dB, mean correction 200-8k %.2f dB (with makeup %.2f)", smk / nmk, sg / nmk, sgk / nmk));
        const int L = latencyFor (1, sr);
        const int len = music.getNumSamples() - L;
        const double in = kLoudness (music, sr, 0, len), out = kLoudness (y, sr, L, len);
        log (juce::String::formatted ("  %-18s loudness in %.2f LUFS, out %.2f LUFS (diff %+.2f LU)", v.name, in, out, out - in));
        loudDiff = std::max (loudDiff, std::abs (out - in));
        writeWav (y, sr, juce::String (v.name) + ".wav");
    }
    writeWav (music, sr, "music_dry.wav");
    check (loudDiff < 1.0, juce::String::formatted ("auto makeup keeps loudness within 1 LU without squash on the vocal (worst %.2f LU, squash render included)", loudDiff));
}
} // namespace

int main (int argc, char** argv)
{
    const juce::File musicFile (argc > 1 ? juce::String (argv[1]) : juce::String());
    outDir = juce::File (argc > 2 ? juce::String (argv[2]) : juce::File::getCurrentWorkingDirectory().getChildFile ("test_output").getFullPathName());
    outDir.createDirectory();

    double msr = 48000.0;
    auto music = loadWav (musicFile, msr);
    if (music.getNumSamples() == 0)
    {
        std::printf ("cannot read music file %s\n", musicFile.getFullPathName().toRawUTF8());
        return 2;
    }
    if (music.getNumSamples() > (int) (msr * 20)) music.setSize (music.getNumChannels(), (int) (msr * 20), true);
    log ("Swell Balance offline tests — music: " + musicFile.getFileName() + juce::String::formatted (" (%.0f Hz, %d ch)", msr, music.getNumChannels()));

    testLatencyAndTransparency (music, msr);
    testAdaptive();
    testSilence (music, msr);
    testLevelInvariance();
    testSquashCal();
    testDrums();
    testBuffersAndRates();
    testRoutingDeltaSidechainStereo (music, msr);
    testQualitySwitch (music, msr);
    renderListeningFiles (music, msr);

    log ("\n== CPU (one instance, stereo, this machine) ==");
    for (int q = 0; q < 3; ++q)
    {
        RenderOpts o; o.sr = msr; o.block = 256; o.p.amount = 6.0f; o.p.quality = q; o.p.squash = 3.0f;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        render (music, o);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const double audioMs = 1000.0 * music.getNumSamples() / msr;
        log (juce::String::formatted ("  quality %d: %.0f ms to process %.0f ms of audio -> %.2f %% of one core", q, ms, audioMs, 100.0 * ms / audioMs));
    }

    log (juce::String::formatted ("\n%d failure(s)", failures));
    outDir.getChildFile ("report.txt").replaceWithText (report);
    return failures == 0 ? 0 : 1;
}
