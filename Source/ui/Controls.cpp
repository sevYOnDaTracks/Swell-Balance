#include "Controls.h"

using namespace juce;

//==============================================================================
SwellLookAndFeel::SwellLookAndFeel()
{
    setColour (PopupMenu::backgroundColourId, theme::panelHi);
    setColour (PopupMenu::textColourId, theme::text);
    setColour (PopupMenu::highlightedBackgroundColourId, theme::accent);
    setColour (PopupMenu::highlightedTextColourId, theme::bg);
    setColour (PopupMenu::headerTextColourId, theme::textDim);
    setColour (TextEditor::backgroundColourId, theme::well);
    setColour (TextEditor::textColourId, theme::text);
    setColour (TextEditor::highlightColourId, theme::accent.withAlpha (0.4f));
    setColour (TextEditor::outlineColourId, theme::accent);
    setColour (TextEditor::focusedOutlineColourId, theme::accent);
    setColour (CaretComponent::caretColourId, theme::text);
    setColour (AlertWindow::backgroundColourId, theme::panel);
    setColour (AlertWindow::textColourId, theme::text);
    setColour (TextButton::buttonColourId, theme::panelHi);
    setColour (TextButton::textColourOffId, theme::text);
    setColour (TooltipWindow::backgroundColourId, theme::panelHi);
    setColour (TooltipWindow::textColourId, theme::text);
    setColour (TooltipWindow::outlineColourId, theme::gridHi);
}

void SwellLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (theme::panelHi);
    g.setColour (theme::gridHi);
    g.drawRect (0, 0, w, h);
}

void SwellLookAndFeel::drawPopupMenuItem (Graphics& g, const Rectangle<int>& area, bool isSeparator, bool isActive,
                                          bool isHighlighted, bool isTicked, bool hasSubMenu, const String& text,
                                          const String& shortcutKeyText, const Drawable* icon, const Colour* textColour)
{
    if (isSeparator || hasSubMenu || icon != nullptr || shortcutKeyText.isNotEmpty())
    {
        LookAndFeel_V4::drawPopupMenuItem (g, area, isSeparator, isActive, isHighlighted, isTicked, hasSubMenu,
                                           text, shortcutKeyText, icon, textColour);
        return;
    }

    const bool hot = isHighlighted && isActive;   // only the pointed row is coloured
    if (hot)
    {
        g.setColour (theme::accent);
        g.fillRoundedRectangle (area.toFloat().reduced (3.0f, 1.5f), 4.0f);
    }

    const auto tickArea = area.withWidth (area.getHeight()).toFloat();
    if (isTicked)
    {
        const auto c = tickArea.getCentre();
        const float u = (float) area.getHeight() * 0.13f;
        Path tick;
        tick.startNewSubPath (c.x - 1.7f * u, c.y + 0.1f * u);
        tick.lineTo (c.x - 0.5f * u, c.y + 1.3f * u);
        tick.lineTo (c.x + 1.8f * u, c.y - 1.3f * u);
        g.setColour (hot ? theme::bg : theme::accent);
        g.strokePath (tick, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    g.setColour (! isActive ? theme::textFaint : (hot ? theme::bg : theme::text));
    g.setFont (getPopupMenuFont());
    g.drawText (text, area.withTrimmedLeft (area.getHeight()).withTrimmedRight (12), Justification::centredLeft, true);
}

//==============================================================================
ParamDragComponent::ParamDragComponent (RangedAudioParameter& p)
    : param (p),
      attachment (p, [this] (float v) { value = v; repaint(); })
{
    attachment.sendInitialUpdate();
    setRepaintsOnMouseActivity (true);
}

void ParamDragComponent::mouseDown (const MouseEvent& e)
{
    dragging = true;
    moved = false;
    lastY = e.getPosition().y;
    dragNorm = getNormValue();
}

void ParamDragComponent::mouseDrag (const MouseEvent& e)
{
    const int dy = lastY - e.getPosition().y;
    lastY = e.getPosition().y;
    if (dy == 0) return;
    if (! gestureOpen) { attachment.beginGesture(); gestureOpen = true; }
    moved = true;
    const float sens = e.mods.isShiftDown() ? pixelsForFullRange * 6.0f : pixelsForFullRange;   // Shift = fine
    dragNorm = jlimit (0.0f, 1.0f, dragNorm + (float) dy / sens);
    attachment.setValueAsPartOfGesture (param.convertFrom0to1 (dragNorm));
}

void ParamDragComponent::mouseUp (const MouseEvent& e)
{
    if (gestureOpen) { attachment.endGesture(); gestureOpen = false; }
    dragging = false;
    if (! moved && e.mouseWasClicked() && e.getNumberOfClicks() == 1)
        clickedWithoutDrag();
    repaint();
}

void ParamDragComponent::mouseDoubleClick (const MouseEvent&)
{
    attachment.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
}

void ParamDragComponent::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const float step = (e.mods.isShiftDown() ? 0.002f : 0.02f) * (w.deltaY >= 0 ? 1.0f : -1.0f) * (w.isReversed ? -1.0f : 1.0f);
    if (std::abs (w.deltaY) < 1.0e-4f) return;
    attachment.setValueAsCompleteGesture (param.convertFrom0to1 (jlimit (0.0f, 1.0f, getNormValue() + step)));
}

//==============================================================================
ParamKnob::ParamKnob (RangedAudioParameter& p, Colour a, bool bi)
    : ParamDragComponent (p), accent (a), bipolar (bi)
{
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void ParamKnob::paint (Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float size = jmin (bounds.getWidth(), bounds.getHeight());
    const auto c = bounds.getCentre();
    const float rOuter = size * 0.5f - 2.0f;
    const float rTrack = rOuter - size * 0.08f;
    const float rBody = rTrack - size * 0.09f;
    const float a0 = MathConstants<float>::pi * -0.75f, a1 = MathConstants<float>::pi * 0.75f;
    const float norm = getNormValue();
    const float av = a0 + norm * (a1 - a0);

    // graduations
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (float) i / 10.0f * (a1 - a0);
        const bool major = i == 0 || i == 5 || i == 10;
        const float r1 = rOuter, r2 = rOuter - (major ? size * 0.06f : size * 0.035f);
        g.setColour (major ? theme::textDim : theme::textFaint);
        g.drawLine (c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), c.x + r2 * std::sin (a), c.y - r2 * std::cos (a), major ? 1.6f : 1.0f);
    }

    // track + value arc
    const float thick = jmax (3.0f, size * 0.055f);
    Path track;
    track.addCentredArc (c.x, c.y, rTrack, rTrack, 0.0f, a0, a1, true);
    g.setColour (theme::well);
    g.strokePath (track, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

    Path arc;
    const float from = bipolar ? 0.0f : a0;
    arc.addCentredArc (c.x, c.y, rTrack, rTrack, 0.0f, jmin (from, av), jmax (from, av), true);
    g.setColour (accent);
    g.strokePath (arc, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

    // body
    ColourGradient body (Colour (0xff3a3f46), c.x, c.y - rBody, Colour (0xff202328), c.x, c.y + rBody, false);
    g.setGradientFill (body);
    g.fillEllipse (c.x - rBody, c.y - rBody, rBody * 2, rBody * 2);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - rBody, c.y - rBody, rBody * 2, rBody * 2, 1.0f);
    g.setColour (Colours::white.withAlpha (isMouseOverOrDragging() ? 0.12f : 0.06f));
    g.drawEllipse (c.x - rBody + 1, c.y - rBody + 1, rBody * 2 - 2, rBody * 2 - 2, 1.0f);

    // pointer
    const float p1 = rBody * 0.35f, p2 = rBody * 0.86f;
    g.setColour (theme::text);
    g.drawLine (c.x + p1 * std::sin (av), c.y - p1 * std::cos (av), c.x + p2 * std::sin (av), c.y - p2 * std::cos (av), jmax (2.0f, size * 0.03f));
}

//==============================================================================
ParamValueBox::ParamValueBox (RangedAudioParameter& p, Colour a)
    : ParamDragComponent (p), accent (a)
{
    setMouseCursor (MouseCursor::UpDownResizeCursor);
    pixelsForFullRange = 300.0f;
}

void ParamValueBox::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (isMouseOverOrDragging() ? theme::panelHi.brighter (0.06f) : theme::panelHi);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (isDragging() ? accent : theme::grid);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    if (editor == nullptr)
    {
        g.setColour (theme::text);
        g.setFont (theme::font (fontSize));
        g.drawFittedText (param.getText (getNormValue(), 32), getLocalBounds().reduced (4, 0), Justification::centred, 1);
    }
}

void ParamValueBox::resized()
{
    if (editor) editor->setBounds (getLocalBounds().reduced (2));
}

void ParamValueBox::clickedWithoutDrag()
{
    startTimer (MouseEvent::getDoubleClickTimeout() + 20);   // wait: a double-click resets instead
}

void ParamValueBox::mouseDoubleClick (const MouseEvent& e)
{
    stopTimer();
    ParamDragComponent::mouseDoubleClick (e);
}

void ParamValueBox::timerCallback()
{
    stopTimer();
    showEditor();
}

void ParamValueBox::showEditor()
{
    editor = std::make_unique<TextEditor>();
    editor->setJustification (Justification::centred);
    editor->setFont (theme::font (fontSize));
    editor->setText (param.getText (getNormValue(), 32).upToFirstOccurrenceOf (" ", false, false), false);
    editor->setSelectAllWhenFocused (true);
    addAndMakeVisible (*editor);
    resized();
    editor->grabKeyboardFocus();
    auto commit = [this] (bool apply)
    {
        if (editor == nullptr) return;
        if (apply)
        {
            const float norm = param.getValueForText (editor->getText());
            param.beginChangeGesture();
            param.setValueNotifyingHost (jlimit (0.0f, 1.0f, norm));
            param.endChangeGesture();
        }
        auto* ed = editor.release();
        MessageManager::callAsync ([ed] { delete ed; });
        repaint();
    };
    editor->onReturnKey = [commit] { commit (true); };
    editor->onEscapeKey = [commit] { commit (false); };
    editor->onFocusLost = [commit] { commit (true); };
}

//==============================================================================
ParamToggle::ParamToggle (RangedAudioParameter& p, String l, Colour a, Style s)
    : param (p), label (std::move (l)), accent (a), style (s),
      attachment (p, [this] (float v) { value = v; repaint(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void ParamToggle::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = isOn();
    const bool hover = isMouseOver();

    if (style == Style::power)
    {
        const float s = jmin (r.getWidth(), r.getHeight());
        auto c = r.withSizeKeepingCentre (s, s);
        g.setColour (on ? accent : theme::panelHi);
        g.fillEllipse (c);
        g.setColour (on ? theme::bg : (hover ? theme::text : theme::textDim));
        Path p;
        const float rr = s * 0.24f;
        p.addCentredArc (c.getCentreX(), c.getCentreY(), rr, rr, 0.0f, 0.6f, MathConstants<float>::twoPi - 0.6f, true);
        g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.drawLine (c.getCentreX(), c.getCentreY() - rr * 1.25f, c.getCentreX(), c.getCentreY() - rr * 0.2f, 1.6f);
        return;
    }

    g.setColour (on ? accent.withAlpha (style == Style::solo ? 0.9f : 0.85f) : (hover ? theme::panelHi.brighter (0.08f) : theme::panelHi));
    g.fillRoundedRectangle (r, style == Style::solo ? jmin (r.getWidth(), r.getHeight()) * 0.5f : 5.0f);
    if (! on)
    {
        g.setColour (theme::grid);
        g.drawRoundedRectangle (r, style == Style::solo ? jmin (r.getWidth(), r.getHeight()) * 0.5f : 5.0f, 1.0f);
    }
    g.setColour (on ? theme::bg : (hover ? theme::text : theme::textDim));
    g.setFont (theme::font (style == Style::solo ? 11.0f : 13.0f, true));
    g.drawFittedText (label, getLocalBounds().reduced (3, 0), Justification::centred, 1);
}

void ParamToggle::mouseUp (const MouseEvent& e)
{
    if (e.mouseWasClicked())
        attachment.setValueAsCompleteGesture (isOn() ? 0.0f : 1.0f);
}

//==============================================================================
ParamSegmented::ParamSegmented (RangedAudioParameter& p, StringArray l, Colour a)
    : param (p), labels (std::move (l)), accent (a),
      attachment (p, [this] (float v) { value = v; repaint(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void ParamSegmented::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (theme::panelHi);
    g.fillRoundedRectangle (r, 5.0f);
    const int n = labels.size();
    const float w = r.getWidth() / (float) n;
    const int sel = roundToInt (value);
    for (int i = 0; i < n; ++i)
    {
        auto cell = Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight());
        if (i == sel)
        {
            g.setColour (i == 0 ? theme::gridHi : accent);
            g.fillRoundedRectangle (cell.reduced (2.0f), 4.0f);
        }
        g.setColour (i == sel ? (i == 0 ? theme::text : theme::bg) : theme::textDim);
        g.setFont (theme::font (12.5f, true));
        g.drawFittedText (labels[i], cell.toNearestInt(), Justification::centred, 1);
    }
}

void ParamSegmented::mouseUp (const MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    const int n = labels.size();
    const int idx = jlimit (0, n - 1, (int) ((float) e.x / (float) getWidth() * (float) n));
    attachment.setValueAsCompleteGesture ((float) idx);
}

//==============================================================================
void TextPill::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (selected ? theme::text : (isMouseOver() ? theme::panelHi.brighter (0.08f) : theme::panelHi));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (selected ? theme::bg : (isMouseOver() ? theme::text : theme::textDim));
    g.setFont (theme::font (13.0f, true));
    g.drawFittedText (text, getLocalBounds().reduced (8, 0), justification, 1);
}

//==============================================================================
namespace
{
    Colour headerIconColour (const Component& c, bool open)
    {
        return open ? theme::accent : (c.isMouseOver() ? theme::text : theme::textDim);
    }
}

void ZoomButton::paint (Graphics& g)
{
    // four corner brackets (mockup); no box, the icon alone lights up
    const auto c = getLocalBounds().toFloat().getCentre();
    const float a = 7.5f, l = 4.2f;
    Path p;
    for (int sx : { -1, 1 })
        for (int sy : { -1, 1 })
        {
            const Point<float> corner (c.x + (float) sx * a, c.y + (float) sy * a);
            p.startNewSubPath (corner.x, corner.y - (float) sy * l);
            p.lineTo (corner);
            p.lineTo (corner.x - (float) sx * l, corner.y);
        }
    g.setColour (headerIconColour (*this, menuOpen));
    g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::mitered, PathStrokeType::square));
}

//==============================================================================
void GearButton::paint (Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const int teeth = 8;
    const float ro = 9.2f, ri = 7.0f;
    Path gear;
    for (int i = 0; i < teeth * 4; ++i)
    {
        const float a = MathConstants<float>::twoPi * ((float) i - 0.5f) / (float) (teeth * 4);
        const float rad = (i % 4 == 0 || i % 4 == 1) ? ro : ri;
        const auto pt = c.getPointOnCircumference (rad, a);
        if (i == 0) gear.startNewSubPath (pt); else gear.lineTo (pt);
    }
    gear.closeSubPath();
    g.setColour (headerIconColour (*this, menuOpen));
    g.strokePath (gear, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
    g.drawEllipse (c.x - 3.0f, c.y - 3.0f, 6.0f, 6.0f, 1.4f);
}

//==============================================================================
namespace
{
    constexpr float kArcStart = MathConstants<float>::pi * -0.75f, kArcEnd = MathConstants<float>::pi * 0.75f;
    constexpr int kKnobLabelH = 16;
}

ArcKnob::ArcKnob (RangedAudioParameter& p, String l, Style s)
    : ParamDragComponent (p), label (std::move (l)), style (s)
{
    setMouseCursor (MouseCursor::UpDownResizeCursor);
    pixelsForFullRange = s == Style::big ? 260.0f : 200.0f;
}

Rectangle<float> ArcKnob::getCircle() const
{
    const float d = jmin ((float) getWidth(), (float) getHeight() - (float) kKnobLabelH - 6.0f);
    return Rectangle<float> (d, d).withCentre ({ (float) getWidth() * 0.5f, d * 0.5f });
}

bool ArcKnob::hitTest (int x, int y)
{
    return getCircle().expanded (4.0f).contains ((float) x, (float) y) || y > getHeight() - kKnobLabelH - 4;
}

String ArcKnob::getValueText() const
{
    const auto t = param.getText (getNormValue(), 32);
    // "5.0  52 ms" -> "52 ms": the time is what Attack / Release mean to the ear
    return t.contains ("  ") ? t.fromLastOccurrenceOf ("  ", false, false) : t;
}

bool ArcKnob::isShowingValue() const { return style == Style::big || isMouseOverOrDragging(); }

void ArcKnob::paint (Graphics& g)
{
    const auto circle = getCircle();
    const auto c = circle.getCentre();
    const float norm = getNormValue();
    const float av = kArcStart + norm * (kArcEnd - kArcStart);
    const bool hot = isMouseOverOrDragging();

    if (style == Style::big)
    {
        const float R = circle.getWidth() * 0.5f;
        // soft shadow + bezel
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillEllipse (circle.translated (0.0f, 4.0f).reduced (2.0f));
        ColourGradient bezel (Colour (0xff1f2b3a), c.x, c.y - R, Colour (0xff070c13), c.x, c.y + R, false);
        g.setGradientFill (bezel);
        g.fillEllipse (circle.reduced (1.0f));
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawEllipse (circle.reduced (1.5f), 1.0f);

        const float rArc = R - 9.0f;
        Path track;
        track.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, kArcStart, kArcEnd, true);
        g.setColour (Colour (0xff0a121c));
        g.strokePath (track, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));

        Path arc;
        arc.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, kArcStart, av, true);
        g.setColour (theme::accent.withAlpha (0.18f));
        g.strokePath (arc, PathStrokeType (9.0f, PathStrokeType::curved, PathStrokeType::rounded));   // glow
        g.setColour (theme::accent);
        g.strokePath (arc, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));

        // brushed body
        const float rb = rArc - 9.0f;
        ColourGradient body (Colour (0xff2a3644), c.x - rb * 0.6f, c.y - rb, Colour (0xff0b121b), c.x + rb * 0.4f, c.y + rb, false);
        g.setGradientFill (body);
        g.fillEllipse (c.x - rb, c.y - rb, rb * 2, rb * 2);
        g.setColour (Colours::white.withAlpha (hot ? 0.16f : 0.09f));
        g.drawEllipse (c.x - rb + 0.5f, c.y - rb + 0.5f, rb * 2 - 1, rb * 2 - 1, 1.0f);

        // pointer: short cyan tick at the end of the arc
        g.setColour (theme::accent);
        g.drawLine (c.x + (rArc + 2.0f) * std::sin (av), c.y - (rArc + 2.0f) * std::cos (av),
                    c.x + (rArc - 11.0f) * std::sin (av), c.y - (rArc - 11.0f) * std::cos (av), 2.2f);

        g.setColour (theme::text);
        g.setFont (theme::font (30.0f));
        g.drawText (getValueText(), circle.withSizeKeepingCentre (rb * 2, 40.0f), Justification::centred);
    }
    else
    {
        const float rArc = circle.getWidth() * 0.5f - 4.0f;
        Path track;
        track.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, kArcStart, kArcEnd, true);
        g.setColour (hot ? Colour (0xff3a4758) : Colour (0xff2e3a4a));
        g.strokePath (track, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));

        Path arc;
        arc.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, kArcStart, av, true);
        g.setColour (hot ? theme::accent : Colour (0xff9aa6b4));
        g.strokePath (arc, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));

        g.setColour (hot ? theme::accent : theme::text);
        g.drawLine (c.x + (rArc + 3.0f) * std::sin (av), c.y - (rArc + 3.0f) * std::cos (av),
                    c.x + (rArc - 7.0f) * std::sin (av), c.y - (rArc - 7.0f) * std::cos (av), 2.0f);

        if (isShowingValue())
        {
            g.setColour (theme::text);
            g.setFont (theme::font (13.5f));
            g.drawFittedText (getValueText(), circle.reduced (12.0f).toNearestInt(), Justification::centred, 1);
        }
    }

    g.setColour (hot ? theme::text : theme::textDim);
    g.setFont (theme::labelFont (style == Style::big ? 13.0f : 12.5f));
    g.drawText (label, Rectangle<float> (-20.0f, (float) getHeight() - (float) kKnobLabelH, (float) getWidth() + 40.0f, (float) kKnobLabelH),
                Justification::centred, false);
}

//==============================================================================
void RoundButton::paintDisc (Graphics& g, Colour ring, float ringAlpha)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const float s = jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (s, s);
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillEllipse (r.translated (0.0f, 2.0f));
    ColourGradient body (Colour (0xff1a2534), r.getCentreX(), r.getY(), Colour (0xff0c131c), r.getCentreX(), r.getBottom(), false);
    g.setGradientFill (body);
    g.fillEllipse (r);
    g.setColour (ring.withAlpha (ringAlpha));
    g.drawEllipse (r.reduced (0.5f), 1.0f);
}

void MoreButton::paint (Graphics& g)
{
    const bool hot = isMouseOver();
    paintDisc (g, active ? theme::accent : Colours::white, active ? 0.7f : (hot ? 0.16f : 0.08f));
    const auto c = getLocalBounds().toFloat().getCentre();
    g.setColour (active ? theme::accent : (hot ? theme::text : theme::text.withAlpha (0.8f)));
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (c.x + (float) i * 6.0f - 1.6f, c.y - 1.6f, 3.2f, 3.2f);
}

PowerButton::PowerButton (RangedAudioParameter& p)
    : attachment (p, [this] (float v) { bypassValue = v; repaint(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
    setTooltip ("Bypass");
    onClick = [this] { attachment.setValueAsCompleteGesture (bypassValue > 0.5f ? 0.0f : 1.0f); };
}

void PowerButton::paint (Graphics& g)
{
    const bool on = isProcessing(), hot = isMouseOver();
    const auto c = getLocalBounds().toFloat().getCentre();
    if (on)
    {
        const float rr = (float) jmin (getWidth(), getHeight()) * 0.5f - 2.0f;
        g.setColour (theme::accent.withAlpha (0.10f));
        g.fillEllipse (c.x - rr - 1, c.y - rr - 1, rr * 2 + 2, rr * 2 + 2);
    }
    paintDisc (g, on ? theme::accent : Colours::white, on ? (hot ? 0.75f : 0.5f) : (hot ? 0.16f : 0.08f));
    const float rr = 7.5f;
    Path p;
    p.addCentredArc (c.x, c.y + 0.5f, rr, rr, 0.0f, 0.65f, MathConstants<float>::twoPi - 0.65f, true);
    p.startNewSubPath (c.x, c.y - rr - 1.5f);
    p.lineTo (c.x, c.y - 1.5f);
    g.setColour (on ? theme::accent : (hot ? theme::text : theme::textDim));
    g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

//==============================================================================
void PresetSelector::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool hot = isMouseOver() || selected;
    g.setColour (hot ? Colour (0xff142030) : Colour (0xff0f1925));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (selected ? theme::accent.withAlpha (0.7f) : Colours::white.withAlpha (hot ? 0.22f : 0.14f));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);

    // chevron
    const float cx = r.getRight() - 15.0f, cy = r.getCentreY();
    Path ch;
    ch.startNewSubPath (cx - 4.0f, cy - 2.0f);
    ch.lineTo (cx, cy + 2.0f);
    ch.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (hot ? theme::text : theme::textDim);
    g.strokePath (ch, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (theme::text);
    g.setFont (theme::font (14.0f));
    g.drawFittedText (text, getLocalBounds().withTrimmedLeft (14).withTrimmedRight (30), Justification::centred, 1, 0.85f);
}

void ChevronButton::paint (Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float s = right ? 1.0f : -1.0f;
    Path ch;
    ch.startNewSubPath (c.x - 2.5f * s, c.y - 5.5f);
    ch.lineTo (c.x + 2.5f * s, c.y);
    ch.lineTo (c.x - 2.5f * s, c.y + 5.5f);
    g.setColour (isMouseOver() ? theme::accent : theme::text.withAlpha (0.85f));
    g.strokePath (ch, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}
