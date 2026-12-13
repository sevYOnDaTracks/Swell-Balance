#include "SpectrumGraph.h"

using namespace juce;

namespace
{
    constexpr double kMinHz = 20.0, kMaxHz = 20000.0;

    String hzString (double hz)
    {
        if (hz >= 1000.0) return String (hz / 1000.0, hz >= 10000.0 ? 1 : 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";
        return String (roundToInt (hz)) + " Hz";
    }
}

SpectrumGraph::SpectrumGraph (SwellBalanceProcessor& p) : proc (p)
{
    auto rp = [this] { repaint(); };
    auto& apvts = proc.apvts;
    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        pref.push_back (std::make_unique<Bound> (*apvts.getParameter (ids::regionPref (r)), rp));
        freq.push_back (std::make_unique<Bound> (*apvts.getParameter (ids::regionFreq (r)), rp));
        on.push_back (std::make_unique<Bound> (*apvts.getParameter (ids::regionOn (r)), rp));
    }
    rangeLo = std::make_unique<Bound> (*apvts.getParameter (ids::rangeLo), rp);
    rangeHi = std::make_unique<Bound> (*apvts.getParameter (ids::rangeHi), rp);
    amount  = std::make_unique<Bound> (*apvts.getParameter (ids::amount), rp);
    std::fill (dispLevel.begin(), dispLevel.end(), -120.0f);
    startTimerHz (30);
}

SpectrumGraph::~SpectrumGraph() { stopTimer(); }

void SpectrumGraph::resized() {}

//==============================================================================
// fixed insets: the frequency labels sit in the bottom strip, the plot uses everything else
Rectangle<float> SpectrumGraph::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (12.0f).withTrimmedRight (13.0f).withTrimmedTop (11.0f).withTrimmedBottom (33.0f);
}

float SpectrumGraph::xForHz (double hz) const
{
    const auto a = plotArea();
    return a.getX() + a.getWidth() * (float) (std::log (jlimit (kMinHz, kMaxHz, hz) / kMinHz) / std::log (kMaxHz / kMinHz));
}

double SpectrumGraph::hzForX (float x) const
{
    const auto a = plotArea();
    return kMinHz * std::pow (kMaxHz / kMinHz, jlimit (0.0, 1.0, (double) ((x - a.getX()) / a.getWidth())));
}

float SpectrumGraph::yForDb (double db) const
{
    const auto a = plotArea();
    return a.getCentreY() - (float) (db / kDbRange) * (a.getHeight() * 0.5f - 6.0f);
}

double SpectrumGraph::dbForY (float y) const
{
    const auto a = plotArea();
    return (double) (a.getCentreY() - y) / (a.getHeight() * 0.5f - 6.0f) * kDbRange;
}

Point<float> SpectrumGraph::nodePos (int r) const
{
    return { xForHz (freq[(size_t) r]->value), yForDb (pref[(size_t) r]->value * swell::mapping::prefDbPerUnit) };
}

//==============================================================================
void SpectrumGraph::timerCallback()
{
    const auto& sb = proc.getDisplayBalancer();
    numBands = sb.getNumBands();
    for (int k = 0; k < numBands; ++k)
    {
        bandHz[(size_t) k] = sb.getBandFrequency (k);
        const float g = sb.getDisplayGainDb (k), l = sb.getDisplayLevelDb (k);
        dispGain[(size_t) k] += (g - dispGain[(size_t) k]) * 0.45f;
        dispLevel[(size_t) k] += (jmax (-120.0f, l) - dispLevel[(size_t) k]) * 0.3f;
    }
    repaint();
}

//==============================================================================
namespace
{
    // smooth curve through the points (midpoint quadratic splines): no overshoot, no corners
    Path smoothPath (const std::vector<Point<float>>& pts)
    {
        Path p;
        if (pts.empty()) return p;
        p.startNewSubPath (pts.front());
        for (size_t i = 1; i + 1 < pts.size(); ++i)
            p.quadraticTo (pts[i], (pts[i] + pts[i + 1]) * 0.5f);
        p.lineTo (pts.back());
        return p;
    }

    String signedDb (double db)
    {
        const double r = std::round (db * 10.0) / 10.0;
        return (r > 0.0 ? "+" : (r < 0.0 ? String::fromUTF8 ("\xe2\x88\x92") : String())) + String (std::abs (r), 1) + " dB";
    }
}

void SpectrumGraph::paint (Graphics& g)
{
    const auto a = plotArea();

    // ---- plot background: slightly deeper navy than the window
    {
        ColourGradient bg (Colour (0xff0b1320), a.getX(), a.getY(), Colour (0xff080e17), a.getX(), a.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRect (a);
    }

    // ---- grid: same log mapping as the curve and the points
    const double labelled[] = { 50, 200, 1000, 5000 };
    const double faint[]    = { 100, 500, 2000, 10000 };
    g.setColour (Colours::white.withAlpha (0.035f));
    for (double hz : faint) g.drawVerticalLine (roundToInt (xForHz (hz)), a.getY(), a.getBottom());
    g.setColour (Colours::white.withAlpha (0.07f));
    for (double hz : labelled) g.drawVerticalLine (roundToInt (xForHz (hz)), a.getY(), a.getBottom());
    for (int db : { -6, 6 })
        g.drawHorizontalLine (roundToInt (yForDb (db)), a.getX(), a.getRight());

    // axis lines (left, bottom) and frequency labels, legible down to the 75 % zoom
    g.setColour (Colours::white.withAlpha (0.16f));
    g.drawVerticalLine (roundToInt (a.getX()), a.getY(), a.getBottom());
    g.drawVerticalLine (roundToInt (a.getRight()) - 1, a.getY(), a.getBottom());
    g.drawHorizontalLine (roundToInt (a.getBottom()), a.getX(), a.getRight());
    g.setFont (theme::font (13.0f));
    g.setColour (theme::textDim);
    for (double hz : labelled)
    {
        const float x = xForHz (hz);
        g.drawVerticalLine (roundToInt (x), a.getBottom(), a.getBottom() + 4.0f);
        const String lab = hz >= 1000 ? String (roundToInt (hz / 1000)) + "k" : String (roundToInt (hz));
        g.drawText (lab, Rectangle<float> (x - 24, a.getBottom() + 7, 48, 18), Justification::centred);
    }
    g.drawVerticalLine (roundToInt (a.getRight()) - 1, a.getBottom(), a.getBottom() + 4.0f);
    g.drawText ("20k", Rectangle<float> (a.getRight() - 34, a.getBottom() + 7, 48, 18), Justification::centred);

    Graphics::ScopedSaveState clipState (g);
    g.reduceClipRegion (a.toNearestInt());

    // ---- input spectrum: slate blue, filled from the bottom
    if (numBands > 2)
    {
        auto ySpec = [&] (float lvl)
        {
            // -96 dB .. about -38 dB per band fills the plot; louder material is eased in (soft ceiling) instead of clipping flat
            const float t = jmax (0.0f, (lvl + 96.0f) / 58.0f);
            const float f = t <= 0.75f ? t : 0.75f + 0.25f * (1.0f - std::exp (-(t - 0.75f) / 0.25f));
            return a.getBottom() - f * a.getHeight() * 0.92f;
        };
        std::vector<Point<float>> pts;
        pts.reserve ((size_t) numBands + 2);
        pts.push_back ({ a.getX(), ySpec (dispLevel[0]) });
        for (int k = 0; k < numBands; ++k)
            pts.push_back ({ xForHz (bandHz[(size_t) k]), ySpec (dispLevel[(size_t) k]) });
        pts.push_back ({ a.getRight(), ySpec (dispLevel[(size_t) (numBands - 1)]) });
        auto outline = smoothPath (pts);
        Path fill (outline);
        fill.lineTo (a.getRight(), a.getBottom() + 1);
        fill.lineTo (a.getX(), a.getBottom() + 1);
        fill.closeSubPath();
        ColourGradient sg (theme::slate.brighter (0.25f), 0, a.getY() + a.getHeight() * 0.1f,
                           theme::slate.darker (0.45f).withAlpha (0.7f), 0, a.getBottom(), false);
        g.setGradientFill (sg);
        g.fillPath (fill);
        g.setColour (Colour (0xff6d85a3).withAlpha (0.55f));
        g.strokePath (outline, PathStrokeType (1.0f));
    }

    // ---- outside the processed range: dimmed
    const float xLo = xForHz (rangeLo->value), xHi = xForHz (rangeHi->value);
    g.setColour (Colour (0xff050a10).withAlpha (0.55f));
    g.fillRect (Rectangle<float> (a.getX(), a.getY(), xLo - a.getX(), a.getHeight()));
    g.fillRect (Rectangle<float> (xHi, a.getY(), a.getRight() - xHi, a.getHeight()));

    // ---- 0 dB reference
    g.setColour (Colours::white.withAlpha (0.42f));
    g.drawHorizontalLine (roundToInt (yForDb (0.0)), a.getX(), a.getRight());

    // ---- correction really applied by the DSP: thin cyan line
    if (numBands > 2)
    {
        auto yC = [&] (float db) { return yForDb (jlimit (-kDbRange, kDbRange, (double) db)); };
        std::vector<Point<float>> pts;
        pts.reserve ((size_t) numBands + 2);
        pts.push_back ({ a.getX(), yC (dispGain[0]) });
        for (int k = 0; k < numBands; ++k)
            pts.push_back ({ xForHz (bandHz[(size_t) k]), yC (dispGain[(size_t) k]) });
        pts.push_back ({ a.getRight(), yC (dispGain[(size_t) (numBands - 1)]) });
        const auto curve = smoothPath (pts);
        g.setColour (theme::accent.withAlpha (0.16f));
        g.strokePath (curve, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (theme::accent);
        g.strokePath (curve, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // ---- range handles: discreet, brighter on hover / drag
    for (int i = 0; i < 2; ++i)
    {
        const float x = jlimit (a.getX() + 3.0f, a.getRight() - 3.0f, i == 0 ? xLo : xHi);
        const auto t = i == 0 ? Target::rangeLo : Target::rangeHi;
        const bool active = hover.t == t || drag.t == t;
        g.setColour (Colours::white.withAlpha (active ? 0.7f : 0.18f));
        g.drawLine (x, a.getY(), x, a.getBottom(), 1.0f);
        g.setColour (Colours::white.withAlpha (active ? 0.85f : 0.3f));
        g.fillRoundedRectangle (Rectangle<float> (5.0f, 22.0f).withCentre ({ x, a.getY() + 18.0f }), 2.5f);
    }

    // ---- the four points: white rings
    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        const auto pt = nodePos (r);
        const bool enabled = on[(size_t) r]->value > 0.5f;
        const bool active = (hover.t == Target::node && hover.index == r) || (drag.t == Target::node && drag.index == r);
        const float rad = active ? 8.5f : 7.0f;
        if (active)
        {
            g.setColour (theme::accent.withAlpha (0.22f));
            g.fillEllipse (pt.x - rad - 5, pt.y - rad - 5, (rad + 5) * 2, (rad + 5) * 2);
        }
        g.setColour (Colour (0xff0b1420));
        g.fillEllipse (pt.x - rad, pt.y - rad, rad * 2, rad * 2);
        g.setColour (Colours::white.withAlpha (enabled ? 0.95f : 0.35f));
        g.drawEllipse (pt.x - rad, pt.y - rad, rad * 2, rad * 2, 2.0f);
    }

    // ---- readout next to the pointed / dragged point: frequency and gain
    if (drag.t == Target::node || (drag.t == Target::none && hover.t == Target::node))
    {
        const int r = drag.t == Target::node ? drag.index : hover.index;
        drawTooltip (g, nodePos (r), hzString (freq[(size_t) r]->value) + String::fromUTF8 ("  \xc2\xb7  ")
                                         + signedDb (pref[(size_t) r]->value * swell::mapping::prefDbPerUnit),
                     theme::accent);
    }
    else if (drag.t == Target::rangeLo || drag.t == Target::rangeHi || hover.t == Target::rangeLo || hover.t == Target::rangeHi)
    {
        const bool lo = drag.t == Target::rangeLo || (drag.t == Target::none && hover.t == Target::rangeLo);
        drawTooltip (g, { lo ? xLo : xHi, a.getY() + 18.0f }, (lo ? swell::tr ("Range low", "Plage basse", "Rango bajo") : swell::tr ("Range high", "Plage haute", "Rango alto")) + String::fromUTF8 ("  \xc2\xb7  ")
                                                              + hzString (lo ? rangeLo->value : rangeHi->value),
                     theme::text);
    }
}

void SpectrumGraph::drawTooltip (Graphics& g, Point<float> anchor, const String& text, Colour c)
{
    // right beside the anchor (left of it near the right edge), vertically centred on it
    const auto a = plotArea();
    const auto f = theme::font (13.0f, true);
    const float w = (float) GlyphArrangement::getStringWidthInt (f, text) + 20.0f, h = 24.0f;
    auto box = Rectangle<float> (w, h).withPosition (anchor.x + 16.0f, anchor.y - h * 0.5f);
    if (box.getRight() > a.getRight() - 4.0f) box.setX (anchor.x - 16.0f - w);
    box.setY (jlimit (a.getY() + 4.0f, a.getBottom() - h - 4.0f, box.getY()));
    g.setColour (Colour (0xff111c2a).withAlpha (0.96f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (c.withAlpha (0.6f));
    g.drawRoundedRectangle (box.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (theme::text);
    g.setFont (f);
    g.drawText (text, box, Justification::centred);
}

//==============================================================================
SpectrumGraph::Hit SpectrumGraph::hitTarget (Point<float> p) const
{
    // nodes first (closest within 14 px), then the range handles
    int best = -1;
    float bestD = 14.0f;
    for (int r = 0; r < swell::kNumRegions; ++r)
    {
        const float d = nodePos (r).getDistanceFrom (p);
        if (d < bestD) { bestD = d; best = r; }
    }
    if (best >= 0) return { Target::node, best };
    const auto a = plotArea();
    if (p.y >= a.getY() && p.y <= a.getBottom())
    {
        if (std::abs (p.x - xForHz (rangeLo->value)) < 7.0f) return { Target::rangeLo, -1 };
        if (std::abs (p.x - xForHz (rangeHi->value)) < 7.0f) return { Target::rangeHi, -1 };
    }
    return {};
}

void SpectrumGraph::mouseMove (const MouseEvent& e)
{
    const auto h = hitTarget (e.position);
    if (h.t != hover.t || h.index != hover.index) { hover = h; repaint(); }
    setMouseCursor (h.t == Target::node ? MouseCursor::DraggingHandCursor
                                        : (h.t == Target::none ? MouseCursor::NormalCursor : MouseCursor::LeftRightResizeCursor));
}

void SpectrumGraph::mouseExit (const MouseEvent&) { hover = {}; repaint(); }

void SpectrumGraph::mouseDown (const MouseEvent& e)
{
    drag = hitTarget (e.position);
    lastMouse = e.position;
    if (drag.t == Target::node)
    {
        freq[(size_t) drag.index]->att.beginGesture();
        pref[(size_t) drag.index]->att.beginGesture();
        dragFx = freq[(size_t) drag.index]->value;
        dragFy = pref[(size_t) drag.index]->value;
    }
    else if (drag.t == Target::rangeLo) { rangeLo->att.beginGesture(); dragFx = rangeLo->value; }
    else if (drag.t == Target::rangeHi) { rangeHi->att.beginGesture(); dragFx = rangeHi->value; }
}

void SpectrumGraph::mouseDrag (const MouseEvent& e)
{
    const auto d = e.position - lastMouse;
    lastMouse = e.position;
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const auto a = plotArea();
    const double octPerPx = std::log2 (kMaxHz / kMinHz) / a.getWidth();
    const double dbPerPx = kDbRange / (a.getHeight() * 0.5 - 6.0);

    auto moveHz = [&] (Bound& b)
    {
        auto& rp = b.param;
        dragFx = (float) jlimit ((double) rp.getNormalisableRange().start, (double) rp.getNormalisableRange().end,
                                 dragFx * std::pow (2.0, d.x * octPerPx * fine));
        b.att.setValueAsPartOfGesture (dragFx);
    };

    if (drag.t == Target::node)
    {
        moveHz (*freq[(size_t) drag.index]);
        dragFy = jlimit (-10.0f, 10.0f, dragFy - (float) (d.y * dbPerPx * fine / swell::mapping::prefDbPerUnit));
        pref[(size_t) drag.index]->att.setValueAsPartOfGesture (dragFy);
    }
    else if (drag.t == Target::rangeLo) moveHz (*rangeLo);
    else if (drag.t == Target::rangeHi) moveHz (*rangeHi);
    repaint();
}

void SpectrumGraph::mouseUp (const MouseEvent&)
{
    if (drag.t == Target::node)
    {
        freq[(size_t) drag.index]->att.endGesture();
        pref[(size_t) drag.index]->att.endGesture();
    }
    else if (drag.t == Target::rangeLo) rangeLo->att.endGesture();
    else if (drag.t == Target::rangeHi) rangeHi->att.endGesture();
    drag = {};
    repaint();
}

void SpectrumGraph::mouseDoubleClick (const MouseEvent& e)
{
    const auto h = hitTarget (e.position);
    auto reset = [] (Bound& b) { b.att.setValueAsCompleteGesture (b.param.convertFrom0to1 (b.param.getDefaultValue())); };
    if (h.t == Target::node) { reset (*freq[(size_t) h.index]); reset (*pref[(size_t) h.index]); }
    else if (h.t == Target::rangeLo) reset (*rangeLo);
    else if (h.t == Target::rangeHi) reset (*rangeHi);
}
