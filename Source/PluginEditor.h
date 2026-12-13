#pragma once

#include "PluginProcessor.h"
#include "ui/Controls.h"
#include "ui/SpectrumGraph.h"
#include "ui/PresetBrowser.h"
#include "ui/UiPrefs.h"
#include "ui/Tutorial.h"

// Advanced controls ("•••"): an opaque panel over the graph. The controls are owned by BalanceContent.
class AdvancedPanel final : public juce::Component
{
public:
    std::function<void (juce::Graphics&)> painter;
    std::function<void()> onClose;
    void paint (juce::Graphics& g) override { if (painter) painter (g); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey && onClose) { onClose(); return true; }
        return false;
    }
};

// All children live in a fixed 1040 x 585 (16:9) design space that is scaled as a whole.
class BalanceContent final : public juce::Component, private juce::Timer
{
public:
    explicit BalanceContent (SwellBalanceProcessor&);
    ~BalanceContent() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kWidth = 1040, kHeight = 585;

private:
    void timerCallback() override;
    void showPresetMenu();   // toggles the preset browser
    void stepPreset (int delta);
    void savePresetDialog();
    void setupTutorial();
    void paintAdvanced (juce::Graphics&);
    void layoutAdvanced();

    SwellBalanceProcessor& proc;
    juce::Image logoMark;     // the S of the real Swell logo

    ChevronButton presetPrev { false }, presetNext { true };
    PresetSelector presetName;

    SpectrumGraph graph;

    ArcKnob amountKnob, attackKnob, releaseKnob, mixKnob;
    MoreButton moreButton;
    PowerButton powerButton;

    // advanced panel
    AdvancedPanel advanced;
    struct RegionStrip
    {
        std::unique_ptr<ParamToggle> on, solo;
        std::unique_ptr<ParamValueBox> pref, freq;
    };
    std::array<RegionStrip, swell::kNumRegions> regions;
    ParamValueBox squashBox, calBox;
    ParamToggle scToggle;
    ParamSegmented listenSeg;
    TextPill slotA { "A" }, slotB { "B" }, copyAB { "A > B" }, closeAdvanced { swell::tr ("Close", "Fermer", "Cerrar") };
    ParamSegmented qualitySeg, stereoSeg;
    ParamValueBox wetTrimBox, outputBox;

    GearButton gearButton;
    ZoomButton zoomButton;
    PresetBrowser browser;
    TutorialOverlay tutorial;
    int listenBeforeDeltaStep = -1;   // listen mode when the Delta step was entered
    std::unique_ptr<juce::AlertWindow> saveWindow;

public:
    PresetBrowser& getBrowser() { return browser; }   // UI snapshot / tests
    ZoomButton& getZoomButton() { return zoomButton; }
    GearButton& getGearButton() { return gearButton; }
    TutorialOverlay& getTutorial() { return tutorial; }
    juce::Component& getAmountKnob() { return amountKnob; }
    juce::Component& getPresetNamePill() { return presetName; }
    juce::Component& getListenSelector() { return listenSeg; }
    juce::Component& getGraph() { return graph; }
    juce::Component& getMoreButton() { return moreButton; }
    juce::Component& getPowerButton() { return powerButton; }
    AdvancedPanel& getAdvancedPanel() { return advanced; }
    juce::Rectangle<int> getDeltaSegmentBounds() const;   // content coordinates
    void setAdvancedVisible (bool);
    void togglePresetBrowser() { showPresetMenu(); }
};

class SwellBalanceEditor final : public juce::AudioProcessorEditor
{
public:
    explicit SwellBalanceEditor (SwellBalanceProcessor&);
    ~SwellBalanceEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    // Interface size: discrete zoom levels computed from the 1040 x 585 reference, so any sequence of
    // changes lands on the same pixel sizes. The preference is global (not stored in presets or sessions).
    static juce::Rectangle<int> sizeForZoom (int percent);
    void applyZoom (int percent);               // user choice: remembered once the host has applied it
    int getEffectiveZoom() const;               // level matching the editor's real size
    bool zoomFitsScreen (int percent) const;    // fits the user area of the display holding the plugin
    juce::PopupMenu buildZoomMenu() const;
    void showZoomMenu();
    juce::PopupMenu buildGearMenu() const;
    void showGearMenu();
    void replayTutorial();                      // gear menu: starts directly at step 1
    BalanceContent& getContent() { return content; }

private:
    juce::Rectangle<int> displayArea() const;
    void showHeaderMenu (juce::Component& button, bool& menuOpenFlag, juce::PopupMenu, int menuWidth, std::function<void (int)> onResult);

    SwellBalanceProcessor& proc;
    SwellLookAndFeel lnf;
    BalanceContent content;
    juce::TooltipWindow tooltips { this, 600 };
    int zoomToRemember = 0;
    juce::uint32 menuClosedAt = 0;
};
