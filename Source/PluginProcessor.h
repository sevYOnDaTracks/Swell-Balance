#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Licence/SwellLicence.h"
#include "dsp/BalanceEngine.h"
#include "SwellLang.h"

namespace ids
{
    // Stable parameter IDs (never rename: they are the automation / session keys)
    inline constexpr const char* amount    = "amount";
    inline constexpr const char* attack    = "attack";
    inline constexpr const char* release   = "release";
    inline constexpr const char* squash    = "squash";
    inline constexpr const char* squashCal = "squashCal";
    inline constexpr const char* rangeLo   = "rangeLo";
    inline constexpr const char* rangeHi   = "rangeHi";
    inline constexpr const char* sidechain = "sidechain";
    inline constexpr const char* listen    = "listen";
    inline constexpr const char* stereo    = "stereoMode";
    inline constexpr const char* quality   = "quality";
    inline constexpr const char* wetTrim   = "wetTrim";
    inline constexpr const char* mix       = "mix";
    inline constexpr const char* output    = "output";
    inline constexpr const char* bypass    = "bypass";

    inline const juce::StringArray regionKeys { "lows", "lowMids", "highMids", "highs" };
    inline juce::String regionPref (int r)  { return regionKeys[r] + "Pref"; }
    inline juce::String regionFreq (int r)  { return regionKeys[r] + "Freq"; }
    inline juce::String regionOn (int r)    { return regionKeys[r] + "On"; }
    inline juce::String regionSolo (int r)  { return regionKeys[r] + "Solo"; }
}

// Displayed labels of the choice parameters (index order = stored value; only the text is translated).
inline juce::StringArray listenLabels()  { return swell::tr ({ { "Off", "Off", "Off" }, { "Detector", "Détecteur", "Detector" }, { "Delta", "Delta", "Delta" } }); }
inline juce::StringArray stereoLabels()  { return swell::tr ({ { "Linked", "Lié", "Enlazado" }, { "Independent", "Indépendant", "Independiente" } }); }
inline juce::StringArray qualityLabels() { return swell::tr ({ { "Low Latency", "Faible latence", "Baja latencia" }, { "Normal", "Normal", "Normal" }, { "High", "Haute", "Alta" } }); }

struct RegionInfo { const char* name; float minHz, maxHz, defHz; juce::uint32 colour; };
inline constexpr std::array<RegionInfo, swell::kNumRegions> kRegions {{
    { "Lows",       30.0f,   500.0f,   120.0f, 0xffF2A33A },
    { "Low Mids",  150.0f,  2000.0f,   500.0f, 0xff2EC4B6 },
    { "High Mids", 800.0f,  8000.0f,  2500.0f, 0xffEC2C6E },
    { "Highs",    3000.0f, 18000.0f,  8000.0f, 0xff4EA8F5 },
}};

//==============================================================================
class SwellBalanceProcessor final : public juce::AudioProcessor,
                                    private juce::Timer
{
public:
    SwellBalanceProcessor();
    ~SwellBalanceProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Host programs: 0 = Init, 1..24 = factory bank (so FL Studio lists them for VST3 and AU).
    // setCurrentProgram is idempotent: re-selecting the current program never overwrites edits.
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    const swell::SpectralBalancer& getDisplayBalancer() const noexcept { return engine.getActiveBalancer(); }
    bool isSidechainConnected() const noexcept { return scConnected.load(); }

    // A/B comparison (message thread)
    int getCurrentSlot() const noexcept { return currentSlot; }
    void selectSlot (int slot);
    void copyAToB();

    // Presets (message thread)
    juce::File getUserPresetFolder() const;
    juce::StringArray getFactoryPresetNames() const;
    void loadFactoryPreset (int index);   // index into swell::presets::bank()
    void loadInitPreset();
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& file);
    juce::Array<juce::File> getUserPresets() const;
    juce::String getPresetName() const { return presetName; }
    void setPresetName (const juce::String& n) { presetName = n; }

    // Editor size recall
    int editorWidth = 0;

private:
    // Swell licence (key, trial or pass); without it the plugin outputs silence.
    juce::SharedResourcePointer<swell::Licence> licence;

    void timerCallback() override;
    void readParams (swell::EngineParams& p) const noexcept;
    juce::ValueTree captureParams();
    void restoreParams (const juce::ValueTree& tree);

    swell::BalanceEngine engine;
    std::atomic<int> pendingLatency { -1 };
    std::atomic<bool> scConnected { false };

    struct Cached
    {
        std::atomic<float>* amount; std::atomic<float>* attack; std::atomic<float>* release;
        std::atomic<float>* squash; std::atomic<float>* squashCal;
        std::array<std::atomic<float>*, swell::kNumRegions> pref, freq, on, solo;
        std::atomic<float>* rangeLo; std::atomic<float>* rangeHi;
        std::atomic<float>* sidechain; std::atomic<float>* listen; std::atomic<float>* stereo;
        std::atomic<float>* quality; std::atomic<float>* wetTrim; std::atomic<float>* mix;
        std::atomic<float>* output; std::atomic<float>* bypass;
    } cached {};

    std::array<juce::ValueTree, 2> slots;
    int currentSlot = 0;
    juce::String presetName { "Init" };
    int currentProgram = 0;
    void resetAllButBypass();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwellBalanceProcessor)
};
