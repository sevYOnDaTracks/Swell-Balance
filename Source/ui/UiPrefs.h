// Swell Balance — interface preferences (not part of presets or sessions).
// Read and written on the message thread only, never from the audio thread.
#pragma once

#include <juce_core/juce_core.h>
#include <array>

namespace swell::ui
{
    inline constexpr std::array<int, 3> kZoomLevels { 75, 100, 125 };   // % of the 980 x 660 reference editor
    inline constexpr int kDefaultZoom = 100;

    int  loadZoomPercent();                 // kDefaultZoom when missing or not one of kZoomLevels
    void saveZoomPercent (int percent);
    bool loadTutorialDone();                // "Skip" or "Finish" was chosen once (shared by VST3 and AU)
    void saveTutorialDone (bool);
    juce::File getPrefsFile();              // ~/Library/Application Support/Swell Audio/Swell Balance.settings
    void setPrefsFileForTesting (const juce::File&);   // tests and tools must not touch the user's file
}
