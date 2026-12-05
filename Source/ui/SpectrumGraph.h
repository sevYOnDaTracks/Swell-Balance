// Swell Balance — main graph: applied correction (dB) on a log-frequency axis,
// four region nodes (x = frequency, y = tonal preference) and two range handles.
#pragma once

#include "Controls.h"
#include "../PluginProcessor.h"

class SpectrumGraph final : public juce::Component, private juce::Timer
{
public:
    explicit SpectrumGraph (SwellBalanceProcessor&);
    ~SpectrumGraph() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    juce::Point<float> getNodeCentre (int region) const { return nodePos (region); }   // local coordinates

private:
    void timerCallback() override;

    struct Bound
    {
        Bound (juce::RangedAudioParameter& p, std::function<void()> onChange)
            : param (p), att (p, [this, onChange] (float v) { value = v; if (onChange) onChange(); }) { att.sendInitialUpdate(); }
        juce::RangedAudioParameter& param;
        float value = 0.0f;
        juce::ParameterAttachment att;
    };

    enum class Target { none, node, rangeLo, rangeHi };
    struct Hit { Target t = Target::none; int index = -1; };

    juce::Rectangle<float> plotArea() const;
    float xForHz (double hz) const;
    double hzForX (float x) const;
    float yForDb (double db) const;
    double dbForY (float y) const;
    juce::Point<float> nodePos (int r) const;
    Hit hitTarget (juce::Point<float>) const;
    void drawTooltip (juce::Graphics&, juce::Point<float> anchor, const juce::String& text, juce::Colour c);

    SwellBalanceProcessor& proc;
    std::vector<std::unique_ptr<Bound>> pref, freq, on;
    std::unique_ptr<Bound> rangeLo, rangeHi, amount;

    std::array<float, swell::kMaxBands> dispGain {}, dispLevel {};
    std::array<double, swell::kMaxBands> bandHz {};
    int numBands = 0;

    Hit hover, drag;
    float dragFx = 0, dragFy = 0;   // fractional (normalised) values during a drag
    juce::Point<float> lastMouse;
    static constexpr double kDbRange = 12.0;
};
