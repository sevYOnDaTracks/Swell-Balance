// Swell Balance — factory preset bank.
// Every entry stores plain (displayed) parameter values; anything not listed is reset to
// its default when the preset loads, so a preset always recalls the full state.
#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include <utility>

namespace swell::presets
{
struct FactoryPreset
{
    juce::String name;          // short English name shown in hosts
    juce::String category;      // key: Vocals, Bass & 808, Drums, Guitar & Keys, Cleanup, Mix Bus (display: categoryLabel)
    juce::String keywords;      // space separated, searched with the name and category
    juce::String description;   // one sentence: when to choose it + the first control to move (interface language)
    juce::String listenFor;     // what the user should hear (the calibration intent, interface language)
    std::vector<std::pair<juce::String, float>> values;   // parameter ID -> plain value
};

// The 24 factory presets, in browsing order (grouped by category).
const std::vector<FactoryPreset>& bank();

// Categories in display order (stable English keys).
const juce::StringArray& categories();

// Displayed (translated) name of a category key; also handles "User".
juce::String categoryLabel (const juce::String& key);

// Case-insensitive search: every whitespace-separated token of the query must be found in
// the name, category (key or translated label), keywords or description. An empty query matches everything.
bool matches (const FactoryPreset&, const juce::String& query);

// Indices of bank() entries that match a query (and a category, empty = all).
std::vector<int> search (const juce::String& query, const juce::String& category = {});

// Converts a time in ms to the 0..10 Attack / Release scale used by the parameters.
float attackFromMs (double ms);
float releaseFromMs (double ms);
}
