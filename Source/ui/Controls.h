// Swell Balance — graphite theme and parameter-bound controls
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../SwellLang.h"

namespace theme
{
    // navy palette (mockup v2): deep blue background, slate spectrum, cyan for what the DSP really does
    const juce::Colour bg        { 0xff0d1520 };
    const juce::Colour panel     { 0xff121c29 };
    const juce::Colour panelHi   { 0xff1a2636 };
    const juce::Colour well      { 0xff09101a };
    const juce::Colour grid      { 0xff1d2a3a };
    const juce::Colour gridHi    { 0xff2c3b4f };
    const juce::Colour text      { 0xffe3e8ee };
    const juce::Colour textDim   { 0xff8e9aa8 };
    const juce::Colour textFaint { 0xff5d6a7a };
    const juce::Colour accent    { 0xff2ad4c8 };   // cyan: applied correction, active state
    const juce::Colour slate     { 0xff3f5470 };   // spectrum
    const juce::Colour brand     { 0xffec2c6e };   // Swell pink (kept for warnings / identity accents)

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }
    // letter-spaced caps for section labels (AMOUNT, ATTACK...)
    inline juce::Font labelFont (float size = 12.0f)
    {
        return juce::Font (juce::FontOptions (size, juce::Font::plain).withKerningFactor (0.22f));
    }
}

//==============================================================================
class SwellLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SwellLookAndFeel();
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon, const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override { return theme::font (14.0f); }
};

//==============================================================================
// Shared drag behaviour: vertical drag, Shift = fine, double-click = default, wheel.
class ParamDragComponent : public juce::Component
{
public:
    explicit ParamDragComponent (juce::RangedAudioParameter& p);
    ~ParamDragComponent() override = default;

    float getNormValue() const noexcept { return param.convertTo0to1 (value); }
    float getPlainValue() const noexcept { return value; }
    juce::RangedAudioParameter& getParam() noexcept { return param; }

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }

protected:
    virtual void clickedWithoutDrag() {}
    bool isDragging() const noexcept { return dragging; }

    juce::RangedAudioParameter& param;
    float value = 0.0f;
    float pixelsForFullRange = 220.0f;

private:
    juce::ParameterAttachment attachment;
    float dragNorm = 0.0f;
    int lastY = 0;
    bool dragging = false, moved = false, gestureOpen = false;
};

//==============================================================================
class ParamKnob final : public ParamDragComponent
{
public:
    ParamKnob (juce::RangedAudioParameter& p, juce::Colour accent, bool bipolar = false);
    void paint (juce::Graphics&) override;

private:
    juce::Colour accent;
    bool bipolar;
};

//==============================================================================
// Numeric box: drag like a knob, click to type a value, double-click resets.
class ParamValueBox final : public ParamDragComponent, private juce::Timer
{
public:
    ParamValueBox (juce::RangedAudioParameter& p, juce::Colour accent = theme::textDim);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setFontSize (float s) { fontSize = s; repaint(); }

private:
    void clickedWithoutDrag() override;
    void timerCallback() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void showEditor();

    juce::Colour accent;
    float fontSize = 14.0f;
    std::unique_ptr<juce::TextEditor> editor;
};

//==============================================================================
class ParamToggle final : public juce::Component
{
public:
    enum class Style { pill, power, solo };
    ParamToggle (juce::RangedAudioParameter& p, juce::String label, juce::Colour accent, Style s = Style::pill);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    bool isOn() const noexcept { return value > 0.5f; }

private:
    juce::RangedAudioParameter& param;
    juce::String label;
    juce::Colour accent;
    Style style;
    float value = 0.0f;
    juce::ParameterAttachment attachment;
};

//==============================================================================
// Choice parameter shown as segmented buttons.
class ParamSegmented final : public juce::Component
{
public:
    ParamSegmented (juce::RangedAudioParameter& p, juce::StringArray labels, juce::Colour accent);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::RangedAudioParameter& param;
    juce::StringArray labels;
    juce::Colour accent;
    float value = 0.0f;
    juce::ParameterAttachment attachment;
};

//==============================================================================
class TextPill final : public juce::Component
{
public:
    explicit TextPill (juce::String t) : text (std::move (t)) {}
    std::function<void()> onClick;
    bool selected = false;
    void setText (const juce::String& t) { text = t; repaint(); }
    const juce::String& getText() const noexcept { return text; }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    juce::Justification justification = juce::Justification::centred;

private:
    juce::String text;
};

//==============================================================================
// Header icon button: four corner brackets, opens the interface size menu.
class ZoomButton final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ZoomButton() { setTooltip (swell::tr ("Interface size", "Taille de l’interface", "Tamaño de la interfaz")); }
    std::function<void()> onClick;
    bool menuOpen = false;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
};

//==============================================================================
// Header gear button: settings menu.
class GearButton final : public juce::Component, public juce::SettableTooltipClient
{
public:
    GearButton() { setTooltip (swell::tr ("Settings", "Réglages", "Ajustes")); }
    std::function<void()> onClick;
    bool menuOpen = false;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
};

//==============================================================================
// Arc knob (mockup v2): thin arc, value in the centre. The big style always shows its value,
// the small style shows it on hover and while adjusting. The label sits under the circle.
class ArcKnob final : public ParamDragComponent, public juce::SettableTooltipClient
{
public:
    enum class Style { big, small };
    ArcKnob (juce::RangedAudioParameter& p, juce::String label, Style s);
    void paint (juce::Graphics&) override;
    juce::Rectangle<float> getCircle() const;
    bool hitTest (int x, int y) override;
    juce::String getValueText() const;     // what the centre shows
    bool isShowingValue() const;           // small style: hover or drag

private:
    juce::String label;
    Style style;
};

//==============================================================================
// Round header-free buttons of the bottom bar.
class RoundButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onClick;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
protected:
    void paintDisc (juce::Graphics&, juce::Colour ring, float ringAlpha);
};

class MoreButton final : public RoundButton   // "•••": advanced controls
{
public:
    MoreButton() { setTooltip (swell::tr ("Advanced controls", "Réglages avancés", "Controles avanzados")); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    bool active = false;
    void paint (juce::Graphics&) override;
};

class PowerButton final : public RoundButton   // drives the bypass parameter: lit = processing
{
public:
    explicit PowerButton (juce::RangedAudioParameter& bypass);
    void paint (juce::Graphics&) override;
    bool isProcessing() const noexcept { return bypassValue < 0.5f; }
private:
    float bypassValue = 0.0f;
    juce::ParameterAttachment attachment;
};

//==============================================================================
// Header preset selector: name + down chevron in a thin box; the arrows step through the bank.
class PresetSelector final : public juce::Component
{
public:
    std::function<void()> onClick;
    bool selected = false;
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    const juce::String& getText() const noexcept { return text; }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
private:
    juce::String text { "Init" };
};

class ChevronButton final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ChevronButton (bool pointsRight) : right (pointsRight)
    {
        setTooltip (right ? swell::tr ("Next preset", "Preset suivant", "Preset siguiente")
                          : swell::tr ("Previous preset", "Preset précédent", "Preset anterior"));
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    std::function<void()> onClick;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
private:
    bool right;
};
