// Swell Balance — searchable preset browser (factory bank + user presets).
// Clicking an entry loads it immediately so presets can be auditioned while the music plays.
#pragma once

#include "Controls.h"
#include "../PluginProcessor.h"

class PresetBrowser final : public juce::Component,
                            private juce::ListBoxModel,
                            private juce::TextEditor::Listener
{
public:
    explicit PresetBrowser (SwellBalanceProcessor&);
    ~PresetBrowser() override;

    std::function<void()> onClose, onSaveRequest;

    void refresh();                       // rebuilds the list (call when shown)
    void setQuery (const juce::String&);  // also used by tests
    juce::Rectangle<int> getDetailArea() const;   // detail panel, local coordinates
    int getDetailTextBottom() const noexcept { return detailTextBottom; }   // last painted text line, local y
    int getNumVisibleEntries() const { return (int) entries.size(); }
    juce::String getVisibleName (int i) const { return entries[(size_t) i].name; }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Entry
    {
        bool user = false;
        int index = -1;           // factory bank index
        juce::File file;          // user preset
        juce::String name, category, description, listen;
    };

    // ListBoxModel
    int getNumRows() override { return (int) entries.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int row) override;
    void returnKeyPressed (int) override { if (onClose) onClose(); }

    void textEditorTextChanged (juce::TextEditor&) override { rebuild(); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { if (onClose) onClose(); }
    void textEditorReturnKeyPressed (juce::TextEditor&) override;

    void rebuild();
    void loadEntry (int row);
    void selectCategory (const juce::String&);

    SwellBalanceProcessor& proc;
    juce::TextEditor searchBox;
    juce::OwnedArray<TextPill> chips;
    TextPill initButton { "Init" }, saveButton { swell::tr ("Save...", "Enregistrer...", "Guardar...") },
             folderButton { swell::tr ("Folder", "Dossier", "Carpeta") }, closeButton { swell::tr ("Close", "Fermer", "Cerrar") };
    juce::ListBox list;
    std::vector<Entry> entries;
    juce::String category;    // "" = all, "User" = user presets only
    int detailRow = -1;
    bool loadingFromSelection = false;
    int detailTextBottom = 0;
};
