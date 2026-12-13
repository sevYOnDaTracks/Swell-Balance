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
    searchBox.setTextToShowWhenEmpty (swell::tr ("Search: SM7B, 808, harsh, boxy...",
                                                 "Rechercher : SM7B, 808, harsh, boxy...",
                                                 "Buscar: SM7B, 808, harsh, boxy..."), theme::textFaint);
    searchBox.setFont (theme::font (14.0f));
    searchBox.setColour (TextEditor::backgroundColourId, theme::well);
    searchBox.setColour (TextEditor::textColourId, theme::text);
    searchBox.setColour (TextEditor::outlineColourId, theme::grid);
    searchBox.setColour (TextEditor::focusedOutlineColourId, theme::brand);
    searchBox.setColour (CaretComponent::caretColourId, theme::text);
    searchBox.setIndents (10, 7);
    searchBox.addListener (this);
    addAndMakeVisible (searchBox);

    // chips show translated labels; the category keys stay in English ("" = all)
    StringArray cats { String() };
    cats.addArray (swell::presets::categories());
    cats.add ("User");
    for (auto& c : cats)
    {
        auto* chip = chips.add (new TextPill (c.isEmpty() ? swell::tr ("All", "Tous", "Todos") : swell::presets::categoryLabel (c)));
        chip->onClick = [this, c] { selectCategory (c); };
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
            const auto userLabel = swell::presets::categoryLabel ("User").toLowerCase();
            for (auto& t : tokens) ok = ok && (name.toLowerCase().contains (t) || String ("user").contains (t) || userLabel.contains (t));
            if (ok) entries.push_back ({ true, -1, f, name, "User",
                                         swell::tr ("User preset, saved in {folder}.", "Preset utilisateur, enregistré dans {folder}.",
                                                    "Preset de usuario, guardado en {folder}.")
                                             .replace ("{folder}", proc.getUserPresetFolder().getFullPathName()), {} });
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
    g.drawFittedText (swell::presets::categoryLabel (e.category), w - 118, 0, 106, h, Justification::centredRight, 1);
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
        g.drawText (swell::presets::categoryLabel (e.category).toUpperCase(), area.removeFromTop (16), Justification::centredLeft);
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
        para (swell::tr ("WHEN TO USE IT", "QUAND L'UTILISER", "CUÁNDO USARLO"), e.description, theme::text);
        para (swell::tr ("LISTEN FOR (BYPASS A/B)", "À ÉCOUTER (A/B AVEC BYPASS)", "QUÉ ESCUCHAR (A/B CON BYPASS)"), e.listen, theme::text.withAlpha (0.78f));
        detailTextBottom = area.getY() - 16;
    }
    else
    {
        g.setColour (theme::textDim);
        g.setFont (theme::font (14.0f));
        g.drawFittedText (entries.empty() ? swell::tr ("No preset matches this search.", "Aucun preset ne correspond à cette recherche.",
                                                       "Ningún preset coincide con esta búsqueda.")
                                          : swell::tr ("Click a preset to load it. Arrow keys browse, Return or Esc closes.",
                                                       "Clique sur un preset pour le charger. Les flèches parcourent la liste, Entrée ou Échap ferme.",
                                                       "Haz clic en un preset para cargarlo. Las flechas recorren la lista, Intro o Esc cierra."),
                          area, Justification::topLeft, 4);
        detailTextBottom = area.getY() + 40;
    }

    g.setColour (theme::textFaint);
    g.setFont (theme::font (11.5f));
    g.drawText (String ((int) entries.size()) + " preset" + (entries.size() == 1 ? "" : "s"),   // same word in EN / FR / ES
                kListX, getHeight() - 30, kListW, 18, Justification::centredLeft);
}

void PresetBrowser::resized()
{
    searchBox.setBounds (12, 10, 300, 32);
    // chip widths follow their (translated) labels; squeezed together if the row would overflow
    const auto chipFont = theme::font (13.0f, true);
    std::vector<int> widths;
    int total = 0;
    for (auto* chip : chips)
    {
        widths.push_back (jmax (42, GlyphArrangement::getStringWidthInt (chipFont, chip->getText()) + 20));
        total += widths.back();
    }
    const int x0 = 322, gap = 6, avail = getWidth() - 12 - x0 - gap * jmax (0, chips.size() - 1);
    const float squeeze = total > avail ? (float) avail / (float) total : 1.0f;
    int x = x0;
    for (int i = 0; i < chips.size(); ++i)
    {
        const int w = (int) std::floor ((float) widths[(size_t) i] * squeeze);
        chips[i]->setBounds (x, 12, w, 28);
        x += w + gap;
    }
    list.setBounds (kListX, kListY, kListW, getHeight() - kListY - 38);

    const int bx = kListX + kListW + 16, by = kListY + 432;
    initButton.setBounds (bx, by, 70, 30);
    saveButton.setBounds (bx + 78, by, 116, 30);
    folderButton.setBounds (bx + 202, by, 90, 30);
    closeButton.setBounds (getWidth() - 12 - 84, by, 84, 30);
}
