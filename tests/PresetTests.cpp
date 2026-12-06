// Swell Balance — factory bank tests on the real processor.
//   check <report.txt>                         bank content, search, recall, session, programs, user folder
//   render <preset> <in.wav> <out.wav> [id=v]   preset = bank index, exact name or "init"; latency compensated
//   snapshot <out.png> <query> [scale] [preset] [density]   editor (browser open on a search unless query is "-")
//   zoom <report.txt> <music.wav>              interface size menu on a real window, audio running on another thread
//   tutorial <report.txt> <music.wav> <outdir> guided tour at 75/100/125 %, Delta restore, skip / replay scenario
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "presets/FactoryPresets.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include <map>
#include <atomic>
#include <thread>
#include <typeinfo>

using namespace juce;

namespace
{
int failures = 0;
String report;
void log (const String& s) { std::printf ("%s\n", s.toRawUTF8()); report << s << "\n"; }
void check (bool ok, const String& s) { log ((ok ? "  [PASS] " : "  [FAIL] ") + s); if (! ok) ++failures; }
Point<float> graphNode (BalanceContent& c, int r) { auto* g = dynamic_cast<SpectrumGraph*> (&c.getGraph()); return g != nullptr ? g->getNodeCentre (r) : Point<float>(); }

using Snapshot = std::map<String, float>;
Snapshot snap (SwellBalanceProcessor& p)
{
    Snapshot s;
    for (auto* prm : p.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            s[rp->getParameterID()] = rp->convertFrom0to1 (rp->getValue());
    return s;
}
String diff (const Snapshot& a, const Snapshot& b, float tol = 0.0f)
{
    String out;
    for (auto& [k, v] : a)
    {
        auto it = b.find (k);
        if (it == b.end() || std::abs (it->second - v) > tol * std::max (1.0f, std::abs (v)))
            out << k << " " << v << " vs " << (it == b.end() ? String ("missing") : String (it->second)) << "; ";
    }
    return out;
}
void setPlain (SwellBalanceProcessor& p, const String& id, float v)
{
    auto* rp = p.apvts.getParameter (id);
    rp->setValueNotifyingHost (rp->convertTo0to1 (v));
}
void prepare (SwellBalanceProcessor& p, double sr = 48000.0, int bs = 512)
{
    p.setPlayConfigDetails (4, 2, sr, bs);
    p.prepareToPlay (sr, bs);
}
String folderFingerprint (const File& f)
{
    if (! f.exists()) return "(absent)";
    String s;
    for (auto& c : f.findChildFiles (File::findFilesAndDirectories, true))
        s << c.getRelativePathFrom (f) << ":" << c.getSize() << ":" << c.getLastModificationTime().toMilliseconds() << ";";
    return s.isEmpty() ? "(empty)" : s;
}

//==============================================================================
int runCheck (const File& reportFile)
{
    const auto& bank = swell::presets::bank();
    SwellBalanceProcessor probe;
    const File userFolder = probe.getUserPresetFolder();
    const String userBefore = folderFingerprint (userFolder);
    log ("User preset folder: " + userFolder.getFullPathName() + "  state before: " + userBefore.substring (0, 120));

    log ("\n== Bank content");
    check (bank.size() == 24, "24 factory presets (" + String ((int) bank.size()) + ")");
    std::map<String, int> perCat;
    StringArray names;
    bool fieldsOk = true, unique = true;
    for (auto& p : bank)
    {
        ++perCat[p.category];
        unique = unique && ! names.contains (p.name);
        names.add (p.name);
        fieldsOk = fieldsOk && p.name.length() <= 32 && p.keywords.isNotEmpty() && p.description.isNotEmpty() && p.listenFor.isNotEmpty()
                   && swell::presets::categories().contains (p.category);
    }
    check (unique, "names are unique");
    check (fieldsOk, "every entry has a short name (<= 32 chars), a known category, keywords, a description and a listening note");
    String cats;
    for (auto& c : swell::presets::categories()) cats << c << " " << perCat[c] << ", ";
    check (perCat["Vocals"] == 8 && perCat["Bass & 808"] == 4 && perCat["Drums"] == 4 && perCat["Guitar & Keys"] == 3
           && perCat["Cleanup"] == 2 && perCat["Mix Bus"] == 3, "category split " + cats);

    log ("\n== Search");
    auto namesOf = [&bank] (const std::vector<int>& idx) { StringArray s; for (int i : idx) s.add (bank[(size_t) i].name); return s.joinIntoString (" | "); };
    for (auto q : { "SM7B", "sm7b", "Shure" })
    {
        auto r = swell::presets::search (q);
        check (r.size() == 2 && namesOf (r).contains (String::fromUTF8 ("SM7B · Open Lead")) && namesOf (r).contains (String::fromUTF8 ("SM7B · Close Mic Control")),
               String ("\"") + q + "\" -> " + String ((int) r.size()) + ": " + namesOf (r));
    }
    for (auto q : { "808", "harsh", "boxy", "mix bus", "breath", "phone" })
        log (String ("  \"") + q + "\" -> " + namesOf (swell::presets::search (q)));
    check (swell::presets::search ("").size() == 24 && swell::presets::search ("zzqx").empty(), "empty query lists all, nonsense lists none");
    check (swell::presets::search ("", "Drums").size() == 4, "category filter");

    log ("\n== Every parameter ID used by the bank exists and recalls exactly");
    {
        bool ok = true; String bad;
        SwellBalanceProcessor p;
        for (int i = 0; i < (int) bank.size(); ++i)
        {
            p.loadFactoryPreset (i);
            const auto s = snap (p);
            for (auto& [id, v] : bank[(size_t) i].values)
            {
                auto it = s.find (id);
                auto* rp = p.apvts.getParameter (id);
                const float step = rp != nullptr ? rp->getNormalisableRange().interval : 0.0f;
                if (it == s.end() || std::abs (it->second - v) > std::max (step, 1.0e-3f * std::max (1.0f, std::abs (v))))
                { ok = false; bad << bank[(size_t) i].name << ":" << id << " "; }
            }
        }
        check (ok, "stored values land on the parameters " + bad);
    }

    log ("\n== Recall: fresh instance vs after another preset vs host program vs reopened session");
    int recallOk = 0, sessionOk = 0, programOk = 0;
    for (int i = 0; i < (int) bank.size(); ++i)
    {
        SwellBalanceProcessor fresh; prepare (fresh);
        fresh.loadFactoryPreset (i);
        const auto ref = snap (fresh);

        SwellBalanceProcessor used; prepare (used);
        used.loadFactoryPreset ((i + 7) % (int) bank.size());
        setPlain (used, ids::output, 4.5f); setPlain (used, ids::listen, 2.0f); setPlain (used, "highsSolo", 1.0f);
        setPlain (used, ids::wetTrim, -3.0f); setPlain (used, "lowMidsFreq", 1234.0f);
        used.loadFactoryPreset (i);
        const auto d1 = diff (ref, snap (used));

        SwellBalanceProcessor viaHost; prepare (viaHost);
        viaHost.loadFactoryPreset ((i + 3) % (int) bank.size());
        viaHost.setCurrentProgram (i + 1);
        const auto d2 = diff (ref, snap (viaHost));
        const bool progName = viaHost.getProgramName (i + 1) == bank[(size_t) i].name && viaHost.getCurrentProgram() == i + 1;

        MemoryBlock st; used.getStateInformation (st);
        SwellBalanceProcessor reopened; prepare (reopened);
        reopened.setStateInformation (st.getData(), (int) st.getSize());
        const auto d3 = diff (ref, snap (reopened));
        const bool nameBack = reopened.getPresetName() == bank[(size_t) i].name && reopened.getCurrentProgram() == i + 1;

        // idempotent program re-selection after recall must not undo an edit
        setPlain (reopened, ids::amount, 1.23f);
        reopened.setCurrentProgram (reopened.getCurrentProgram());
        const bool kept = std::abs (snap (reopened)[ids::amount] - 1.23f) < 1.0e-3f;

        if (d1.isEmpty()) ++recallOk; else log ("    after-other diff " + bank[(size_t) i].name + ": " + d1);
        if (d2.isEmpty() && progName) ++programOk; else log ("    host program diff " + bank[(size_t) i].name + ": " + d2);
        if (d3.isEmpty() && nameBack && kept) ++sessionOk; else log ("    session diff " + bank[(size_t) i].name + ": " + d3 + (nameBack ? "" : " name/program lost") + (kept ? "" : " edit overwritten"));
    }
    check (recallOk == 24, "fresh instance == after another (edited) preset, all parameters exact: " + String (recallOk) + "/24");
    check (programOk == 24, "host program selection (setCurrentProgram) == browser load, names exposed: " + String (programOk) + "/24");
    check (sessionOk == 24, "save / reopen session restores parameters, preset name and program; re-selecting it keeps edits: " + String (sessionOk) + "/24");

    {
        SwellBalanceProcessor p; prepare (p);
        p.loadFactoryPreset (5);
        setPlain (p, ids::bypass, 1.0f);
        p.loadFactoryPreset (9);
        check (p.apvts.getRawParameterValue (ids::bypass)->load() > 0.5f, "loading a preset leaves Bypass as it is");
        p.loadInitPreset();
        SwellBalanceProcessor d;
        auto a = snap (p), b = snap (d); a.erase (ids::bypass); b.erase (ids::bypass);
        check (diff (a, b).isEmpty() && p.getCurrentProgram() == 0 && p.getProgramName (0) == "Init", "Init restores every default, program 0");
        check (p.getNumPrograms() == 25, "host programs: Init + 24");
    }

    log ("\n== Sessions saved before the bank existed");
    {
        SwellBalanceProcessor p; prepare (p);
        setPlain (p, ids::amount, 3.3f);
        MemoryBlock st; p.getStateInformation (st);
        auto xml = AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
        xml->setAttribute ("preset", "Factory Default");
        MemoryBlock old; AudioProcessor::copyXmlToBinary (*xml, old);
        SwellBalanceProcessor q; prepare (q);
        q.setStateInformation (old.getData(), (int) old.getSize());
        check (std::abs (snap (q)[ids::amount] - 3.3f) < 1.0e-3f && q.getPresetName() == "Init", "old session: values kept, name mapped to Init");
    }

    log ("\n== User presets");
    {
        // a user preset file in a temporary place: loadable, and loading factory presets never touches it
        const File tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("swell_balance_user_preset_test.swellpreset");
        SwellBalanceProcessor p; prepare (p);
        p.loadFactoryPreset (2);
        setPlain (p, ids::amount, 8.8f);
        auto state = p.apvts.copyState();
        state.setProperty ("presetName", "Mine", nullptr);
        state.createXml()->writeTo (tmp);
        const auto before = tmp.loadFileAsString();
        p.loadFactoryPreset (10);
        p.loadUserPreset (tmp);
        const bool ok = std::abs (snap (p)[ids::amount] - 8.8f) < 1.0e-3f;
        for (int i = 0; i < 24; ++i) p.setCurrentProgram (i + 1);
        check (ok && tmp.loadFileAsString() == before, "user preset loads and stays byte-identical after browsing the factory bank");
        tmp.deleteFile();
    }
    const String userAfter = folderFingerprint (userFolder);
    check (userAfter == userBefore, "user preset folder untouched by the bank (" + userAfter.substring (0, 80) + ")");

    log (String::formatted ("\n%d failure(s)", failures));
    reportFile.replaceWithText (report);
    return failures == 0 ? 0 : 1;
}

//==============================================================================
int runRender (const String& which, const File& in, const File& out, const StringArray& overrides)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (in));
    if (rd == nullptr) { std::printf ("cannot read %s\n", in.getFullPathName().toRawUTF8()); return 2; }
    const double sr = rd->sampleRate;
    const int n = (int) rd->lengthInSamples;
    AudioBuffer<float> src (2, n);
    rd->read (&src, 0, n, 0, true, true);
    if (rd->numChannels == 1) src.copyFrom (1, 0, src, 0, 0, n);

    SwellBalanceProcessor p;
    const auto& bank = swell::presets::bank();
    if (which == "init") p.loadInitPreset();
    else if (which.containsOnly ("0123456789")) p.loadFactoryPreset (which.getIntValue());
    else
    {
        int idx = -1;
        for (int i = 0; i < (int) bank.size(); ++i) if (bank[(size_t) i].name == which) idx = i;
        if (idx < 0) { std::printf ("unknown preset\n"); return 2; }
        p.loadFactoryPreset (idx);
    }
    for (auto& o : overrides)
        setPlain (p, o.upToFirstOccurrenceOf ("=", false, false), o.fromFirstOccurrenceOf ("=", false, false).getFloatValue());

    const int bs = 512;
    prepare (p, sr, bs);
    const int lat = p.getLatencySamples();
    AudioBuffer<float> res (2, n);
    AudioBuffer<float> block (4, bs);
    MidiBuffer midi;
    double mkSum = 0.0; int mkN = 0;
    const double probeHz[] { 90, 150, 250, 400, 700, 1200, 3000, 8000 };
    double corrSum[8] {};
    for (int pos = 0; pos < n + lat; pos += bs)
    {
        mkSum += p.getDisplayBalancer().getDisplayMakeupDb(); ++mkN;
        for (int q = 0; q < 8; ++q) corrSum[q] += p.getDisplayBalancer().getCorrectionAtHz (probeHz[q]);
        block.clear();
        const int avail = jlimit (0, bs, n - pos);
        for (int c = 0; c < 2; ++c) if (avail > 0) block.copyFrom (c, 0, src, c, pos, avail);
        p.processBlock (block, midi);
        for (int i = 0; i < bs; ++i)
        {
            const int o = pos + i - lat;
            if (o >= 0 && o < n) for (int c = 0; c < 2; ++c) res.setSample (c, o, block.getSample (c, i));
        }
    }
    out.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (new FileOutputStream (out), sr, 2, 32, {}, 0));
    if (w == nullptr) return 3;
    w->writeFromAudioSampleBuffer (res, 0, n);
    std::printf ("rendered %s  latency %d  mean makeup %.2f dB  mean correction excl. makeup @90/150/250/400/700/1.2k/3k/8k:",
                 p.getPresetName().toRawUTF8(), lat, mkSum / jmax (1, mkN));
    for (int q = 0; q < 8; ++q) std::printf (" %.2f", corrSum[q] / mkN - mkSum / jmax (1, mkN));
    std::printf ("\n");
    return 0;
}

int runSnapshot (const File& out, const String& query, float scale, const String& load, float density)
{
    SwellBalanceProcessor p; prepare (p);
    if (load.isNotEmpty()) for (int i = 0; i < 24; ++i) if (swell::presets::bank()[(size_t) i].name == load) p.loadFactoryPreset (i);
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (roundToInt (BalanceContent::kWidth * scale), roundToInt (BalanceContent::kHeight * scale));
    auto* content = dynamic_cast<BalanceContent*> (ed->getChildComponent (0));
    if (content != nullptr && query != "-")
    {
        auto& b = content->getBrowser();
        b.setVisible (true);
        b.refresh();
        b.setQuery (query);
        std::printf ("browser shows %d entries for \"%s\":", b.getNumVisibleEntries(), query.toRawUTF8());
        for (int i = 0; i < b.getNumVisibleEntries(); ++i) std::printf (" [%s]", b.getVisibleName (i).toRawUTF8());
        std::printf ("\n");
    }
    MessageManager::getInstance()->runDispatchLoopUntil (200);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, density);
    out.deleteFile();
    FileOutputStream os (out);
    PNGImageFormat png;
    return png.writeImageToStream (img, os) ? 0 : 1;
}

//==============================================================================
// Interface size menu, driven through real window events.
Component* findMenuWindow (Component* editor)
{
    for (int i = Desktop::getInstance().getNumComponents(); --i >= 0;)
        if (auto* c = Desktop::getInstance().getComponent (i))
            if (c != editor && c->isVisible() && c->isOnDesktop()) return c;
    return nullptr;
}
std::vector<Component*> menuRows (Component* menu)
{
    std::vector<Component*> rows;
    std::function<void (Component*)> walk = [&] (Component* c)
    {
        for (auto* ch : c->getChildren())
        {
            if (ch->getHeight() >= 20 && ch->getHeight() <= 40 && ch->getNumChildComponents() == 0) rows.push_back (ch);
            walk (ch);
        }
    };
    walk (menu);
    std::sort (rows.begin(), rows.end(), [] (Component* a, Component* b) { return a->getScreenY() < b->getScreenY(); });
    return rows;
}
void pump (int ms = 150) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
// PopupMenu follows the real OS cursor, so rows are driven with the menu's own keyboard handling:
// arrow keys set the same highlighted row as hovering, Return triggers it like a click.
void clickComponent (Component& c)
{
    auto src = Desktop::getInstance().getMainMouseSource();
    const auto pos = c.getLocalBounds().getCentre().toFloat();
    const auto t0 = Time::getCurrentTime(), t1 = t0 + RelativeTime::milliseconds (60);
    c.mouseDown (MouseEvent (src, pos, ModifierKeys (ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t0, pos, t0, 1, false));
    c.mouseUp (MouseEvent (src, pos, ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t1, pos, t0, 1, false));
}
void key (Component* menu, int code, int times = 1) { for (int i = 0; i < times; ++i) menu->keyPressed (KeyPress (code)); pump (60); }
void mouseAt (Component* top, Point<int> screen, bool down, bool up)
{
    auto* peer = top->getPeer();
    if (peer == nullptr) return;
    const auto pos = (screen - peer->getBounds().getPosition()).toFloat();
    const auto t = Time::currentTimeMillis();
    peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, pos, ModifierKeys(), 0.0f, 0.0f, t);
    if (down) peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, pos, ModifierKeys (ModifierKeys::leftButtonModifier), 0.0f, 0.0f, t + 30);
    if (up)   peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, pos, ModifierKeys(), 0.0f, 0.0f, t + 90);
}
String tickedLabel (const PopupMenu& m)
{
    String out;
    for (PopupMenu::MenuItemIterator it (m); it.next();)
        if (it.getItem().isTicked) out << it.getItem().text;
    return out;
}

int runZoom (const File& reportFile, const File& music)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (music));
    if (rd == nullptr) { std::printf ("cannot read %s\n", music.getFullPathName().toRawUTF8()); return 2; }
    const int n = (int) jmin<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 20));
    AudioBuffer<float> src (2, n); rd->read (&src, 0, n, 0, true, true);

    SwellBalanceProcessor p; prepare (p, rd->sampleRate, 512);
    p.loadFactoryPreset (0);
    const auto presetBefore = p.getPresetName();
    const auto paramsBefore = snap (p);

    // audio keeps running on its own thread for the whole test
    std::atomic<bool> run { true };
    std::atomic<int> blocks { 0 }, silentBlocks { 0 };
    std::thread audio ([&]
    {
        AudioBuffer<float> b (4, 512); MidiBuffer midi; int pos = 0;
        while (run)
        {
            b.clear();
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, src, c, pos, 512);
            pos = (pos + 512) % (n - 512);
            p.processBlock (b, midi);
            // a dropout = silent output while the input was loud over the whole latency window
            bool loud = true;
            for (int k = 0; k < 10 && loud; ++k) loud = src.getRMSLevel (0, ((pos - k * 512) % n + n) % (n - 512), 512) > 1.0e-3f;
            if (blocks > 40 && loud && b.getRMSLevel (0, 0, 512) < 1.0e-6f) ++silentBlocks;
            ++blocks;
            std::this_thread::sleep_for (std::chrono::microseconds (2500));
        }
    });

    log ("== Interface size menu");
    std::unique_ptr<AudioProcessorEditor> edBase (p.createEditor());
    auto* ed = dynamic_cast<SwellBalanceEditor*> (edBase.get());
    check (ed != nullptr, "editor is a SwellBalanceEditor");
    if (ed == nullptr) { run = false; audio.join(); return 1; }
    ed->setTopLeftPosition (120, 80);
    ed->addToDesktop (ComponentPeer::windowHasTitleBar);
    ed->setVisible (true);
    Process::makeForegroundProcess();   // JUCE closes popup menus of background processes, as in a host that loses focus
    ed->toFront (true);
    pump (300);

    const auto& disp = *Desktop::getInstance().getDisplays().getDisplayForRect (ed->getScreenBounds());
    log ("  display user area " + disp.userArea.toString() + ", scale " + String (disp.scale));
    check (ed->getLocalBounds() == SwellBalanceEditor::sizeForZoom (100) && ed->getEffectiveZoom() == 100, "opens at the 100 % reference size " + SwellBalanceEditor::sizeForZoom (100).toString());
    check (ed->isResizable() == false, "no free corner resize: size only from the menu");

    auto& btn = ed->getContent().getZoomButton();
    check (btn.getTooltip() == String::fromUTF8 ("Taille de l’interface"), "button tooltip is « Taille de l’interface »");
    const auto bb0 = btn.getScreenBounds(), edb = ed->getScreenBounds();
    check (bb0.getRight() <= edb.getRight() && bb0.getRight() >= edb.getRight() - 30 && bb0.getY() - edb.getY() < 30, "button sits at the top right of the editor " + bb0.toString());

    // open the menu
    auto openMenu = [&]() -> Component*
    {
        pump (300);   // past the reopen guard
        clickComponent (btn);
        pump (250);
        return findMenuWindow (ed);
    };
    auto menu = openMenu();
    check (menu != nullptr, "a click on the button opens the menu");
    if (menu == nullptr) { run = false; audio.join(); return 1; }
    auto rows = menuRows (menu);
    const auto mb = menu->getScreenBounds(), bb = btn.getScreenBounds();
    log ("  menu window " + menu->getScreenBounds().toString() + ", " + String ((int) rows.size()) + " row components");
    check (std::abs (mb.getRight() - bb.getRight()) <= 2 && mb.getY() >= bb.getBottom() - 1 && mb.getY() - bb.getBottom() <= 4,
           "menu anchored under the button, right edges aligned (menu " + mb.toString() + ", button " + bb.toString() + ")");
    check (tickedLabel (ed->buildZoomMenu()) == "100 %", "tick on 100 % at start");
    {
        const auto zm = ed->buildZoomMenu();
        String labels; for (PopupMenu::MenuItemIterator it (zm); it.next();) labels << it.getItem().text << " | ";
        check (labels == "75 % | 100 % | 125 % | ", "rows in order: " + labels);
    }

    // choose 125 %
    key (menu, KeyPress::downKey, 3);
    key (menu, KeyPress::returnKey);
    pump (300);
    check (findMenuWindow (ed) == nullptr, "selecting a row closes the menu");
    check (ed->getLocalBounds() == SwellBalanceEditor::sizeForZoom (125), "125 % gives 1300 x 731 (" + ed->getLocalBounds().toString() + ")");
    check (swell::ui::loadZoomPercent() == 125, "125 % remembered as interface preference");

    // reopen: 125 ticked; hover 75 %: nothing changes
    menu = openMenu();
    check (menu != nullptr && tickedLabel (ed->buildZoomMenu()) == "125 %", "reopened menu: tick on 125 %");
    if (menu != nullptr)
    {
        const auto m2 = menu->getScreenBounds();
        check (disp.userArea.contains (m2), "at 125 % the menu stays inside the display " + m2.toString());
        rows = menuRows (menu);
        if (rows.size() == 3)
        {
            key (menu, KeyPress::downKey);   // 75 % row highlighted, not chosen
            pump (300);
            check (ed->getLocalBounds() == SwellBalanceEditor::sizeForZoom (125) && tickedLabel (ed->buildZoomMenu()) == "125 %",
                   "hovering 75 % keeps the editor at 125 % and the tick on 125 %");
            check (findMenuWindow (ed) != nullptr, "menu still open while hovering");
            auto img = menu->createComponentSnapshot (menu->getLocalBounds(), true, 2.0f);
            File out (reportFile.getSiblingFile ("zoom_menu_hover.png")); out.deleteFile();
            FileOutputStream os (out); PNGImageFormat().writeImageToStream (img, os);
            key (menu, KeyPress::returnKey);   // choose it
            pump (300);
        }
    }
    check (findMenuWindow (ed) == nullptr, "click on 75 % closes the menu");
    check (ed->getLocalBounds() == SwellBalanceEditor::sizeForZoom (75), "75 % gives 780 x 439 (" + ed->getLocalBounds().toString() + ")");
    menu = openMenu();
    check (menu != nullptr && tickedLabel (ed->buildZoomMenu()) == "75 %", "next opening: tick on 75 %");

    // Escape and click outside close without changing anything
    if (menu != nullptr)
    {
        menu->keyPressed (KeyPress (KeyPress::escapeKey));
        pump (250);
        check (findMenuWindow (ed) == nullptr && ed->getEffectiveZoom() == 75, "Escape closes the menu, size unchanged");
    }
    menu = openMenu();
    if (menu != nullptr)
    {
        menu->inputAttemptWhenModal();   // what JUCE calls for a click outside the modal menu
        pump (300);
        check (findMenuWindow (ed) == nullptr && ed->getEffectiveZoom() == 75, "click outside closes the menu, size unchanged");
    }

    // same pixel sizes whatever the path
    for (int z : { 100, 125, 75, 125, 100, 75, 100 }) ed->applyZoom (z);
    check (ed->getLocalBounds() == SwellBalanceEditor::sizeForZoom (100), "after 7 changes, 100 % is exactly 1040 x 585 again");
    ed->applyZoom (75);
    pump (100);

    // screen limit: a level larger than the display is greyed out
    {
        bool allFit = true;
        for (int z : swell::ui::kZoomLevels) allFit = allFit && ed->zoomFitsScreen (z);
        log ("  all levels fit this display: " + String (allFit ? "yes" : "no"));
        int disabled = 0;
        const auto zm = ed->buildZoomMenu();
        for (PopupMenu::MenuItemIterator it (zm); it.next();) if (! it.getItem().isEnabled) ++disabled;
        check (disabled == (allFit ? 0 : 1), "greyed rows match the display (" + String (disabled) + ")");
    }

    // audio and preset untouched
    const int blocksBefore = blocks;
    pump (300);
    check (blocks > blocksBefore && blocks > 200, "audio thread kept processing (" + String (blocks.load()) + " blocks)");
    check (silentBlocks == 0, "no output dropout during size changes");
    check (p.getPresetName() == presetBefore, "active preset still loaded: " + p.getPresetName());
    check (diff (paramsBefore, snap (p)).isEmpty(), "no parameter changed " + diff (paramsBefore, snap (p)));

    // next opening of the plugin
    ed->removeFromDesktop();
    edBase.reset();
    std::unique_ptr<AudioProcessorEditor> ed2 (p.createEditor());
    check (ed2->getLocalBounds() == SwellBalanceEditor::sizeForZoom (75), "a new editor opens at the last applied size (75 %)");
    ed2.reset();

    run = false; audio.join();
    log ("\n" + String (failures) + " failure(s)");
    reportFile.replaceWithText (report);
    return failures == 0 ? 0 : 1;
}

//==============================================================================
struct AudioRunner
{
    std::atomic<bool> run { false };
    std::atomic<int> blocks { 0 }, silentBlocks { 0 };
    std::thread th;
    void start (SwellBalanceProcessor& p, const AudioBuffer<float>& src)
    {
        run = true;
        th = std::thread ([this, &p, &src]
        {
            const int n = src.getNumSamples();
            AudioBuffer<float> b (4, 512); MidiBuffer midi; int pos = 0;
            while (run)
            {
                b.clear();
                for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, src, c, pos, 512);
                pos = (pos + 512) % (n - 512);
                p.processBlock (b, midi);
                // a dropout = silent output while the input was loud over the whole latency window
                bool loud = true;
                for (int k = 0; k < 10 && loud; ++k) loud = src.getRMSLevel (0, ((pos - k * 512) % n + n) % (n - 512), 512) > 1.0e-3f;
                if (blocks > 40 && loud && b.getRMSLevel (0, 0, 512) < 1.0e-6f) ++silentBlocks;
                ++blocks;
                std::this_thread::sleep_for (std::chrono::microseconds (2500));
            }
        });
    }
    void stop() { run = false; if (th.joinable()) th.join(); }
    ~AudioRunner() { stop(); }
};

void savePng (Component& c, const File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    f.deleteFile(); FileOutputStream os (f); PNGImageFormat().writeImageToStream (img, os);
}

std::unique_ptr<AudioProcessorEditor> openEditor (SwellBalanceProcessor& p, Point<int> pos)
{
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    ed->setTopLeftPosition (pos);
    ed->addToDesktop (ComponentPeer::windowHasTitleBar);
    ed->setVisible (true);
    Process::makeForegroundProcess();
    ed->toFront (true);
    pump (300);
    return ed;
}

int runTutorial (const File& reportFile, const File& music, const File& outDir)
{
    outDir.createDirectory();
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (music));
    if (rd == nullptr) return 2;
    const int n = (int) jmin<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 20));
    AudioBuffer<float> src (2, n); rd->read (&src, 0, n, 0, true, true);

    SwellBalanceProcessor p; prepare (p, rd->sampleRate, 512);
    p.loadFactoryPreset (0);
    AudioRunner audio; audio.start (p, src);
    auto* listen = p.apvts.getParameter (ids::listen);
    auto listenMode = [&] { return (int) std::lround (listen->convertFrom0to1 (listen->getValue())); };
    auto setListen = [&] (int m) { listen->setValueNotifyingHost (listen->convertTo0to1 ((float) m)); pump (60); };
    const auto presetBefore = p.getPresetName();
    const Rectangle<int> contentArea (0, 0, BalanceContent::kWidth, BalanceContent::kHeight);

    for (int zoom : swell::ui::kZoomLevels)
    {
        log ("== Tour at " + String (zoom) + " %");
        swell::ui::saveZoomPercent (zoom);
        swell::ui::saveTutorialDone (false);
        auto edBase = openEditor (p, { 60, 60 });
        auto* ed = dynamic_cast<SwellBalanceEditor*> (edBase.get());
        auto& content = ed->getContent();
        auto& tour = content.getTutorial();
        check (ed->getEffectiveZoom() == zoom, "editor at " + String (zoom) + " %");
        check (tour.getStepIndex() == TutorialOverlay::kWelcome && contentArea.contains (tour.getCardBounds()), "first opening shows the welcome card " + tour.getCardBounds().toString());
        savePng (*ed, outDir.getChildFile ("tour_" + String (zoom) + "_welcome.png"));
        const auto paramsBefore = snap (p);

        if (auto* b = tour.findButton ("Start")) clickComponent (*b);
        pump (150);
        for (int st = 0; st < 4; ++st)
        {
            const auto bub = tour.getBubbleBounds();
            const auto hl = tour.getCurrentHighlights();
            const String tag = "step " + String (st + 1) + " @" + String (zoom) + "%: ";
            check (tour.getStepIndex() == st && tour.getBubbleText().startsWith (String (st + 1) + "/4"), tag + "progress " + tour.getBubbleText().upToFirstOccurrenceOf (" ", false, false));
            check (contentArea.reduced (4).contains (bub), tag + "bubble inside the plugin " + bub.toString());
            check (ed->getScreenBounds().contains (content.localAreaToGlobal (bub)), tag + "bubble inside the editor window on screen");
            bool overlap = false;
            for (auto& h : hl) overlap = overlap || bub.toFloat().intersects (h.area.expanded (3.0f));
            check (! overlap, tag + "bubble does not cover the highlighted control");
            check ((st == 0) == (tour.findButton ("Back") == nullptr), tag + (st == 0 ? "no Back on step 1" : "Back available"));
            check (tour.findButton (st == 3 ? "Finish" : "Next") != nullptr && tour.findButton ("Quit") != nullptr, tag + (st == 3 ? "Finish + Quit" : "Next + Quit"));

            Component* target = nullptr; Point<int> probe;
            if (st == 0) { target = &content.getAmountKnob(); probe = target->getBounds().getCentre();
                           check (! bub.intersects (content.getGraph().getBounds()), tag + "graph left visible");
                           check (! hl.empty() && hl[0].area.contains (target->getBounds().toFloat()), tag + "outline around the Amount knob"); }
            if (st == 1) { target = &content.getGraph();
                           check (hl.size() == 1 && hl[0].round && hl[0].area.contains (content.getGraph().getBounds().getPosition().toFloat() + graphNode (content, 1)),
                                  tag + "round outline on point 2");
                           probe = hl.empty() ? Point<int>() : hl[0].area.getCentre().roundToInt(); }
            if (st == 2)
            {
                // panel closed: the tour points at the ••• button; it must stay clickable
                check (! content.getAdvancedPanel().isVisible() && ! hl.empty() && hl[0].area.contains (content.getMoreButton().getBounds().toFloat()),
                       tag + "panel closed: outline on the more (...) button");
                check (content.getComponentAt (content.getMoreButton().getBounds().getCentre()) == &content.getMoreButton(), tag + "more (...) still receives clicks");
                clickComponent (content.getMoreButton());
                pump (150);
                tour.relayout();
                const auto hl2 = tour.getCurrentHighlights();
                const auto bub3 = tour.getBubbleBounds();
                check (content.getAdvancedPanel().isVisible(), tag + "more (...) opens the advanced panel");
                check (! hl2.empty() && hl2[0].area.contains (content.getDeltaSegmentBounds().toFloat()), tag + "panel open: outline moves to Delta");
                check (! bub3.toFloat().intersects (content.getDeltaSegmentBounds().toFloat().expanded (3.0f)) && contentArea.reduced (4).contains (bub3),
                       tag + "panel open: bubble inside the plugin and off Delta " + bub3.toString());
                target = &content.getListenSelector(); probe = content.getDeltaSegmentBounds().getCentre();
            }
            if (st == 3) { target = &content.getPresetNamePill(); probe = target->getBounds().getCentre();
                           check (! hl.empty() && hl[0].area.contains (target->getBounds().toFloat()), tag + "outline on the preset name");
                           check (tour.getBubbleText().contains ("SM7B"), tag + "SM7B tip shown (SM7B presets installed)"); }
            check (content.getComponentAt (probe) == target, tag + "the highlighted control still receives clicks");
            savePng (*ed, outDir.getChildFile ("tour_" + String (zoom) + "_step" + String (st + 1) + ".png"));

            if (st == 3)
            {
                content.togglePresetBrowser();   // what clicking the preset name does
                pump (200);
                auto& br = content.getBrowser();
                const auto bub2 = tour.getBubbleBounds();
                const auto detail = br.getDetailArea().translated (br.getX(), br.getY());
                check (br.isVisible() && detail.contains (bub2), tag + "bank open: bubble docked in the detail panel " + bub2.toString());
                bool hits = false;
                for (auto* ch : br.getChildren())
                    if (ch->isVisible()) hits = hits || bub2.intersects (ch->getBounds().translated (br.getX(), br.getY()));
                check (! hits, tag + "bank open: bubble covers no list, search, category or button");
                check (content.getIndexOfChildComponent (&tour) > content.getIndexOfChildComponent (&br), tag + "bank open: outline drawn above the bank");
                check (content.getComponentAt (detail.getTopLeft().translated (-200, 60)) != &tour, tag + "bank open: list still usable");
                savePng (*ed, outDir.getChildFile ("tour_" + String (zoom) + "_step4_bank.png"));
                // every factory preset: the docked bubble must stay below its description text
                int worst = 1000; String worstName;
                const int silentBeforeLoop = audio.silentBlocks;   // preset loads switch Quality: must stay gapless
                for (int k = 0; k < (int) swell::presets::bank().size(); ++k)
                {
                    p.loadFactoryPreset (k); br.refresh(); ed->repaint();
                    (void) ed->createComponentSnapshot (ed->getLocalBounds(), true, 0.25f);   // forces a paint
                    tour.relayout();
                    const int gap = tour.getBubbleBounds().getY() - (br.getY() + br.getDetailTextBottom());
                    if (gap < worst) { worst = gap; worstName = p.getPresetName(); }
                }
                check (worst >= 0, tag + "bank open: bubble below the description for all 24 presets (tightest gap " + String (worst) + " px, " + worstName + ")");
                p.loadFactoryPreset (0); br.refresh();
                pump (300);
                check (audio.silentBlocks == silentBeforeLoop, tag + "loading the 24 presets during playback: no dropout (Quality switches are gapless)");
                br.setVisible (false);
                pump (150);
            }
            if (st < 3) { if (auto* b = tour.findButton ("Next")) clickComponent (*b); pump (150); }
        }
        if (zoom == 125) { if (auto* b = tour.findButton ("Finish")) clickComponent (*b); }
        else             { if (auto* b = tour.findButton ("Quit")) clickComponent (*b); }
        pump (150);
        check (! tour.isActive(), "tour closed");
        check (diff (paramsBefore, snap (p)).isEmpty() && p.getPresetName() == presetBefore,
               "the tour changed no parameter and loaded no preset " + diff (paramsBefore, snap (p)));
        check (swell::ui::loadTutorialDone() == (zoom == 125), zoom == 125 ? "Finish is remembered" : "Quit is not remembered (welcome comes back)");
        ed->removeFromDesktop();
    }

    log ("  (silent blocks so far " + String (audio.silentBlocks.load()) + ")");
    log ("== Delta step");
    {
        swell::ui::saveTutorialDone (true);
        swell::ui::saveZoomPercent (100);
        auto edBase = openEditor (p, { 60, 60 });
        auto* ed = dynamic_cast<SwellBalanceEditor*> (edBase.get());
        auto& tour = ed->getContent().getTutorial();
        auto next = [&] { if (auto* b = tour.findButton ("Next")) clickComponent (*b); pump (120); };
        auto back = [&] { if (auto* b = tour.findButton ("Back")) clickComponent (*b); pump (120); };
        setListen (0);
        tour.start (2);
        setListen (2);   // user turns Delta on
        next();
        check (listenMode() == 0, "Delta turned on during the step, Next: listen back to Off");
        back(); setListen (2); back();
        check (listenMode() == 0, "same when leaving with Back");
        next(); setListen (1); tour.start (1); next(); setListen (2);
        if (auto* b = tour.findButton ("Quit")) clickComponent (*b);
        pump (120);
        check (listenMode() == 1, "Quit with Delta on: previous mode (Detector) restored");
        setListen (2); tour.start (1); next(); next();
        check (listenMode() == 2, "Delta already on before the step stays on");
        setListen (2); tour.start (2); setListen (0); next();
        check (listenMode() == 0, "user went back to Off: nothing restored");
        tour.close();
        setListen (0);
        ed->removeFromDesktop();
    }

    log ("  (silent blocks so far " + String (audio.silentBlocks.load()) + ")");
    log ("== Skip, second instance, replay from the gear menu");
    {
        swell::ui::getPrefsFile().deleteFile();
        auto edA = openEditor (p, { 60, 60 });
        auto* a = dynamic_cast<SwellBalanceEditor*> (edA.get());
        auto& tourA = a->getContent().getTutorial();
        check (tourA.getStepIndex() == TutorialOverlay::kWelcome, "instance 1: welcome card on first opening");
        if (auto* b = tourA.findButton ("Skip")) clickComponent (*b);
        pump (150);
        check (! tourA.isActive() && swell::ui::loadTutorialDone(), "Skip closes the card and is remembered");

        SwellBalanceProcessor p2; prepare (p2, rd->sampleRate, 512);
        auto edB = openEditor (p2, { 200, 120 });
        auto* b2 = dynamic_cast<SwellBalanceEditor*> (edB.get());
        auto& tourB = b2->getContent().getTutorial();
        check (! tourB.isActive(), "instance 2 opens directly on the plugin");

        auto& gear = b2->getContent().getGearButton();
        check (gear.getTooltip() == "Settings" && b2->getContent().getZoomButton().getScreenX() > gear.getScreenX(), "gear sits left of the zoom button");
        clickComponent (gear);
        pump (250);
        auto* menu = findMenuWindow (edB.get());
        check (menu != nullptr, "gear menu opens");
        if (menu != nullptr)
        {
            check (std::abs (menu->getScreenBounds().getRight() - gear.getScreenBounds().getRight()) <= 2, "gear menu anchored under the gear, right-aligned (menu "
                   + menu->getScreenBounds().toString() + ", gear " + gear.getScreenBounds().toString() + ")");
            const auto gm = b2->buildGearMenu();
            String items; for (PopupMenu::MenuItemIterator it (gm); it.next();) items << it.getItem().text << " | ";
            log ("  gear menu: " + items);
            key (menu, KeyPress::downKey);
            key (menu, KeyPress::returnKey);
            pump (250);
        }
        check (tourB.getStepIndex() == 0 && tourB.getBubbleText().startsWith ("1/4"), "Replay tutorial starts at step 1 (no welcome card)");
        savePng (*b2, outDir.getChildFile ("replay_instance2.png"));
        tourB.close();
        edB->removeFromDesktop(); edA->removeFromDesktop();
        edB.reset(); edA.reset();
    }

    log ("  (silent blocks so far " + String (audio.silentBlocks.load()) + ")");
    pump (200);
    check (audio.blocks > 300 && audio.silentBlocks == 0, "audio kept running with no dropout (" + String (audio.blocks.load()) + " blocks)");
    audio.stop();
    log ("\n" + String (failures) + " failure(s)");
    reportFile.replaceWithText (report);
    return failures == 0 ? 0 : 1;
}
} // namespace

int main (int argc, char** argv)
{
    swell::Licence::unlockForTesting();   // offline tools run without a licence file
    ScopedJuceInitialiser_GUI gui;
    // never read or write the user's real interface preferences
    const auto prefs = File::getSpecialLocation (File::tempDirectory).getChildFile ("SwellBalanceTestPrefs.settings");
    prefs.deleteFile();
    swell::ui::setPrefsFileForTesting (prefs);
    const String mode = argc > 1 ? String (argv[1]) : String();
    if (mode == "tutorial" && argc >= 5) return runTutorial (File (String::fromUTF8 (argv[2])), File (String::fromUTF8 (argv[3])), File (String::fromUTF8 (argv[4])));
    swell::ui::saveTutorialDone (true);   // other modes: no welcome card in the way
    if (mode == "zoom" && argc >= 4) return runZoom (File (String::fromUTF8 (argv[2])), File (String::fromUTF8 (argv[3])));
    if (mode == "check") return runCheck (File (argc > 2 ? String (argv[2]) : String ("preset_report.txt")));
    if (mode == "render" && argc >= 5)
    {
        StringArray ov; for (int i = 5; i < argc; ++i) ov.add (String::fromUTF8 (argv[i]));
        return runRender (String::fromUTF8 (argv[2]), File (String::fromUTF8 (argv[3])), File (String::fromUTF8 (argv[4])), ov);
    }
    if (mode == "snapshot" && argc >= 4)
        return runSnapshot (File (String::fromUTF8 (argv[2])), String::fromUTF8 (argv[3]), argc > 4 ? String (argv[4]).getFloatValue() : 1.0f,
                            argc > 5 ? String::fromUTF8 (argv[5]) : String(), argc > 6 ? String (argv[6]).getFloatValue() : 2.0f);
    std::printf ("usage: check <report> | render <preset> <in> <out> [id=v...] | snapshot <png> <query> [scale] [preset]\n");
    return 2;
}
