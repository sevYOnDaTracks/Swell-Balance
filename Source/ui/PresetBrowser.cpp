#include "PresetBrowser.h"
#include "../presets/FactoryPresets.h"

using namespace juce;

namespace
{
const Colour kCategoryColour (const String& c)
{
    if (c == "Vocals")        return Colour (0xffEC2C6E);
    if (c == "Bass & 808")    return Colour (0xffF2A33A);
    if (c == "Drums")         return Colour (0xffb58cff);
    if (c == "Guitar & Keys") return Colour (0xff2EC4B6);
    if (c == "Cleanup")       return Colour (0xfff5c242);
    if (c == "Mix Bus")       return Colour (0xff4EA8F5);
    return theme::textDim;
}
constexpr int kListX = 12, kListY = 52, kListW = 440, kRowH = 30;
}

PresetBrowser::PresetBrowser (SwellBalanceProcessor& p) : proc (p)
{
    searchBox.setTextToShowWhenEmpty ("Search: SM7B, 808, harsh, boxy...", theme::textFaint);
    searchBox.setFont (theme::font (14.0f));
    searchBox.setColour (TextEditor::backgroundColourId, theme::well);
    searchBox.setColour (TextEditor::textColourId, theme::text);
    searchBox.setColour (TextEditor::outlineColourId, theme::grid);
    searchBox.setColour (TextEditor::focusedOutlineColourId, theme::brand);
    searchBox.setColour (CaretComponent::caretColourId, theme::text);
    searchBox.setIndents (10, 7);
    searchBox.addListener (this);
    addAndMakeVisible (searchBox);

    StringArray cats { "All" };
    cats.addArray (swell::presets::categories());
    cats.add ("User");
    for (auto& c : cats)
    {
        auto* chip = chips.add (new TextPill (c));
        chip->onClick = [this, c] { selectCategory (c == "All" ? String() : c); };
        addAndMakeVisible (chip);
    }

    list.setModel (this);
    list.setRowHeight (kRowH);
    list.setColour (ListBox::backgroundColourId, theme::well);
    list.setColour (ListBox::outlineColourId, theme::grid);
    list.setOutlineThickness (1);
    list.getVerticalScrollBar().setColour (ScrollBar::thumbColourId, theme::gridHi);
    addAndMakeVisible (list);

    for (auto* b : { &initButton, &saveButton, &folderButton, &closeButton })
        addAndMakeVisible (*b);
    initButton.onClick = [this] { proc.loadInitPreset(); rebuild(); };
    saveButton.onClick = [this] { if (onSaveRequest) onSaveRequest(); };
    folderButton.onClick = [this] { proc.getUserPresetFolder().createDirectory(); proc.getUserPresetFolder().revealToUser(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };

    setWantsKeyboardFocus (true);
    selectCategory ({});
}

PresetBrowser::~PresetBrowser() { list.setModel (nullptr); }

void PresetBrowser::refresh() { rebuild(); }

void PresetBrowser::setQuery (const String& q) { searchBox.setText (q, true); rebuild(); }

void PresetBrowser::selectCategory (const String& c)
{
    category = c;
    for (int i = 0; i < chips.size(); ++i)
    {
        const String name = i == 0 ? String() : (i == chips.size() - 1 ? String ("User") : swell::presets::categories()[i - 1]);
        chips[i]->selected = name == c;
        chips[i]->repaint();
    }
    rebuild();
}

void PresetBrowser::rebuild()
{
    entries.clear();
    const auto query = searchBox.getText();
    if (category != "User")
    {
        const auto& bank = swell::presets::bank();
        for (int i : swell::presets::search (query, category))
        {
            const auto& p = bank[(size_t) i];
            entries.push_back ({ false, i, {}, p.name, p.category, p.description, p.listenFor });
        }
    }
    if (category.isEmpty() || category == "User")
    {
        StringArray tokens;
        tokens.addTokens (query.toLowerCase(), " \t", "");
        tokens.removeEmptyStrings();
        for (auto& f : proc.getUserPresets())
        {
            const auto name = f.getFileNameWithoutExtension();
            bool ok = true;
            for (auto& t : tokens) ok = ok && (name.toLowerCase().contains (t) || String ("user").contains (t));
            if (ok) entries.push_back ({ true, -1, f, name, "User", "Preset utilisateur, enregistré dans " + proc.getUserPresetFolder().getFullPathName() + ".", {} });
        }
    }

    list.updateContent();
    detailRow = -1;
    for (int i = 0; i < (int) entries.size(); ++i)
        if (entries[(size_t) i].name == proc.getPresetName()) detailRow = i;
    loadingFromSelection = true;   // reflect the current preset without reloading it
    if (detailRow >= 0) { list.selectRow (detailRow); list.scrollToEnsureRowIsOnscreen (detailRow); }
    else list.deselectAllRows();
    loadingFromSelection = false;
    repaint();
}

void PresetBrowser::loadEntry (int row)
{
    if (! isPositiveAndBelow (row, (int) entries.size())) return;
    const auto& e = entries[(size_t) row];
    if (e.user) proc.loadUserPreset (e.file);
    else proc.loadFactoryPreset (e.index);
    detailRow = row;
    repaint();
}

void PresetBrowser::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, (int) entries.size())) return;
    const auto& e = entries[(size_t) row];
    const auto col = kCategoryColour (e.category);
    if (selected)
    {
        g.setColour (theme::panelHi);
        g.fillRect (0, 0, w, h);
        g.setColour (col);
        g.fillRect (0, 0, 3, h);
    }
    g.setColour (col.withAlpha (selected ? 1.0f : 0.8f));
    g.fillEllipse (12.0f, (float) h * 0.5f - 3.5f, 7.0f, 7.0f);
    g.setColour (selected ? theme::text : theme::text.withAlpha (0.86f));
    g.setFont (theme::font (14.0f, selected));
    g.drawText (e.name, 28, 0, w - 140, h, Justification::centredLeft, true);
    g.setColour (theme::textFaint);
    g.setFont (theme::font (11.5f));
    g.drawText (e.category, w - 118, 0, 106, h, Justification::centredRight);
}

void PresetBrowser::listBoxItemClicked (int row, const MouseEvent&) { loadEntry (row); }

void PresetBrowser::selectedRowsChanged (int row)
{
    if (! loadingFromSelection && row >= 0 && row != detailRow) loadEntry (row);   // keyboard up / down
}

void PresetBrowser::textEditorReturnKeyPressed (TextEditor&)
{
    if (! entries.empty()) { list.selectRow (0); loadEntry (0); list.grabKeyboardFocus(); }
}

bool PresetBrowser::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}

Rectangle<int> PresetBrowser::getDetailArea() const
{
    return { kListX + kListW + 16, kListY, getWidth() - (kListX + kListW + 16) - 12, 420 };
}

void PresetBrowser::paint (Graphics& g)
{
    g.setColour (Colour (0xff0e1724));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    g.setColour (theme::gridHi);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);

    // detail panel
    const auto d = getDetailArea();
    g.setColour (theme::panel);
    g.fillRoundedRectangle (d.toFloat(), 6.0f);

    auto area = d.reduced (20, 18);
    if (isPositiveAndBelow (detailRow, (int) entries.size()))
    {
        const auto& e = entries[(size_t) detailRow];
        const auto col = kCategoryColour (e.category);
        g.setColour (col);
        g.setFont (theme::font (11.5f, true));
        g.drawText (e.category.toUpperCase(), area.removeFromTop (16), Justification::centredLeft);
        g.setColour (theme::text);
        g.setFont (theme::font (22.0f, true));
        g.drawText (e.name, area.removeFromTop (34), Justification::centredLeft, true);
        area.removeFromTop (8);

        auto para = [&g, &area] (const String& title, const String& body, Colour c)
        {
            if (body.isEmpty()) return;
            g.setColour (theme::textDim);
            g.setFont (theme::font (11.5f, true));
            g.drawText (title, area.removeFromTop (16), Justification::centredLeft);
            AttributedString as;
            as.append (body, theme::font (14.5f), c);
            as.setLineSpacing (3.0f);
            as.setWordWrap (AttributedString::byWord);
            TextLayout tl;
            tl.createLayout (as, (float) area.getWidth());
            const int hgt = (int) std::ceil (tl.getHeight());
            tl.draw (g, area.removeFromTop (hgt).toFloat());
            area.removeFromTop (16);
        };
        para ("WHEN TO USE IT", e.description, theme::text);
        para ("LISTEN FOR (BYPASS A/B)", e.listen, theme::text.withAlpha (0.78f));
        detailTextBottom = area.getY() - 16;
    }
    else
    {
        g.setColour (theme::textDim);
        g.setFont (theme::font (14.0f));
        g.drawFittedText (entries.empty() ? "No preset matches this search." : "Click a preset to load it. Arrow keys browse, Return or Esc closes.",
                          area, Justification::topLeft, 4);
        detailTextBottom = area.getY() + 40;
    }

    g.setColour (theme::textFaint);
    g.setFont (theme::font (11.5f));
    g.drawText (String ((int) entries.size()) + " preset" + (entries.size() == 1 ? "" : "s"),
                kListX, getHeight() - 30, kListW, 18, Justification::centredLeft);
}

void PresetBrowser::resized()
{
    searchBox.setBounds (12, 10, 300, 32);
    const int widths[] { 42, 62, 86, 58, 106, 70, 68, 52 };
    int x = 322;
    for (int i = 0; i < chips.size(); ++i)
    {
        chips[i]->setBounds (x, 12, widths[jmin (i, 7)], 28);
        x += widths[jmin (i, 7)] + 6;
    }
    list.setBounds (kListX, kListY, kListW, getHeight() - kListY - 38);

    const int bx = kListX + kListW + 16, by = kListY + 432;
    initButton.setBounds (bx, by, 70, 30);
    saveButton.setBounds (bx + 78, by, 80, 30);
    folderButton.setBounds (bx + 166, by, 80, 30);
    closeButton.setBounds (getWidth() - 12 - 84, by, 84, 30);
}
