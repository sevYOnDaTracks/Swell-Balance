#include "UiPrefs.h"
#include <juce_data_structures/juce_data_structures.h>
#include <algorithm>

namespace swell::ui
{
namespace
{
    juce::File& overrideFile() { static juce::File f; return f; }

    std::unique_ptr<juce::PropertiesFile> open()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Swell Balance";
        o.folderName = "Swell Audio";
        o.filenameSuffix = "settings";
        o.osxLibrarySubFolder = "Application Support";
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        o.millisecondsBeforeSaving = -1;   // written explicitly, on the message thread
        if (overrideFile() != juce::File())
            return std::make_unique<juce::PropertiesFile> (overrideFile(), o);
        return std::make_unique<juce::PropertiesFile> (o);
    }
}

juce::File getPrefsFile() { return open()->getFile(); }
void setPrefsFileForTesting (const juce::File& f) { overrideFile() = f; }

bool loadTutorialDone() { return open()->getBoolValue ("tutorialDone", false); }

void saveTutorialDone (bool done)
{
    auto p = open();
    p->setValue ("tutorialDone", done);
    p->saveIfNeeded();
}

int loadZoomPercent()
{
    const int z = open()->getIntValue ("uiZoom", kDefaultZoom);
    return std::find (kZoomLevels.begin(), kZoomLevels.end(), z) != kZoomLevels.end() ? z : kDefaultZoom;
}

void saveZoomPercent (int percent)
{
    auto p = open();
    if (p->getIntValue ("uiZoom", -1) == percent) return;
    p->setValue ("uiZoom", percent);
    p->saveIfNeeded();
}
}
