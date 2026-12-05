#include "PluginEditor.h"
#include "BinaryData.h"
#include "presets/FactoryPresets.h"

using namespace juce;

namespace
{
    RangedAudioParameter& P (SwellBalanceProcessor& p, const String& id) { return *p.apvts.getParameter (id); }

    // design-space layout (1040 x 585), measured on the mockup
    constexpr int kHeaderH = 47, kBottomTop = 393;
    const Rectangle<int> kGraphBounds    { 18, 62, 1004, 324 };
    const Rectangle<int> kAdvancedBounds { 18, 56, 1004, 332 };
    constexpr int kStripX = 20, kStripW = 241, kStripY = 66;
}

//==============================================================================
BalanceContent::BalanceContent (SwellBalanceProcessor& p)
    : proc (p),
      graph (p),
      amountKnob (P (p, ids::amount), "AMOUNT", ArcKnob::Style::big),
      attackKnob (P (p, ids::attack), "ATTACK", ArcKnob::Style::small),
      releaseKnob (P (p, ids::release), "RELEASE", ArcKnob::Style::small),
      mixKnob (P (p, ids::mix), "MIX", ArcKnob::Style::small),
      powerButton (P (p, ids::bypass)),
      squashBox (P (p, ids::squash)),
      calBox (P (p, ids::squashCal)),
      scToggle (P (p, ids::sidechain), "External sidechain", theme::accent),
      listenSeg (P (p, ids::listen), { "Off", "Detector", "Delta" }, Colour (0xfff5c242)),
      qualitySeg (P (p, ids::quality), { "Low Latency", "Normal", "High" }, theme::text),
      stereoSeg (P (p, ids::stereo), { "Linked", "Independent" }, theme::text),
      wetTrimBox (P (p, ids::wetTrim)),
      outputBox (P (p, ids::output)),
      browser (p)
{
    // the real logo, S mark only (the wordmark would compete with "Balance")
    const auto logo = ImageCache::getFromMemory (BinaryData::swell_logo_png, BinaryData::swell_logo_pngSize);
    if (logo.isValid())
        logoMark = logo.getClippedImage ({ 0, 0, jmin (352, logo.getWidth()), logo.getHeight() });

    for (Component* c : { (Component*) &presetPrev, (Component*) &presetName, (Component*) &presetNext })
        addAndMakeVisible (c);
    presetName.onClick = [this] { showPresetMenu(); };
    presetPrev.onClick = [this] { stepPreset (-1); };
    presetNext.onClick = [this] { stepPreset (1); };

    addAndMakeVisible (graph);
    for (Component* c : { (Component*) &amountKnob, (Component*) &attackKnob, (Component*) &releaseKnob, (Component*) &mixKnob,
                          (Component*) &moreButton, (Component*) &powerButton })
        addAndMakeVisible (c);
    moreButton.onClick = [this] { setAdvancedVisible (! advanced.isVisible()); };

    // advanced panel: everything that is not on the main face
    addChildComponent (advanced);
    advanced.painter = [this] (Graphics& g) { paintAdvanced (g); };
    advanced.onClose = [this] { setAdvancedVisible (false); };
    advanced.setWantsKeyboardFocus (true);
    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        const Colour c (kRegions[(size_t) r].colour);
        auto& st = regions[(size_t) r];
        st.on = std::make_unique<ParamToggle> (P (p, ids::regionOn (r)), "", c, ParamToggle::Style::power);
        st.solo = std::make_unique<ParamToggle> (P (p, ids::regionSolo (r)), "S", c, ParamToggle::Style::solo);
        st.pref = std::make_unique<ParamValueBox> (P (p, ids::regionPref (r)), c);
        st.freq = std::make_unique<ParamValueBox> (P (p, ids::regionFreq (r)), c);
        for (Component* comp : { (Component*) st.on.get(), (Component*) st.solo.get(), (Component*) st.pref.get(), (Component*) st.freq.get() })
            advanced.addAndMakeVisible (comp);
    }
    for (Component* c : { (Component*) &squashBox, (Component*) &calBox, (Component*) &scToggle, (Component*) &listenSeg,
                          (Component*) &slotA, (Component*) &slotB, (Component*) &copyAB, (Component*) &closeAdvanced,
                          (Component*) &qualitySeg, (Component*) &stereoSeg, (Component*) &wetTrimBox, (Component*) &outputBox })
        advanced.addAndMakeVisible (c);
    slotA.onClick = [this] { proc.selectSlot (0); };
    slotB.onClick = [this] { proc.selectSlot (1); };
    copyAB.onClick = [this] { proc.copyAToB(); };
    closeAdvanced.onClick = [this] { setAdvancedVisible (false); };

    addAndMakeVisible (gearButton);
    addAndMakeVisible (zoomButton);
    addChildComponent (browser);
    addChildComponent (tutorial);
    browser.onClose = [this] { browser.setVisible (false); presetName.selected = false; presetName.repaint(); };
    browser.onSaveRequest = [this] { savePresetDialog(); };

    setupTutorial();
    setSize (kWidth, kHeight);
    startTimerHz (8);
    timerCallback();
}

BalanceContent::~BalanceContent() { stopTimer(); }

void BalanceContent::timerCallback()
{
    slotA.selected = proc.getCurrentSlot() == 0;
    slotB.selected = proc.getCurrentSlot() == 1;
    slotA.repaint(); slotB.repaint();
    presetName.setText (proc.getPresetName());
    if (advanced.isVisible()) advanced.repaint (0, 190, advanced.getWidth(), 30);   // sidechain hint
}

void BalanceContent::setAdvancedVisible (bool show)
{
    if (show == advanced.isVisible()) return;
    if (show && browser.isVisible()) browser.onClose();   // one overlay at a time
    advanced.setVisible (show);
    if (show) { advanced.toFront (false); advanced.grabKeyboardFocus(); }
    if (tutorial.isActive()) tutorial.toFront (false);
    moreButton.active = show;
    moreButton.repaint();
}

//==============================================================================
void BalanceContent::paint (Graphics& g)
{
    ColourGradient bg (Colour (0xff111b28), 0, 0, Colour (0xff0a111a), 0, (float) kHeight, false);
    g.setGradientFill (bg);
    g.fillAll();
    // faint light behind the Amount knob
    ColourGradient glow (Colours::white.withAlpha (0.035f), 247.0f, 470.0f, Colours::transparentWhite, 247.0f + 260.0f, 470.0f, true);
    g.setGradientFill (glow);
    g.fillRect (0, kBottomTop, kWidth, kHeight - kBottomTop);

    // header
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine (kHeaderH, 0, (float) kWidth);
    g.drawHorizontalLine (kBottomTop, 0, (float) kWidth);
    if (logoMark.isValid())
    {
        const float h = 23.0f, w = h * (float) logoMark.getWidth() / (float) logoMark.getHeight();
        g.setOpacity (0.95f);
        g.drawImage (logoMark, Rectangle<float> (28.0f, 12.0f, w, h), RectanglePlacement::stretchToFit);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.drawVerticalLine (65, 14.0f, 34.0f);
        g.setColour (theme::text);
        g.setFont (theme::font (21.0f));
        g.drawText ("Balance", Rectangle<float> (79.0f, 8.0f, 140.0f, 31.0f), Justification::centredLeft);
    }
    else
    {
        g.setColour (theme::text);
        g.setFont (theme::font (17.0f, true));
        g.drawText ("Swell Audio", 26, 8, 120, 31, Justification::centredLeft);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.drawVerticalLine (142, 14.0f, 34.0f);
        g.setColour (theme::text);
        g.setFont (theme::font (21.0f));
        g.drawText ("Balance", 154, 8, 140, 31, Justification::centredLeft);
    }
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawVerticalLine (981, 14.0f, 34.0f);

    // bottom dividers
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawVerticalLine (363, 440.0f, 500.0f);
    g.drawVerticalLine (799, 440.0f, 500.0f);
}

void BalanceContent::paintAdvanced (Graphics& g)
{
    const auto b = advanced.getLocalBounds().toFloat();
    g.setColour (Colour (0xff0e1724));
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);

    auto label = [&g] (const String& t, int x, int y, int w = 200)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::labelFont (11.5f));
        g.drawText (t, x, y, w, 14, Justification::centredLeft);
    };
    g.setColour (theme::text);
    g.setFont (theme::labelFont (13.0f));
    g.drawText ("ADVANCED", 20, 14, 200, 18, Justification::centredLeft);

    label ("BANDS", 20, 46);
    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        const int x = kStripX + r * kStripW;
        g.setColour (Colour (kRegions[(size_t) r].colour));
        g.fillEllipse ((float) x + 2, (float) kStripY + 3, 9, 9);
        g.setColour (theme::text.withAlpha (0.85f));
        g.setFont (theme::font (12.5f, true));
        g.drawText (String (r + 1) + "  " + String (kRegions[(size_t) r].name), x + 16, kStripY, 200, 15, Justification::centredLeft);
    }
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine (128, 20.0f, b.getWidth() - 20.0f);
    g.drawHorizontalLine (234, 20.0f, b.getWidth() - 20.0f);
    g.drawVerticalLine (228, 142.0f, 220.0f);
    g.drawVerticalLine (734, 142.0f, 220.0f);

    label ("SQUASH", 20, 142);
    label ("SQUASH CAL", 112, 142);
    label ("DETECTOR", 248, 142);
    label ("LISTEN", 424, 142);
    label ("A / B", 754, 142);
    const bool noSc = proc.apvts.getRawParameterValue (ids::sidechain)->load() > 0.5f && ! proc.isSidechainConnected();
    g.setColour (noSc ? Colour (0xfff5c242) : theme::textFaint);
    g.setFont (theme::font (12.0f));
    g.drawText (noSc ? "No sidechain input: the main input is analysed" : "Delta = output minus input, time-aligned",
                248, 200, 470, 16, Justification::centredLeft);

    label ("QUALITY", 20, 248);
    label ("STEREO", 290, 248);
    label ("WET TRIM", 490, 248);
    label ("OUTPUT", 600, 248);
}

void BalanceContent::layoutAdvanced()
{
    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        const int x = kStripX + r * kStripW, y = kStripY + 20;
        auto& st = regions[(size_t) r];
        st.on->setBounds (x, y + 1, 24, 24);
        st.solo->setBounds (x + 28, y + 1, 24, 24);
        st.pref->setBounds (x + 58, y, 70, 26);
        st.freq->setBounds (x + 134, y, 96, 26);
    }
    closeAdvanced.setBounds (advanced.getWidth() - 90, 10, 70, 26);
    squashBox.setBounds (20, 162, 80, 28);
    calBox.setBounds (112, 162, 90, 28);
    scToggle.setBounds (248, 162, 160, 28);
    listenSeg.setBounds (424, 161, 290, 30);
    slotA.setBounds (754, 162, 34, 28);
    slotB.setBounds (792, 162, 34, 28);
    copyAB.setBounds (830, 162, 64, 28);
    qualitySeg.setBounds (20, 268, 250, 28);
    stereoSeg.setBounds (290, 268, 180, 28);
    wetTrimBox.setBounds (490, 268, 90, 28);
    outputBox.setBounds (600, 268, 90, 28);
}

void BalanceContent::resized()
{
    presetPrev.setBounds (376, 9, 28, 28);
    presetName.setBounds (410, 11, 220, 25);
    presetNext.setBounds (636, 9, 28, 28);
    gearButton.setBounds (938, 9, 30, 30);   // settings, then interface size at the top right
    zoomButton.setBounds (993, 9, 30, 30);
    tutorial.setBounds (getLocalBounds());

    graph.setBounds (kGraphBounds);
    advanced.setBounds (kAdvancedBounds);
    layoutAdvanced();
    browser.setBounds (20, 54, 1000, 522);

    amountKnob.setBounds (167, 397, 160, 166);
    attackKnob.setBounds (399, 427, 96, 106);
    releaseKnob.setBounds (532, 427, 96, 106);
    mixKnob.setBounds (665, 427, 96, 106);
    moreButton.setBounds (854, 451, 42, 42);
    powerButton.setBounds (925, 448, 46, 46);
}

//==============================================================================
void BalanceContent::showPresetMenu()
{
    const bool show = ! browser.isVisible();
    if (show) { setAdvancedVisible (false); browser.refresh(); browser.toFront (true); }
    if (tutorial.isActive()) tutorial.toFront (false);   // tour bubble stays above the bank
    browser.setVisible (show);
    presetName.selected = show;
    presetName.repaint();
}

void BalanceContent::stepPreset (int delta)
{
    // order: factory bank, then user presets; the position follows the loaded preset name,
    // so stepping stays correct after browsing, session recall or host program changes
    const auto factory = proc.getFactoryPresetNames();
    const auto user = proc.getUserPresets();
    const int total = factory.size() + user.size();
    if (total == 0) return;
    int pos = factory.indexOf (proc.getPresetName());
    if (pos < 0)
        for (int i = 0; i < user.size(); ++i)
            if (user[i].getFileNameWithoutExtension() == proc.getPresetName()) pos = factory.size() + i;
    pos = pos < 0 ? (delta > 0 ? 0 : total - 1) : (pos + delta + total) % total;
    if (pos < factory.size()) proc.loadFactoryPreset (pos);
    else proc.loadUserPreset (user[pos - factory.size()]);
    if (browser.isVisible()) browser.refresh();
    timerCallback();
}

void BalanceContent::savePresetDialog()
{
    saveWindow = std::make_unique<AlertWindow> ("Save preset", "Name of the preset", MessageBoxIconType::NoIcon, this);
    saveWindow->addTextEditor ("name", proc.getPresetName() == "Init" ? "My preset" : proc.getPresetName());
    saveWindow->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    saveWindow->enterModalState (true, ModalCallbackFunction::create ([this] (int result)
    {
        if (result == 1 && saveWindow != nullptr)
            if (! proc.saveUserPreset (saveWindow->getTextEditorContents ("name")))
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Swell Balance", "The preset could not be saved.");
        saveWindow.reset();
        if (browser.isVisible()) browser.refresh();
        timerCallback();
    }), false);
}

//==============================================================================
Rectangle<int> BalanceContent::getDeltaSegmentBounds() const
{
    const auto b = listenSeg.getBounds() + advanced.getPosition();   // segments: Off | Detector | Delta
    return b.withTrimmedLeft (b.getWidth() * 2 / 3);
}

void BalanceContent::setupTutorial()
{
    using Step = TutorialOverlay::Step;
    using Side = TutorialOverlay::Side;
    using HL = std::vector<TutorialOverlay::Highlight>;
    std::vector<Step> steps;

    Step amount;
    amount.title = "Amount";
    amount.body = "Start playback of a vocal or an instrument in your DAW. Turn Amount down to zero, then bring it up slowly to hear the balancing.";
    amount.highlights = [this] { return HL { { amountKnob.getBounds().toFloat() } }; };
    amount.anchor = [this] { return amountKnob.getBounds(); };
    amount.side = Side::right;   // keeps the graph visible
    steps.push_back (amount);

    Step bands;
    bands.title = "The four bands";
    bands.body = "Drag point 2 up or down to lean the low mids, or sideways to move it. "
                 "Make a small change and listen to how the body of the voice changes.";
    bands.tip = [] { return String::fromUTF8 ("Double-click a point to reset it. Exact values are in the \xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2 panel."); };
    auto nodeArea = [this]
    {
        const auto c = graph.getBounds().getPosition().toFloat() + graph.getNodeCentre (1);
        return Rectangle<float> (28.0f, 28.0f).withCentre (c);
    };
    bands.highlights = [nodeArea] { return HL { { nodeArea(), true } }; };
    bands.anchor = [nodeArea] { return nodeArea().getSmallestIntegerContainer(); };
    bands.side = Side::below;
    steps.push_back (bands);

    Step delta;
    delta.title = "Delta listening";
    delta.body = String::fromUTF8 ("Open the \xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2 panel and turn on Delta to hear the difference between the processed signal and the input. "
                                   "Go back to Off to hear the full voice again.");
    delta.highlights = [this]
    {
        if (! advanced.isVisible()) return HL { { moreButton.getBounds().toFloat(), true } };
        return HL { { getDeltaSegmentBounds().toFloat() } };
    };
    delta.anchor = [this] { return advanced.isVisible() ? getDeltaSegmentBounds() : moreButton.getBounds(); };
    delta.side = Side::above;
    steps.push_back (delta);

    Step presets;
    presets.title = "Presets";
    presets.body = "Open the bank and pick a starting point for your track.";
    presets.tip = [] { return swell::presets::search ("SM7B").empty() ? String()
                                                                      : String ("Type SM7B in the search to find the settings made for this mic."); };
    presets.highlights = [this] { return HL { { presetName.getBounds().toFloat() } }; };
    presets.anchor = [this] { return presetName.getBounds(); };
    presets.dockArea = [this]
    {
        // bank open: sit in the free lower part of its detail panel, away from the list, search and buttons
        if (! browser.isVisible()) return Rectangle<int>();
        auto area = browser.getDetailArea().reduced (12);
        area.setTop (jmax (area.getY(), browser.getDetailTextBottom() + 8));   // below the description text
        return area.translated (browser.getX(), browser.getY());
    };
    presets.side = Side::below;
    steps.push_back (presets);

    tutorial.setSteps (std::move (steps));

    // Delta step: if the tour is left with Delta switched on during that step, restore the previous listen mode
    tutorial.onStepChanged = [this] (int oldStep, int newStep)
    {
        auto* listen = proc.apvts.getParameter (ids::listen);
        const int current = (int) std::lround (listen->convertFrom0to1 (listen->getValue()));
        if (newStep == 2 && oldStep != 2) listenBeforeDeltaStep = current;
        if (oldStep == 2 && newStep != 2)
        {
            if (current == 2 && listenBeforeDeltaStep >= 0 && listenBeforeDeltaStep != 2)
            {
                listen->beginChangeGesture();
                listen->setValueNotifyingHost (listen->convertTo0to1 ((float) listenBeforeDeltaStep));
                listen->endChangeGesture();
            }
            listenBeforeDeltaStep = -1;
        }
    };
    tutorial.onSkip = tutorial.onFinish = [] { swell::ui::saveTutorialDone (true); };
}

//==============================================================================
namespace
{
    constexpr int kHostChrome = 40;   // room left for the host window's title bar
    constexpr int kZoomMenuWidth = 108, kGearMenuWidth = 200;   // menu widths in unscaled menu pixels
    constexpr int kGearZoomBase = 100;                          // gear menu: "Interface size" item ids
}

SwellBalanceEditor::SwellBalanceEditor (SwellBalanceProcessor& p)
    : AudioProcessorEditor (p), proc (p), content (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    setResizable (false, false);   // size comes from the zoom menu only
    content.getZoomButton().onClick = [this] { showZoomMenu(); };
    content.getGearButton().onClick = [this] { showGearMenu(); };

    // last applied zoom; if it no longer fits this screen, open at the largest level that does (not remembered)
    int zoom = swell::ui::loadZoomPercent();
    if (! zoomFitsScreen (zoom))
    {
        zoom = swell::ui::kZoomLevels.front();
        for (int z : swell::ui::kZoomLevels)
            if (zoomFitsScreen (z)) zoom = z;
    }
    const auto r = sizeForZoom (zoom);
    setSize (r.getWidth(), r.getHeight());

    if (! swell::ui::loadTutorialDone())
        content.getTutorial().showWelcome();   // first opening only; "Skip" / "Finish" are remembered
}

SwellBalanceEditor::~SwellBalanceEditor()
{
    PopupMenu::dismissAllActiveMenus();
    setLookAndFeel (nullptr);
}

void SwellBalanceEditor::paint (Graphics& g) { g.fillAll (theme::bg); }

void SwellBalanceEditor::resized()
{
    const float scale = (float) getWidth() / (float) BalanceContent::kWidth;
    content.setTransform (AffineTransform::scale (scale));
    content.setBounds (0, 0, BalanceContent::kWidth, BalanceContent::kHeight);

    // remember a chosen zoom only once the editor really has that size (a host may refuse the resize)
    if (zoomToRemember != 0 && getLocalBounds() == sizeForZoom (zoomToRemember))
    {
        swell::ui::saveZoomPercent (zoomToRemember);
        zoomToRemember = 0;
    }
}

Rectangle<int> SwellBalanceEditor::sizeForZoom (int percent)
{
    return { roundToInt (BalanceContent::kWidth * percent / 100.0), roundToInt (BalanceContent::kHeight * percent / 100.0) };
}

void SwellBalanceEditor::applyZoom (int percent)
{
    const auto r = sizeForZoom (percent);
    zoomToRemember = percent;
    setSize (r.getWidth(), r.getHeight());
    if (getLocalBounds() != r) zoomToRemember = 0;   // refused synchronously: keep the previous preference
}

int SwellBalanceEditor::getEffectiveZoom() const
{
    int best = swell::ui::kDefaultZoom, bestDist = std::numeric_limits<int>::max();
    for (int z : swell::ui::kZoomLevels)
    {
        const int d = std::abs (sizeForZoom (z).getWidth() - getWidth());
        if (d < bestDist) { best = z; bestDist = d; }
    }
    return best;
}

Rectangle<int> SwellBalanceEditor::displayArea() const
{
    const auto& displays = Desktop::getInstance().getDisplays();
    const Displays::Display* d = isShowing() ? displays.getDisplayForRect (getScreenBounds()) : nullptr;
    if (d == nullptr) d = displays.getDisplayForPoint (Desktop::getMousePosition());
    if (d == nullptr) d = displays.getPrimaryDisplay();
    return d != nullptr ? d->userArea : Rectangle<int> (0, 0, 100000, 100000);
}

bool SwellBalanceEditor::zoomFitsScreen (int percent) const
{
    const auto r = sizeForZoom (percent);
    const auto area = displayArea();
    return r.getWidth() <= area.getWidth() && r.getHeight() + kHostChrome <= area.getHeight();
}

PopupMenu SwellBalanceEditor::buildZoomMenu() const
{
    PopupMenu m;
    m.setLookAndFeel (const_cast<SwellLookAndFeel*> (&lnf));   // a top-level popup does not inherit the editor's look
    const int active = getEffectiveZoom();
    for (size_t i = 0; i < swell::ui::kZoomLevels.size(); ++i)
    {
        const int z = swell::ui::kZoomLevels[i];
        m.addItem (PopupMenu::Item (String (z) + " %")
                       .setID ((int) i + 1)
                       .setTicked (z == active)                              // tick = real size, not the hovered row
                       .setEnabled (z == active || zoomFitsScreen (z)));     // too big for this screen: greyed out
    }
    return m;
}

void SwellBalanceEditor::showHeaderMenu (Component& button, bool& menuOpenFlag, PopupMenu menu, int menuWidth, std::function<void (int)> onResult)
{
    // a click on the button while its menu is open closes it instead of reopening it
    if (Time::getMillisecondCounter() - menuClosedAt < 250) return;

    const auto b = button.getScreenBounds();
    const float s = Component::getApproximateScaleFactorForComponent (&button);
    const int w = roundToInt ((float) menuWidth * s);

    // anchored under the button, right edges aligned; JUCE keeps the menu inside the display
    const auto options = PopupMenu::Options()
                             .withTargetComponent (&button)
                             .withTargetScreenArea ({ b.getRight() - w, b.getY(), w, b.getHeight() })
                             .withMinimumWidth (menuWidth)
                             .withMaximumNumColumns (1)
                             .withStandardItemHeight (28)
                             .withPreferredPopupDirection (PopupMenu::Options::PopupDirection::downwards);

    menuOpenFlag = true;
    button.repaint();
    menu.showMenuAsync (options, [safe = Component::SafePointer<SwellBalanceEditor> (this), btn = Component::SafePointer<Component> (&button),
                                  flag = &menuOpenFlag, onResult] (int result)
    {
        if (safe == nullptr) return;
        *flag = false;
        if (btn != nullptr) btn->repaint();
        safe->menuClosedAt = Time::getMillisecondCounter();
        onResult (result);
    });
}

PopupMenu SwellBalanceEditor::buildGearMenu() const
{
    PopupMenu m;
    m.setLookAndFeel (const_cast<SwellLookAndFeel*> (&lnf));
    m.addSectionHeader ("Swell Balance v" JucePlugin_VersionString);
    m.addItem (PopupMenu::Item ("Replay tutorial").setID (1));
    m.addSeparator();
    PopupMenu size = buildZoomMenu();   // same levels, ticks and screen limits as the zoom button
    PopupMenu sub;
    sub.setLookAndFeel (const_cast<SwellLookAndFeel*> (&lnf));
    for (PopupMenu::MenuItemIterator it (size); it.next();)
    {
        auto item = it.getItem();
        item.itemID += kGearZoomBase;
        sub.addItem (item);
    }
    m.addSubMenu ("Interface size", sub);
    return m;
}

void SwellBalanceEditor::showGearMenu()
{
    auto& button = content.getGearButton();
    showHeaderMenu (button, button.menuOpen, buildGearMenu(), kGearMenuWidth, [safe = Component::SafePointer<SwellBalanceEditor> (this)] (int result)
    {
        if (safe == nullptr) return;
        if (result == 1) safe->replayTutorial();
        if (isPositiveAndNotGreaterThan (result - kGearZoomBase, (int) swell::ui::kZoomLevels.size()) && result > kGearZoomBase)
            safe->applyZoom (swell::ui::kZoomLevels[(size_t) (result - kGearZoomBase - 1)]);
    });
}

void SwellBalanceEditor::replayTutorial() { content.getTutorial().start (0); }

void SwellBalanceEditor::showZoomMenu()
{
    auto& button = content.getZoomButton();
    showHeaderMenu (button, button.menuOpen, buildZoomMenu(), kZoomMenuWidth, [safe = Component::SafePointer<SwellBalanceEditor> (this)] (int result)
    {
        if (safe != nullptr && isPositiveAndNotGreaterThan (result, (int) swell::ui::kZoomLevels.size()))
            safe->applyZoom (swell::ui::kZoomLevels[(size_t) result - 1]);
    });
}
