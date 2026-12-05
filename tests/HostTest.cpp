// Swell Balance — host-level session test on the BUILT binaries (VST3 and AU).
// Automates Amount and Mix, saves the state, reloads it in a fresh instance and
// checks recalled values, recalled sound, reported latency and finiteness at
// 44.1 / 48 / 96 kHz with several buffer sizes.
// Usage: SwellBalanceHostTest <music.wav> <report.txt>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <cstdio>

using namespace juce;

namespace
{
int failures = 0;
String report;
void log (const String& s) { std::printf ("%s\n", s.toRawUTF8()); report << s << "\n"; }
void check (bool ok, const String& s) { log ((ok ? "  [PASS] " : "  [FAIL] ") + s); if (! ok) ++failures; }

AudioProcessorParameter* findParam (AudioPluginInstance& p, const String& name)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (64) == name) return prm;
    return nullptr;
}

int expectedLatency (double sr)
{
    int extra = 0;
    for (double f = 48000.0 * 1.5; sr > f && extra < 3; f *= 2.0) ++extra;
    return 1 << (11 + extra);
}

AudioBuffer<float> renderWith (AudioPluginInstance& inst, const AudioBuffer<float>& in, double sr, int bs, bool automate)
{
    inst.setRateAndBufferSizeDetails (sr, bs);
    inst.prepareToPlay (sr, bs);
    const int nIn = inst.getTotalNumInputChannels(), nOut = inst.getTotalNumOutputChannels();
    AudioBuffer<float> out (2, in.getNumSamples());
    AudioBuffer<float> block (jmax (nIn, nOut), bs);
    MidiBuffer midi;
    auto* amount = findParam (inst, "Amount");
    auto* mix = findParam (inst, "Mix");
    for (int pos = 0; pos < in.getNumSamples(); pos += bs)
    {
        const int n = jmin (bs, in.getNumSamples() - pos);
        if (automate && amount != nullptr && mix != nullptr)
        {
            const double t = pos / sr;
            amount->setValueNotifyingHost ((float) (0.5 + 0.45 * std::sin (t * 2.1)));   // Amount 0.5 .. 9.5
            mix->setValueNotifyingHost ((float) (0.75 + 0.25 * std::sin (t * 1.3)));     // Mix 50 .. 100 %
        }
        AudioBuffer<float> b (block.getArrayOfWritePointers(), block.getNumChannels(), n);
        b.clear();
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, jmin (c, in.getNumChannels() - 1), pos, n);
        inst.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, n);
    }
    inst.releaseResources();
    return out;
}

bool finite (const AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

AudioBuffer<float> resampleTo (const AudioBuffer<float>& in, double fromSr, double toSr)
{
    if (fromSr == toSr) return in;
    const double ratio = fromSr / toSr;
    const int n = (int) (in.getNumSamples() / ratio);
    AudioBuffer<float> out (in.getNumChannels(), n);
    for (int c = 0; c < in.getNumChannels(); ++c)
    {
        LagrangeInterpolator li;
        li.process (ratio, in.getReadPointer (c), out.getWritePointer (c), n);
    }
    return out;
}
} // namespace

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    const File music (argc > 1 ? String (argv[1]) : String());
    const File reportFile (argc > 2 ? String (argv[2]) : String ("host_report.txt"));

    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (music));
    if (rd == nullptr) { std::printf ("cannot read %s\n", music.getFullPathName().toRawUTF8()); return 2; }
    const int len = (int) jmin<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 8));
    AudioBuffer<float> src ((int) rd->numChannels, len);
    rd->read (&src, 0, len, 0, true, true);
    const double srcSr = rd->sampleRate;

    AudioPluginFormatManager pfm;
    pfm.addFormat (new VST3PluginFormat());
    pfm.addFormat (new AudioUnitPluginFormat());

    struct Target { String format, path; };
    const String home = File::getSpecialLocation (File::userHomeDirectory).getFullPathName();
    const Target targets[] = {
        { "VST3", home + "/Library/Audio/Plug-Ins/VST3/Swell Balance.vst3" },
        { "AudioUnit", "AudioUnit:Effects/aufx,Sbln,Swel" },
    };

    for (auto& t : targets)
    {
        log ("\n== " + t.format + " ==");
        AudioPluginFormat* fmt = nullptr;
        for (auto* f : pfm.getFormats()) if (f->getName() == t.format) fmt = f;
        OwnedArray<PluginDescription> descs;
        KnownPluginList list;
        list.scanAndAddFile (t.path, true, descs, *fmt);
        if (descs.isEmpty()) { check (false, "plugin found at " + t.path); continue; }
        const auto& desc = *descs[0];
        log ("  " + desc.manufacturerName + " / " + desc.name + "  uid " + String::toHexString (desc.uniqueId) + "  " + desc.fileOrIdentifier);

        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            const auto in = resampleTo (src, srcSr, sr);
            for (int bs : { 64, 333, 1024 })
            {
                String err;
                auto a = pfm.createPluginInstance (desc, sr, bs, err);
                auto b = pfm.createPluginInstance (desc, sr, bs, err);
                if (a == nullptr || b == nullptr) { check (false, "instantiate: " + err); continue; }

                // non-default starting point
                findParam (*a, "Highs")->setValueNotifyingHost (0.65f);
                findParam (*a, "Squash")->setValueNotifyingHost (0.2f);
                findParam (*a, "Low Mids Freq")->setValueNotifyingHost (0.3f);
                findParam (*a, "Stereo Mode")->setValueNotifyingHost (1.0f);

                auto outA = renderWith (*a, in, sr, bs, true);
                const int latA = a->getLatencySamples();

                MemoryBlock state;
                a->getStateInformation (state);
                b->setStateInformation (state.getData(), (int) state.getSize());

                // recalled parameter values (tolerance = one step of the parameter's own resolution:
                // a VST3 host caches the raw automation value, the plugin stores it snapped to its step)
                float worstParam = 0.0f;
                String worstName;
                for (auto* pa : a->getParameters())
                    if (auto* pb = findParam (*b, pa->getName (64)))
                    {
                        const float d = std::abs (pa->getValue() - pb->getValue());
                        if (d > worstParam) { worstParam = d; worstName = pa->getName (64); }
                    }

                // recalled sound: re-render both from the recalled state with the same automation
                a->setStateInformation (state.getData(), (int) state.getSize());
                auto outA2 = renderWith (*a, in, sr, bs, true);
                auto outB = renderWith (*b, in, sr, bs, true);
                float worstDiff = 0.0f;
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < outB.getNumSamples(); ++i)
                        worstDiff = jmax (worstDiff, std::abs (outA2.getSample (c, i) - outB.getSample (c, i)));

                check (worstParam <= 1.0e-3f && worstDiff == 0.0f && latA == expectedLatency (sr) && finite (outA) && finite (outB),
                       String::formatted ("%s sr %.0f bs %4d: latency %d (expected %d), param recall max err %.2g%s, recalled sound max diff %.2g, finite",
                                          t.format.toRawUTF8(), sr, bs, latA, expectedLatency (sr), worstParam,
                                          worstName.isNotEmpty() ? (" (" + worstName + ")").toRawUTF8() : "", worstDiff));
            }
        }

        // state blob content
        String err;
        if (auto inst = pfm.createPluginInstance (desc, 48000.0, 512, err))
        {
            MemoryBlock st;
            inst->getStateInformation (st);
            log (String::formatted ("  state blob: %d bytes, %d parameters exposed to automation", (int) st.getSize(), inst->getParameters().size()));
        }
    }

    log (String::formatted ("\n%d failure(s)", failures));
    reportFile.replaceWithText (report);
    return failures == 0 ? 0 : 1;
}
