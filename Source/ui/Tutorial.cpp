#include "Tutorial.h"

using namespace juce;

namespace
{
constexpr int kBubbleW = 300, kPad = 14, kGap = 14, kMargin = 8, kButtonH = 26;

float layoutHeight (const String& text, const Font& f, Colour c, float width)
{
    if (text.isEmpty()) return 0.0f;
    AttributedString as;
    as.append (text, f, c);
    as.setLineSpacing (2.0f);
    as.setWordWrap (AttributedString::byWord);
    TextLayout tl;
    tl.createLayout (as, width);
    return std::ceil (tl.getHeight());
}

void drawLayout (Graphics& g, const String& text, const Font& f, Colour c, Rectangle<float> area)
{
    AttributedString as;
    as.append (text, f, c);
    as.setLineSpacing (2.0f);
    as.setWordWrap (AttributedString::byWord);
    TextLayout tl;
    tl.createLayout (as, area.getWidth());
    tl.draw (g, area);
}

const Font titleFont() { return theme::font (11.5f, true); }
const Font bodyFont()  { return theme::font (13.5f); }
const Font tipFont()   { return theme::font (12.5f); }

void paintPanel (Graphics& g, Rectangle<float> r)
{
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 9.0f);
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (theme::accent.withAlpha (0.55f));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
}
}

//==============================================================================
class TutorialOverlay::Bubble final : public Component
{
public:
    Bubble()
    {
        for (auto* b : { &back, &next, &quit }) addAndMakeVisible (*b);
        back.setComponentID ("Back"); next.setComponentID ("Next"); quit.setComponentID ("Quit");
        next.selected = true;   // primary action
    }

    void setContent (int index, int count, const String& t, const String& b, const String& tp)
    {
        progress = String (index + 1) + "/" + String (count);
        title = t; body = b; tip = tp;
        back.setVisible (index > 0);
        next.setText (index == count - 1 ? swell::tr ("Finish", "Terminer", "Terminar") : swell::tr ("Next", "Suivant", "Siguiente"));
        next.setComponentID (index == count - 1 ? "Finish" : "Next");
        setSize (kBubbleW, preferredHeight());
        repaint();
    }

    int preferredHeight() const
    {
        const float w = (float) (kBubbleW - 2 * kPad);
        float h = (float) kPad + 16.0f + 6.0f + layoutHeight (body, bodyFont(), theme::text, w);
        if (tip.isNotEmpty()) h += 8.0f + layoutHeight (tip, tipFont(), theme::textDim, w);
        return (int) h + 12 + kButtonH + kPad;
    }

    String getText() const { return progress + " " + title + "\n" + body + (tip.isNotEmpty() ? "\n" + tip : String()); }

    void paint (Graphics& g) override
    {
        paintPanel (g, getLocalBounds().toFloat());
        auto area = getLocalBounds().reduced (kPad).toFloat();
        auto head = area.removeFromTop (16.0f);
        g.setFont (titleFont());
        g.setColour (theme::accent);
        g.drawText (progress, head.removeFromLeft (34.0f), Justification::centredLeft);
        g.setColour (theme::text);
        g.drawText (title.toUpperCase(), head, Justification::centredLeft, true);
        area.removeFromTop (6.0f);
        const float bh = layoutHeight (body, bodyFont(), theme::text, area.getWidth());
        drawLayout (g, body, bodyFont(), theme::text, area.removeFromTop (bh));
        if (tip.isNotEmpty())
        {
            area.removeFromTop (8.0f);
            const float th = layoutHeight (tip, tipFont(), theme::textDim, area.getWidth());
            auto tipArea = area.removeFromTop (th);
            g.setColour (theme::accent.withAlpha (0.8f));
            g.fillRoundedRectangle (tipArea.withWidth (2.0f).translated (-7.0f, 0.0f), 1.0f);
            drawLayout (g, tip, tipFont(), theme::textDim.brighter (0.25f), tipArea);
        }
    }

    void resized() override
    {
        auto row = getLocalBounds().reduced (kPad).removeFromBottom (kButtonH);
        back.setBounds (row.removeFromLeft (72));
        next.setBounds (row.removeFromRight (86));
        row.removeFromRight (6);
        quit.setBounds (row.removeFromRight (72));
    }

    // displayed text is translated; the component ID keeps the English key (findButton)
    TextPill back { swell::tr ("Back", "Retour", "Atrás") }, next { swell::tr ("Next", "Suivant", "Siguiente") },
             quit { swell::tr ("Quit", "Quitter", "Salir") };

private:
    String progress, title, body, tip;
};

//==============================================================================
class TutorialOverlay::Card final : public Component
{
public:
    Card()
    {
        for (auto* b : { &start, &skip }) addAndMakeVisible (*b);
        start.setComponentID ("Start"); skip.setComponentID ("Skip");
        start.selected = true;
        setSize (360, 132);
    }

    void paint (Graphics& g) override
    {
        paintPanel (g, getLocalBounds().toFloat());
        auto area = getLocalBounds().reduced (18).toFloat();
        g.setFont (theme::font (16.0f, true));
        g.setColour (theme::text);
        g.drawText (swell::tr ("Welcome to Swell Balance.", "Bienvenue dans Swell Balance.", "Bienvenido a Swell Balance."), area.removeFromTop (22.0f), Justification::centredLeft);
        area.removeFromTop (4.0f);
        drawLayout (g, swell::tr ("Learn how to balance your first track in four steps.",
                                  "Apprends à équilibrer ta première piste en quatre étapes.",
                                  "Aprende a equilibrar tu primera pista en cuatro pasos."), bodyFont(), theme::textDim.brighter (0.3f),
                    area.removeFromTop (40.0f));
    }

    void resized() override
    {
        auto row = getLocalBounds().reduced (18).removeFromBottom (kButtonH);
        start.setBounds (row.removeFromRight (92));
        row.removeFromRight (6);
        skip.setBounds (row.removeFromRight (70));
    }

    TextPill start { swell::tr ("Start", "Commencer", "Empezar") }, skip { swell::tr ("Skip", "Passer", "Omitir") };
};

//==============================================================================
TutorialOverlay::TutorialOverlay()
    : bubble (std::make_unique<Bubble>()), card (std::make_unique<Card>())
{
    setInterceptsMouseClicks (false, true);   // clicks go through to the plugin, except on the bubble / card
    addChildComponent (*bubble);
    addChildComponent (*card);

    bubble->back.onClick = [this] { goTo (step - 1); };
    bubble->next.onClick = [this]
    {
        if (step >= (int) steps.size() - 1) { goTo (kClosed); if (onFinish) onFinish(); }
        else goTo (step + 1);
    };
    bubble->quit.onClick = [this] { goTo (kClosed); if (onQuit) onQuit(); };
    card->start.onClick = [this] { goTo (0); };
    card->skip.onClick  = [this] { goTo (kClosed); if (onSkip) onSkip(); };
    setVisible (false);
}

TutorialOverlay::~TutorialOverlay() { stopTimer(); }

void TutorialOverlay::setSteps (std::vector<Step> s) { steps = std::move (s); }

void TutorialOverlay::showWelcome() { goTo (kWelcome); }
void TutorialOverlay::start (int i) { goTo (jlimit (0, (int) steps.size() - 1, i)); }

void TutorialOverlay::close() { goTo (kClosed); }

void TutorialOverlay::goTo (int newStep)
{
    const int old = step;
    step = newStep;
    if (old != newStep && onStepChanged) onStepChanged (old, newStep);

    if (step == kClosed) { stopTimer(); setVisible (false); return; }

    setVisible (true);
    toFront (false);
    card->setVisible (step == kWelcome);
    bubble->setVisible (step >= 0);
    if (step >= 0)
    {
        const auto& s = steps[(size_t) step];
        bubble->setContent (step, (int) steps.size(), s.title, s.body, s.tip ? s.tip() : String());
    }
    lastAnchor = {};
    relayout();
    startTimerHz (20);
}

void TutorialOverlay::relayout()
{
    if (step == kWelcome)
    {
        card->setCentrePosition (getLocalBounds().getCentre());
        lastHighlights.clear();
        repaint();
        return;
    }
    if (step < 0) return;

    const auto& s = steps[(size_t) step];
    lastHighlights = s.highlights ? s.highlights() : std::vector<Highlight>();
    const auto anchor = s.anchor ? s.anchor() : Rectangle<int>();
    const auto dock = s.dockArea ? s.dockArea() : Rectangle<int>();
    const auto bounds = getLocalBounds().reduced (kMargin);
    const int w = bubble->getWidth(), h = bubble->getHeight();

    Rectangle<int> r;
    docked = ! dock.isEmpty();
    if (docked)
    {
        r = Rectangle<int> (w, h).withPosition (dock.getRight() - w, dock.getBottom() - h);
    }
    else
    {
        auto place = [&] (Side side)
        {
            switch (side)
            {
                case Side::right: return Rectangle<int> (anchor.getRight() + kGap, anchor.getCentreY() - h / 2, w, h);
                case Side::left:  return Rectangle<int> (anchor.getX() - kGap - w, anchor.getCentreY() - h / 2, w, h);
                case Side::above: return Rectangle<int> (anchor.getCentreX() - w / 2, anchor.getY() - kGap - h, w, h);
                case Side::below: default: return Rectangle<int> (anchor.getCentreX() - w / 2, anchor.getBottom() + kGap, w, h);
            }
        };
        const Side order[] { s.side, Side::below, Side::right, Side::above, Side::left };
        bool found = false;
        for (auto side : order)
        {
            // slide along the anchor edge to stay inside, then accept if it no longer covers the anchor
            auto c = place (side).constrainedWithin (bounds);
            if (! c.intersects (anchor)) { r = c; placedSide = side; found = true; break; }
        }
        if (! found) { r = place (s.side).constrainedWithin (bounds); placedSide = s.side; }
    }
    lastAnchor = anchor;
    bubble->setBounds (r);
    repaint();
}

void TutorialOverlay::timerCallback()
{
    if (step < 0) return;
    const auto& s = steps[(size_t) step];
    const auto anchor = s.anchor ? s.anchor() : Rectangle<int>();
    const auto dock = s.dockArea ? s.dockArea() : Rectangle<int>();
    const auto hl = s.highlights ? s.highlights() : std::vector<Highlight>();
    bool changed = anchor != lastAnchor || docked != ! dock.isEmpty() || hl.size() != lastHighlights.size();
    for (size_t i = 0; ! changed && i < hl.size(); ++i)
        changed = hl[i].area != lastHighlights[i].area;
    if (changed) relayout();
    if (! isOnDesktop() && getParentComponent() != nullptr && getParentComponent()->getIndexOfChildComponent (this)
                                                               != getParentComponent()->getNumChildComponents() - 1)
        toFront (false);   // stay above the preset bank and other overlays
}

void TutorialOverlay::paint (Graphics& g)
{
    if (step < 0) return;
    for (auto& h : lastHighlights)
    {
        const auto r = h.area.expanded (3.0f);
        g.setColour (theme::accent.withAlpha (0.18f));
        if (h.round) g.drawEllipse (r.expanded (2.0f), 5.0f);
        else         g.drawRoundedRectangle (r.expanded (2.0f), 8.0f, 5.0f);
        g.setColour (theme::accent);
        if (h.round) g.drawEllipse (r, 2.0f);
        else         g.drawRoundedRectangle (r, 6.0f, 2.0f);
    }

    // pointer from the bubble towards its anchor
    if (! docked && bubble->isVisible() && ! lastAnchor.isEmpty())
    {
        const auto b = bubble->getBounds().toFloat();
        const auto a = lastAnchor.toFloat();
        Path tri;
        const float s = 8.0f;
        switch (placedSide)
        {
            case Side::right: { const float y = jlimit (b.getY() + 14, b.getBottom() - 14, a.getCentreY());
                                tri.addTriangle (b.getX() + 1, y - s, b.getX() + 1, y + s, b.getX() - s, y); break; }
            case Side::left:  { const float y = jlimit (b.getY() + 14, b.getBottom() - 14, a.getCentreY());
                                tri.addTriangle (b.getRight() - 1, y - s, b.getRight() - 1, y + s, b.getRight() + s, y); break; }
            case Side::above: { const float x = jlimit (b.getX() + 14, b.getRight() - 14, a.getCentreX());
                                tri.addTriangle (x - s, b.getBottom() - 1, x + s, b.getBottom() - 1, x, b.getBottom() + s); break; }
            case Side::below: { const float x = jlimit (b.getX() + 14, b.getRight() - 14, a.getCentreX());
                                tri.addTriangle (x - s, b.getY() + 1, x + s, b.getY() + 1, x, b.getY() - s); break; }
        }
        g.setColour (theme::panelHi);
        g.fillPath (tri);
        g.setColour (theme::accent.withAlpha (0.55f));
        g.strokePath (tri, PathStrokeType (1.0f));
    }
}

Rectangle<int> TutorialOverlay::getBubbleBounds() const { return bubble->isVisible() ? bubble->getBounds() : Rectangle<int>(); }
Rectangle<int> TutorialOverlay::getCardBounds() const   { return card->isVisible() ? card->getBounds() : Rectangle<int>(); }
std::vector<TutorialOverlay::Highlight> TutorialOverlay::getCurrentHighlights() const { return lastHighlights; }
String TutorialOverlay::getBubbleText() const { return bubble->isVisible() ? bubble->getText() : String(); }

TextPill* TutorialOverlay::findButton (const String& label)
{
    for (auto* b : { &bubble->back, &bubble->next, &bubble->quit, &card->start, &card->skip })
        if (b->getComponentID() == label && b->isShowing()) return b;   // English key, whatever the language
    return nullptr;
}
