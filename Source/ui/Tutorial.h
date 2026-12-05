// Swell Balance — first-run guided tour: small bubbles anchored to the real controls.
// The overlay never intercepts clicks itself: only the bubble / welcome card do, so the plugin
// stays fully usable (and the host keeps playing) while the tour is open. It never touches
// parameters or presets; step side effects are left to the owner through onStepChanged.
#pragma once

#include "Controls.h"

class TutorialOverlay final : public juce::Component, private juce::Timer
{
public:
    enum class Side { right, left, above, below };
    struct Highlight { juce::Rectangle<float> area; bool round = false; };

    struct Step
    {
        juce::String title, body;
        std::function<juce::String()> tip;                       // optional, evaluated when shown
        std::function<std::vector<Highlight>()> highlights;      // overlay coordinates
        std::function<juce::Rectangle<int>()> anchor;            // what the bubble points at
        std::function<juce::Rectangle<int>()> dockArea;          // optional: non-empty = place the bubble in this area instead
        Side side = Side::right;
    };

    TutorialOverlay();
    ~TutorialOverlay() override;

    void setSteps (std::vector<Step>);
    void showWelcome();
    void start (int stepIndex = 0);
    void close();                                    // no callback, no preference

    static constexpr int kWelcome = -1, kClosed = -2;
    int getStepIndex() const noexcept { return step; }
    bool isActive() const noexcept { return step != kClosed; }

    std::function<void (int oldStep, int newStep)> onStepChanged;   // newStep == kClosed when the tour ends
    std::function<void()> onSkip, onFinish, onQuit;

    // layout / tests
    juce::Rectangle<int> getBubbleBounds() const;
    juce::Rectangle<int> getCardBounds() const;
    std::vector<Highlight> getCurrentHighlights() const;
    juce::String getBubbleText() const;               // progress + title + body + tip
    TextPill* findButton (const juce::String& label);
    void relayout();

    void paint (juce::Graphics&) override;
    void resized() override { relayout(); }

private:
    class Bubble;
    class Card;
    void timerCallback() override;
    void goTo (int newStep);

    std::vector<Step> steps;
    int step = kClosed;
    std::unique_ptr<Bubble> bubble;
    std::unique_ptr<Card> card;
    std::vector<Highlight> lastHighlights;
    juce::Rectangle<int> lastAnchor;
    Side placedSide = Side::right;
    bool docked = false;
};
