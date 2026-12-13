#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "presets/FactoryPresets.h"
#include "SwellLang.h"

namespace
{
using Range = juce::NormalisableRange<float>;

juce::String hzText (float v, int)
{
    if (v >= 1000.0f)
    {
        auto s = juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2);
        return s.trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";
    }
    return juce::String (juce::roundToInt (v)) + " Hz";
}

float parseNumber (const juce::String& t)
{
    const auto s = t.trim().toLowerCase();
    float v = s.retainCharacters ("0123456789.-+").getFloatValue();
    if (s.containsChar ('k')) v *= 1000.0f;
    return v;
}

juce::String signedText (float v, int)
{
    if (std::abs (v) < 0.05f) return "0.0";
    return (v > 0.0f ? "+" : "") + juce::String (v, 1);
}
juce::String dbText (float v, int i) { return signedText (v, i) + " dB"; }

Range logRange (float lo, float hi)
{
    Range r (lo, hi, [] (float a, float b, float t) { return a * std::pow (b / a, t); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             // snap to 0.01 Hz: removes the float residue of exp/log so a stored value
             // (e.g. the 120 Hz default) reads back exactly after a session round trip
             [] (float, float, float v) { return std::round (v * 100.0f) / 100.0f; });
    return r;
}

std::unique_ptr<juce::AudioParameterFloat> makeFloat (const juce::String& id, const juce::String& name, Range range, float def,
                                                      std::function<juce::String (float, int)> toText,
                                                      const juce::String& label = {})
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, range, def,
        juce::AudioParameterFloatAttributes().withLabel (label)
            .withStringFromValueFunction (std::move (toText))
            .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); }));
}
} // namespace

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SwellBalanceProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (makeFloat (ids::amount, "Amount", Range (0.0f, 10.0f, 0.01f), 5.0f,
                           [] (float v, int) { return juce::String (v, 1); }));
    layout.add (makeFloat (ids::attack, swell::tr ("Attack", "Attaque", "Ataque"), Range (0.0f, 10.0f, 0.01f), 5.0f,
                           [] (float v, int) { return juce::String (v, 1) + "  " + juce::String (juce::roundToInt (swell::mapping::attackMs (v))) + " ms"; }));
    layout.add (makeFloat (ids::release, "Release", Range (0.0f, 10.0f, 0.01f), 3.0f,
                           [] (float v, int)
                           {
                               const double ms = swell::mapping::releaseMs (v);
                               return juce::String (v, 1) + "  " + (ms >= 1000.0 ? juce::String (ms / 1000.0, 2) + " s" : juce::String (juce::roundToInt (ms)) + " ms");
                           }));
    layout.add (makeFloat (ids::squash, "Squash", Range (0.0f, 10.0f, 0.01f), 0.0f,
                           [] (float v, int) { return juce::String (v, 1); }));
    layout.add (makeFloat (ids::squashCal, swell::tr ("Squash Cal", "Calibrage Squash", "Calibración Squash"), Range (-12.0f, 12.0f, 0.1f), 0.0f, dbText, "dB"));

    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        const auto& ri = kRegions[(size_t) r];
        const juce::String n (ri.name);   // band names (Lows, Low Mids...) stay in English: the preset texts refer to them
        layout.add (makeFloat (ids::regionPref (r), n, Range (-10.0f, 10.0f, 0.01f), 0.0f, signedText));
        layout.add (makeFloat (ids::regionFreq (r), n + swell::tr (" Freq", " fréq.", " frec."), logRange (ri.minHz, ri.maxHz), ri.defHz, hzText, "Hz"));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::regionOn (r), 1 }, n + swell::tr (" On", " actif", " activo"), true));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::regionSolo (r), 1 }, n + " Solo", false));
    }

    layout.add (makeFloat (ids::rangeLo, swell::tr ("Range Low", "Plage basse", "Rango bajo"), logRange (20.0f, 2000.0f), 20.0f, hzText, "Hz"));
    layout.add (makeFloat (ids::rangeHi, swell::tr ("Range High", "Plage haute", "Rango alto"), logRange (1000.0f, 20000.0f), 20000.0f, hzText, "Hz"));

    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::sidechain, 1 }, "Sidechain", false));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::listen, 1 }, swell::tr ("Listen", "Écoute", "Escucha"),
                                                              listenLabels(), 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::stereo, 1 }, swell::tr ("Stereo Mode", "Mode stéréo", "Modo estéreo"),
                                                              stereoLabels(), 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::quality, 1 }, swell::tr ("Quality", "Qualité", "Calidad"),
                                                              qualityLabels(), 1));
    layout.add (makeFloat (ids::wetTrim, "Wet Trim", Range (-12.0f, 12.0f, 0.1f), 0.0f, dbText, "dB"));
    layout.add (makeFloat (ids::mix, "Mix", Range (0.0f, 100.0f, 0.1f), 100.0f,
                           [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }, "%"));
    layout.add (makeFloat (ids::output, swell::tr ("Output", "Sortie", "Salida"), Range (-24.0f, 24.0f, 0.1f), 0.0f, dbText, "dB"));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::bypass, 1 }, "Bypass", false));
    return layout;
}

//==============================================================================
SwellBalanceProcessor::SwellBalanceProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    cached.amount = get (ids::amount);   cached.attack = get (ids::attack);   cached.release = get (ids::release);
    cached.squash = get (ids::squash);   cached.squashCal = get (ids::squashCal);
    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        cached.pref[(size_t) r] = get (ids::regionPref (r));
        cached.freq[(size_t) r] = get (ids::regionFreq (r));
        cached.on[(size_t) r]   = get (ids::regionOn (r));
        cached.solo[(size_t) r] = get (ids::regionSolo (r));
    }
    cached.rangeLo = get (ids::rangeLo); cached.rangeHi = get (ids::rangeHi);
    cached.sidechain = get (ids::sidechain); cached.listen = get (ids::listen); cached.stereo = get (ids::stereo);
    cached.quality = get (ids::quality); cached.wetTrim = get (ids::wetTrim); cached.mix = get (ids::mix);
    cached.output = get (ids::output); cached.bypass = get (ids::bypass);

    slots[0] = apvts.copyState();
    slots[1] = apvts.copyState();

    // report a plausible latency before prepareToPlay (48 kHz, Normal)
    setLatencySamples (1 << swell::BalanceEngine::fftOrderFor (1, 48000.0));
    startTimerHz (10);
}

SwellBalanceProcessor::~SwellBalanceProcessor() { stopTimer(); }

bool SwellBalanceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.inputBuses[1];
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void SwellBalanceProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, juce::jmax (32, samplesPerBlock), juce::jmax (1, getMainBusNumInputChannels()));
    engine.setQualityImmediate ((int) cached.quality->load());
    engine.reset();
    setLatencySamples (engine.getLatencySamples());
    pendingLatency = -1;
}

void SwellBalanceProcessor::readParams (swell::EngineParams& p) const noexcept
{
    p.amount = cached.amount->load();
    p.attack = cached.attack->load();
    p.release = cached.release->load();
    p.squash = cached.squash->load();
    p.squashCal = cached.squashCal->load();
    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        p.pref[(size_t) r] = cached.pref[(size_t) r]->load();
        p.freq[(size_t) r] = cached.freq[(size_t) r]->load();
        p.enabled[(size_t) r] = cached.on[(size_t) r]->load() > 0.5f;
        p.solo[(size_t) r] = cached.solo[(size_t) r]->load() > 0.5f;
    }
    p.rangeLo = cached.rangeLo->load();
    p.rangeHi = cached.rangeHi->load();
    p.linked = cached.stereo->load() < 0.5f;
    p.quality = (int) cached.quality->load();
    p.sidechain = cached.sidechain->load() > 0.5f;
    p.listen = static_cast<swell::Listen> (juce::jlimit (0, 2, (int) cached.listen->load()));
    p.wetTrimDb = cached.wetTrim->load();
    p.mix = cached.mix->load() / 100.0f;
    p.outputDb = cached.output->load();
    p.bypass = cached.bypass->load() > 0.5f;
}

void SwellBalanceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;
    if (! licence->isUnlocked()) { buffer.clear(); return; }   // no valid licence: silence

    auto mainBus = getBusBuffer (buffer, true, 0);
    const int nCh = juce::jmin (mainBus.getNumChannels(), swell::kMaxChannels);

    std::array<const float*, swell::kMaxChannels> sc {};
    int nSc = 0;
    if (getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
    {
        auto scBus = getBusBuffer (buffer, true, 1);
        nSc = juce::jmin (scBus.getNumChannels(), swell::kMaxChannels);
        for (int c = 0; c < nSc; ++c) sc[(size_t) c] = scBus.getReadPointer (c);
    }
    scConnected.store (nSc > 0, std::memory_order_relaxed);

    swell::EngineParams p;
    readParams (p);
    engine.process (mainBus.getArrayOfWritePointers(), nCh, nSc > 0 ? sc.data() : nullptr, nSc, n, p);

    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, n);

    const int lat = engine.getLatencySamples();
    if (lat != getLatencySamples())
        pendingLatency.store (lat, std::memory_order_relaxed);
}

void SwellBalanceProcessor::timerCallback()
{
    const int lat = pendingLatency.exchange (-1);
    if (lat > 0 && lat != getLatencySamples())
        setLatencySamples (lat);   // message thread: lets the host re-align (quality change)
}

juce::AudioProcessorParameter* SwellBalanceProcessor::getBypassParameter() const
{
    return apvts.getParameter (ids::bypass);
}

//==============================================================================
juce::ValueTree SwellBalanceProcessor::captureParams() { return apvts.copyState(); }

void SwellBalanceProcessor::restoreParams (const juce::ValueTree& tree)
{
    if (tree.isValid() && tree.hasType (apvts.state.getType()))
        apvts.replaceState (tree.createCopy());
}

void SwellBalanceProcessor::selectSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == currentSlot) return;
    slots[(size_t) currentSlot] = captureParams();
    currentSlot = slot;
    restoreParams (slots[(size_t) slot]);
}

void SwellBalanceProcessor::copyAToB()
{
    slots[(size_t) currentSlot] = captureParams();
    slots[1] = slots[0].createCopy();
    if (currentSlot == 1) restoreParams (slots[1]);
}

void SwellBalanceProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    slots[(size_t) currentSlot] = captureParams();
    juce::ValueTree root ("SwellBalanceState");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("slot", currentSlot, nullptr);
    root.setProperty ("preset", presetName, nullptr);
    root.setProperty ("editorWidth", editorWidth, nullptr);
    root.appendChild (captureParams(), nullptr);
    juce::ValueTree a ("SlotA"), b ("SlotB");
    a.appendChild (slots[0].createCopy(), nullptr);
    b.appendChild (slots[1].createCopy(), nullptr);
    root.appendChild (a, nullptr);
    root.appendChild (b, nullptr);
    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void SwellBalanceProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto root = juce::ValueTree::fromXml (*xml);
    if (! root.hasType ("SwellBalanceState")) return;

    restoreParams (root.getChildWithName (apvts.state.getType()));
    auto a = root.getChildWithName ("SlotA").getChildWithName (apvts.state.getType());
    auto b = root.getChildWithName ("SlotB").getChildWithName (apvts.state.getType());
    slots[0] = a.isValid() ? a.createCopy() : apvts.copyState();
    slots[1] = b.isValid() ? b.createCopy() : apvts.copyState();
    currentSlot = juce::jlimit (0, 1, (int) root.getProperty ("slot", 0));
    presetName = root.getProperty ("preset", "Init").toString();
    if (presetName == "Factory Default") presetName = "Init";   // sessions saved before the bank existed
    currentProgram = 0;
    const auto& bank = swell::presets::bank();
    for (int i = 0; i < (int) bank.size(); ++i)
        if (bank[(size_t) i].name == presetName) currentProgram = i + 1;
    editorWidth = (int) root.getProperty ("editorWidth", 0);

    // replaceState() skips a parameter whose snapped value already matches, but a bool parameter keeps the
    // raw value a host wrote (e.g. 0.47), so force every parameter onto the exact saved value.
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            const float target = rp->convertTo0to1 ((float) *apvts.getRawParameterValue (rp->getParameterID()));
            if (! juce::approximatelyEqual (rp->getValue(), target))
                rp->setValueNotifyingHost (target);
        }
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

//==============================================================================
juce::StringArray SwellBalanceProcessor::getFactoryPresetNames() const
{
    juce::StringArray names;
    for (auto& p : swell::presets::bank()) names.add (p.name);
    return names;
}

void SwellBalanceProcessor::resetAllButBypass()
{
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (rp->getParameterID() != ids::bypass)
                rp->setValueNotifyingHost (rp->getDefaultValue());
}

void SwellBalanceProcessor::loadInitPreset()
{
    resetAllButBypass();
    presetName = "Init";
    currentProgram = 0;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));   // keeps the VST3 program parameter in step
}

void SwellBalanceProcessor::loadFactoryPreset (int index)
{
    const auto& list = swell::presets::bank();
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
    resetAllButBypass();
    for (auto& [id, v] : list[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (v));
        else
            jassertfalse;   // unknown parameter ID in the bank
    presetName = list[(size_t) index].name;
    currentProgram = index + 1;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

int SwellBalanceProcessor::getNumPrograms() { return 1 + (int) swell::presets::bank().size(); }

void SwellBalanceProcessor::setCurrentProgram (int index)
{
    if (index == currentProgram || ! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    if (index == 0) loadInitPreset();
    else loadFactoryPreset (index - 1);
}

const juce::String SwellBalanceProcessor::getProgramName (int index)
{
    if (index == 0) return "Init";
    const auto& list = swell::presets::bank();
    return juce::isPositiveAndBelow (index - 1, (int) list.size()) ? list[(size_t) (index - 1)].name : juce::String();
}

juce::File SwellBalanceProcessor::getUserPresetFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
        .getChildFile ("Library/Audio/Presets/Swell Audio/Swell Balance");
}

juce::Array<juce::File> SwellBalanceProcessor::getUserPresets() const
{
    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.swellpreset");
    files.sort();
    return files;
}

bool SwellBalanceProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto folder = getUserPresetFolder();
    if (! folder.createDirectory()) return false;
    auto state = captureParams();
    state.setProperty ("presetName", clean, nullptr);
    if (auto xml = state.createXml())
        if (xml->writeTo (folder.getChildFile (clean + ".swellpreset")))
        {
            presetName = clean;
            return true;
        }
    return false;
}

bool SwellBalanceProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) return false;
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType (apvts.state.getType())) return false;
    const bool bypassed = cached.bypass->load() > 0.5f;
    restoreParams (tree);
    if (auto* bp = apvts.getParameter (ids::bypass)) bp->setValueNotifyingHost (bypassed ? 1.0f : 0.0f);
    presetName = file.getFileNameWithoutExtension();
    return true;
}

//==============================================================================
juce::AudioProcessorEditor* SwellBalanceProcessor::createEditor() { return swell::LicenceGuard::attach (new SwellBalanceEditor (*this)); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SwellBalanceProcessor(); }
