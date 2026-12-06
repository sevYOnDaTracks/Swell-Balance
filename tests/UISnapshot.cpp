// Renders the Swell Balance editor to PNG after feeding audio, for visual review.
// Usage: SwellBalanceUISnapshot <music.wav> <out.png> [scale] [factory preset name] [pixel density]
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/UiPrefs.h"
#include <juce_audio_formats/juce_audio_formats.h>

int main (int argc, char** argv)
{
    swell::Licence::unlockForTesting();   // offline tools run without a licence file
    juce::ScopedJuceInitialiser_GUI gui;
    swell::ui::setPrefsFileForTesting (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SwellBalanceSnapshotPrefs.settings"));
    swell::ui::saveTutorialDone (true);   // capture the plugin itself, not the first-run welcome card
    swell::ui::saveZoomPercent (100);
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (juce::String (argv[1]))));
    if (rd == nullptr) return 2;
    const int n = (int) juce::jmin<juce::int64> (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 9));
    juce::AudioBuffer<float> src (2, n);
    rd->read (&src, 0, n, 0, true, true);

    SwellBalanceProcessor proc;
    proc.setPlayConfigDetails (4, 2, rd->sampleRate, 512);
    proc.prepareToPlay (rd->sampleRate, 512);
    auto set = [&proc] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    const juce::String preset = argc > 4 ? juce::String::fromUTF8 (argv[4]) : juce::String();
    const int index = proc.getFactoryPresetNames().indexOf (preset);
    if (index >= 0) proc.loadFactoryPreset (index);
    else
    {
        set ("amount", 7.0f); set ("lowsPref", -2.5f); set ("highMidsPref", 3.0f); set ("highsPref", 5.0f); set ("rangeLo", 45.0f);
        set ("squash", 2.0f);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    const float scale = argc > 3 ? juce::String (argv[3]).getFloatValue() : 1.0f;
    ed->setSize (juce::roundToInt (BalanceContent::kWidth * scale), juce::roundToInt (BalanceContent::kHeight * scale));

    juce::AudioBuffer<float> block (4, 512);
    juce::MidiBuffer midi;
    for (int pos = 0; pos + 512 <= n; pos += 512)
    {
        block.clear();
        for (int c = 0; c < 2; ++c) block.copyFrom (c, 0, src, c, pos, 512);
        proc.processBlock (block, midi);
        if ((pos / 512) % 16 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    const float density = argc > 5 ? juce::String (argv[5]).getFloatValue() : 2.0f;
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, density);
    juce::File out { juce::String (argv[2]) };
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat png;
    return png.writeImageToStream (img, os) ? 0 : 1;
}
