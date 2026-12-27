#include "PluginEditor.h"

#include <cmath>

namespace aod
{

namespace
{
constexpr float kDesignWidth  = 1040.0f;
constexpr float kDesignHeight = 670.0f;
constexpr float kDesignAspectRatio = kDesignWidth / kDesignHeight;
constexpr int   kMinimumWidth  = 780;
constexpr int   kMinimumHeight = 502;
constexpr int   kMaximumWidth  = 2080;
constexpr int   kMaximumHeight = 1340;

class DeckLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    juce::Font getComboBoxFont (juce::ComboBox&) override
    {
        return makeFont (theme::type::caption, true);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (theme::space::s8, 1,
                         juce::jmax (1, box.getWidth() - 24),
                         juce::jmax (1, box.getHeight() - 2));
        label.setFont (getComboBoxFont (box));
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool,
                       int, int, int, int, juce::ComboBox& box) override
    {
        const auto bounds = juce::Rectangle<float> (0.0f, 0.0f,
                                                    static_cast<float> (width),
                                                    static_cast<float> (height)).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (bounds, theme::radius::sm);
        g.setColour (juce::Colour (0x26000000));
        g.drawHorizontalLine (1, bounds.getX() + 4.0f, bounds.getRight() - 4.0f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (bounds, theme::radius::sm, 1.0f);

        const float cx = static_cast<float> (width) - 12.0f;
        const float cy = static_cast<float> (height) * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath (cx - 3.2f, cy - 1.5f);
        arrow.lineTo (cx, cy + 2.2f);
        arrow.lineTo (cx + 3.2f, cy - 1.5f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        g.strokePath (arrow, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour&, bool isHighlighted, bool isDown) override
    {
        const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        const auto fill = isDown          ? theme::mintDeep.withAlpha (0.60f)
                        : isHighlighted   ? juce::Colour (0xff1d3447)
                                          : juce::Colour (0xff142331);
        g.setColour (fill);
        g.fillRoundedRectangle (bounds, theme::radius::sm);
        g.setColour (juce::Colour (0x1cffffff));
        g.drawHorizontalLine (1, bounds.getX() + 4.0f, bounds.getRight() - 4.0f);
        g.setColour (isHighlighted ? theme::mint : theme::panelEdgeHi);
        g.drawRoundedRectangle (bounds, theme::radius::sm, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override
    {
        return makeFont (theme::type::label, true);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool, bool) override
    {
        g.setFont (makeFont (theme::type::label, true));
        g.setColour (theme::ink);
        g.drawFittedText (button.getButtonText(),
                          button.getLocalBounds().reduced (4, 1),
                          juce::Justification::centred, 1, 0.85f);
    }

    void drawTextEditorOutline (juce::Graphics& g, int width, int height,
                                juce::TextEditor& editor) override
    {
        const auto bounds = juce::Rectangle<float> (0.0f, 0.0f,
                                                    static_cast<float> (width),
                                                    static_cast<float> (height)).reduced (0.5f);
        g.setColour (editor.hasKeyboardFocus (true) ? theme::mint : theme::panelEdge);
        g.drawRoundedRectangle (bounds, theme::radius::sm, 1.0f);
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height,
                        bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                        bool isMouseOver, bool isMouseDown) override
    {
        if (thumbSize <= 0)
            return;

        const auto thumb = isScrollbarVertical
            ? juce::Rectangle<float> (static_cast<float> (x) + 2.0f,
                                      static_cast<float> (thumbStartPosition),
                                      juce::jmax (3.0f, static_cast<float> (width) - 4.0f),
                                      static_cast<float> (thumbSize))
            : juce::Rectangle<float> (static_cast<float> (thumbStartPosition),
                                      static_cast<float> (y) + 2.0f,
                                      static_cast<float> (thumbSize),
                                      juce::jmax (3.0f, static_cast<float> (height) - 4.0f));

        g.setColour ((isMouseOver || isMouseDown) ? theme::mint : theme::mintDeep.withAlpha (0.85f));
        g.fillRoundedRectangle (thumb, 2.5f);
    }
};

/** Draw a consistent 45-deg top-left lit module plate. */
void drawLitPlate (juce::Graphics& g, juce::Rectangle<float> bounds, float radius,
                   juce::Colour baseFill, juce::Colour borderCol, bool subtleSheen)
{
    if (subtleSheen)
    {
        juce::ColourGradient sheen (baseFill.brighter (0.045f), bounds.getTopLeft(),
                                    baseFill.darker (0.06f), bounds.getBottomRight(), false);
        g.setGradientFill (sheen);
    }
    else
    {
        g.setColour (baseFill);
    }
    g.fillRoundedRectangle (bounds, radius);

    // 45-deg top-left specular rim highlight.
    g.setColour (juce::Colour (0x18ffffff));
    g.drawHorizontalLine (juce::roundToInt (bounds.getY() + 1.0f),
                          bounds.getX() + radius, bounds.getRight() - radius);
    g.setColour (borderCol);
    g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);
}

/** Draw a recessed obsidian display well with top inner shadow. */
void drawRecessedWell (juce::Graphics& g, juce::Rectangle<float> bounds, float radius,
                       juce::Colour borderCol)
{
    g.setColour (theme::displayBg);
    g.fillRoundedRectangle (bounds, radius);
    g.setColour (juce::Colour (0x50000000));
    g.drawHorizontalLine (juce::roundToInt (bounds.getY() + 1.0f),
                          bounds.getX() + radius, bounds.getRight() - radius);
    g.setColour (borderCol);
    g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);
}

/** Scale typography smoothly down at min window size while holding rubric >= 10.5 px at 100%. */
float responsiveFontPt (float designPt, float componentScale) noexcept
{
    const float clamped = juce::jlimit (0.86f, 1.30f, componentScale);
    return juce::jmax (9.5f, designPt * clamped);
}

template <typename Child>
void publishAccessibleNode (Child& child, juce::Component& host,
                            const juce::String& accessibleName,
                            const juce::String& description)
{
    child.setWantsKeyboardFocus (false);
    child.setInterceptsMouseClicks (false, false);
    child.setAlpha (0.0f);
    child.setTitle (accessibleName);
    child.setDescription (description);
    host.addAndMakeVisible (child);
}

void drawControlFocusRing (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    const auto ring = bounds.toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0x8a000000));
    g.drawRoundedRectangle (ring.expanded (1.0f), 5.5f, 2.2f);
    g.setColour (theme::mintGlow);
    g.drawRoundedRectangle (ring, 5.0f, 1.5f);
}

void drawMakerSeal (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (theme::sealRed);
    g.fillRoundedRectangle (r, 2.5f);

    const auto inner = r.reduced (2.4f);
    g.setColour (theme::ink.withAlpha (0.85f));
    g.drawRect (inner, 0.95f);

    const float cx = inner.getCentreX();
    const float cy = inner.getCentreY();
    g.drawLine (inner.getX() + 2.0f, cy, inner.getRight() - 2.0f, cy, 1.0f);
    g.drawLine (cx, inner.getY() + 2.0f, cx, inner.getBottom() - 2.0f, 1.0f);
    g.drawLine (inner.getX() + 2.0f, inner.getY() + 2.5f, inner.getX() + 4.8f, inner.getY() + 2.5f, 0.95f);
    g.drawLine (inner.getRight() - 4.8f, inner.getBottom() - 2.5f, inner.getRight() - 2.0f, inner.getBottom() - 2.5f, 0.95f);
}

void drawSumieLandscape (juce::Graphics& g, juce::Rectangle<float> area, float intensity)
{
    if (area.isEmpty())
        return;

    g.saveState();
    g.reduceClipRegion (area.toNearestInt());

    const float x = area.getX();
    const float y = area.getY();
    const float w = area.getWidth();
    const float h = area.getHeight();
    const float horizonY = y + h * 0.68f;

    // Moonlit indigo sky wash.
    juce::ColourGradient sky (juce::Colour (0xff09111a), x, y,
                              juce::Colour (0xff122334), x, horizonY, false);
    g.setGradientFill (sky);
    g.fillRect (area);

    // Full moon & atmospheric halo on upper right.
    const float moonX = x + w * 0.78f;
    const float moonY = y + h * 0.30f;
    const float moonR = juce::jmin (w, h) * 0.14f;
    g.setColour (theme::mintGlow.withAlpha (0.06f * intensity));
    g.fillEllipse (moonX - moonR * 3.1f, moonY - moonR * 3.1f, moonR * 6.2f, moonR * 6.2f);
    g.setColour (theme::mintGlow.withAlpha (0.13f * intensity));
    g.fillEllipse (moonX - moonR * 1.9f, moonY - moonR * 1.9f, moonR * 3.8f, moonR * 3.8f);
    g.setColour (theme::ink.withAlpha (0.85f * intensity));
    g.fillEllipse (moonX - moonR, moonY - moonR, moonR * 2.0f, moonR * 2.0f);

    // Distant misty ridge.
    juce::Path farRidge;
    farRidge.startNewSubPath (x, horizonY);
    farRidge.lineTo (x, y + h * 0.50f);
    farRidge.lineTo (x + w * 0.16f, y + h * 0.38f);
    farRidge.lineTo (x + w * 0.34f, y + h * 0.49f);
    farRidge.lineTo (x + w * 0.54f, y + h * 0.33f);
    farRidge.lineTo (x + w * 0.72f, y + h * 0.47f);
    farRidge.lineTo (x + w * 0.89f, y + h * 0.41f);
    farRidge.lineTo (x + w, y + h * 0.51f);
    farRidge.lineTo (x + w, horizonY);
    farRidge.closeSubPath();
    g.setColour (juce::Colour (0xff17293a).withAlpha (0.90f * intensity));
    g.fillPath (farRidge);

    // Foreground dark ridge.
    juce::Path nearRidge;
    nearRidge.startNewSubPath (x, horizonY);
    nearRidge.lineTo (x, y + h * 0.58f);
    nearRidge.lineTo (x + w * 0.22f, y + h * 0.47f);
    nearRidge.lineTo (x + w * 0.44f, y + h * 0.60f);
    nearRidge.lineTo (x + w * 0.64f, y + h * 0.49f);
    nearRidge.lineTo (x + w * 0.84f, y + h * 0.59f);
    nearRidge.lineTo (x + w, y + h * 0.54f);
    nearRidge.lineTo (x + w, horizonY);
    nearRidge.closeSubPath();
    g.setColour (juce::Colour (0xff0e1a26).withAlpha (0.95f * intensity));
    g.fillPath (nearRidge);

    // Quiet water basin & horizon shimmer.
    juce::ColourGradient water (juce::Colour (0xff0b1520), x, horizonY,
                                juce::Colour (0xff070e16), x, y + h, false);
    g.setGradientFill (water);
    g.fillRect (x, horizonY, w, y + h - horizonY);

    g.setColour (theme::mint.withAlpha (0.22f * intensity));
    g.drawHorizontalLine (juce::roundToInt (horizonY), x + 4.0f, x + w - 4.0f);

    // Delicate moonlight ripples below the moon.
    for (int i = 0; i < 4; ++i)
    {
        const float ry = horizonY + 5.0f + static_cast<float> (i) * (h * 0.065f);
        const float rw = moonR * (1.7f - static_cast<float> (i) * 0.30f);
        const float alpha = (0.34f - static_cast<float> (i) * 0.07f) * intensity;
        g.setColour (theme::mintGlow.withAlpha (juce::jmax (0.04f, alpha)));
        g.drawLine (moonX - rw, ry, moonX + rw, ry, 1.0f);
    }

    g.restoreState();
}

bool presetStateEqual (const PresetDocument& a, const PresetDocument& b)
{
    if (a.soundFontPath != b.soundFontPath || a.bank != b.bank || a.program != b.program
        || a.parameters.size() != b.parameters.size())
        return false;

    for (std::size_t i = 0; i < a.parameters.size(); ++i)
    {
        const auto& lhs = a.parameters[i];
        const auto& rhs = b.parameters[i];
        if (lhs.id != rhs.id || lhs.isChoice != rhs.isChoice || lhs.text != rhs.text
            || std::abs (lhs.value - rhs.value) > 0.0001f)
            return false;
    }
    return true;
}
} // namespace

// ============================================================================
// SectionBox
// ============================================================================

SectionBox::SectionBox (const juce::String& title, const juce::String& subtitle, Tier tier)
    : tier_ (tier)
{
    addAndMakeVisible (title_);
    title_.setText (title, juce::dontSendNotification);
    title_.setJustificationType (juce::Justification::centredLeft);
    title_.setColour (juce::Label::textColourId,
                      tier_ == Tier::utility ? theme::inkSoft : theme::ink);
    title_.setFont (makeFont (theme::type::label, true));

    if (subtitle.isNotEmpty())
    {
        addAndMakeVisible (subtitle_);
        subtitle_.setText (subtitle, juce::dontSendNotification);
        subtitle_.setJustificationType (juce::Justification::centredRight);
        subtitle_.setColour (juce::Label::textColourId, theme::inkMuted);
        subtitle_.setFont (makeFont (theme::type::caption, false));
    }
}

SectionBox::~SectionBox() = default;

void SectionBox::setUiScale (float scale)
{
    uiScale_ = juce::jlimit (0.5f, 3.0f, scale);
    resized();
    repaint();
}

void SectionBox::resized()
{
    const int boxW = getWidth();
    const float s = uiScale_;
    const float titlePt = juce::jmax (9.0f, theme::type::label * s);
    const float subPt   = juce::jmax (8.5f, theme::type::caption * s);
    title_.setFont (makeFont (titlePt, true));
    const int titleX = juce::roundToInt (20.0f * s);
    const int titleW = juce::roundToInt (108.0f * s);
    title_.setBounds (titleX, juce::roundToInt (4.0f * s), titleW, juce::roundToInt (18.0f * s));
    if (subtitle_.isVisible())
    {
        subtitle_.setFont (makeFont (subPt, false));
        const int subX = juce::roundToInt (124.0f * s);
        const int rightMargin = juce::roundToInt (10.0f * s);
        subtitle_.setBounds (subX, juce::roundToInt (5.0f * s),
                             juce::jmax (0, boxW - subX - rightMargin),
                             juce::roundToInt (16.0f * s));
    }
}

void SectionBox::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float s = uiScale_;
    const auto baseFill = (tier_ == Tier::primary)   ? theme::panelPrimary
                        : (tier_ == Tier::utility)   ? theme::panelUtility
                                                     : theme::panel;
    const auto edgeCol  = (tier_ == Tier::primary)   ? theme::panelEdgeHi
                                                     : theme::panelEdge;
    drawLitPlate (g, bounds, theme::radius::md * s, baseFill, edgeCol, tier_ != Tier::utility);

    // Accent anchor bar (vertical bar on primary, subtle pip on secondary/utility).
    if (tier_ == Tier::primary)
    {
        g.setColour (theme::mint);
        g.fillRoundedRectangle (10.0f * s, 7.0f * s, 3.0f * s, 11.0f * s, 1.5f * s);
    }
    else
    {
        g.setColour (tier_ == Tier::utility ? theme::mintDeep : theme::mint.withAlpha (0.80f));
        g.fillRoundedRectangle (10.0f * s, 10.0f * s, 4.5f * s, 4.5f * s, 1.2f * s);
    }

    g.setColour (theme::panelRule);
    const float ruleY = 24.5f * s;
    g.drawLine (10.0f * s, ruleY, bounds.getWidth() - 10.0f * s, ruleY, juce::jmax (1.0f, s));
}

// ============================================================================
// HardwareButton
// ============================================================================

void HardwareButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    const auto fill = isButtonDown        ? theme::mintDeep.withAlpha (0.60f)
                    : isMouseOverButton   ? juce::Colour (0xff1e374b)
                                          : juce::Colour (0xff152534);
    juce::ColourGradient grad (fill.brighter (0.06f), bounds.getTopLeft(),
                               fill.darker (0.08f), bounds.getBottomRight(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (bounds, theme::radius::sm);

    g.setColour (juce::Colour (0x1effffff));
    g.drawHorizontalLine (1, bounds.getX() + 4.0f, bounds.getRight() - 4.0f);
    g.setColour (isMouseOverButton ? theme::mint : theme::panelEdgeHi);
    g.drawRoundedRectangle (bounds, theme::radius::sm, 1.0f);

    const float fontScale = juce::jlimit (0.86f, 1.25f, static_cast<float> (getHeight()) / 28.0f);
    g.setFont (makeFont (responsiveFontPt (theme::type::label, fontScale), true));
    g.setColour (isMouseOverButton ? theme::mintGlow : theme::ink);
    g.drawFittedText (getButtonText(), bounds.reduced (4.0f, 1.0f).toNearestInt(),
                      juce::Justification::centred, 1, 0.85f);

    if (hasKeyboardFocus (true))
        drawControlFocusRing (g, getLocalBounds());
}

// ============================================================================
// Knob
// ============================================================================

Knob::Knob (juce::RangedAudioParameter& param, bool hot, Tier tier)
    : param_ (param), tier_ (tier), hot_ (hot)
{
    slider_.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider_.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    attachment_ = std::make_unique<juce::SliderParameterAttachment> (param, slider_);

    const auto unit = juce::String (param.getLabel());
    if (unit.isNotEmpty())
    {
        slider_.textFromValueFunction = [&param, unit] (double value)
        {
            return param.getText (param.convertTo0to1 (static_cast<float> (value)), 0) + unit;
        };
    }

    setTooltip (param.getName (64) + ": drag to adjust, Shift+drag or Shift+wheel for fine steps, double-click to reset");

    publishAccessibleNode (slider_, *this, param_.getName (64),
                           "Drag to adjust, Shift for fine steps, double-click to reset");
    setWantsKeyboardFocus (true);

    param_.addListener (this);

    addChildComponent (name_);
    name_.setText (param.getName (32), juce::dontSendNotification);
    name_.setJustificationType (juce::Justification::centred);
    name_.setColour (juce::Label::textColourId, theme::inkSoft);
    name_.setFont (makeFont (theme::type::caption, true));
    name_.setMinimumHorizontalScale (0.78f);

    refreshInitState();
    setSize (70, 68);
}

Knob::~Knob()
{
    stopTimer();
    cancelPendingUpdate();
    param_.removeListener (this);
}

void Knob::syncFromParameter()
{
    const auto& range = param_.getNormalisableRange();
    slider_.setValue (range.convertFrom0to1 (param_.getValue()), juce::dontSendNotification);
    refreshInitState();
    setReadoutVisible (false);
    repaint();
}

void Knob::refreshInitState()
{
    constexpr float epsilon = 0.0001f;
    const float current = param_.convertTo0to1 (static_cast<float> (slider_.getValue()));
    atInit_ = std::abs (current - param_.getDefaultValue()) <= epsilon;
}

void Knob::parameterValueChanged (int, float)
{
    triggerAsyncUpdate();
}

void Knob::handleAsyncUpdate()
{
    refreshInitState();
    repaint();
}

void Knob::timerCallback()
{
    stopTimer();
    setReadoutVisible (false);
}

void Knob::setReadoutVisible (bool shouldBeVisible)
{
    if (readoutVisible_ == shouldBeVisible)
        return;

    readoutVisible_ = shouldBeVisible;
    repaint();
}

juce::String Knob::readoutText()
{
    return slider_.getTextFromValue (slider_.getValue());
}

void Knob::nudge (int direction, bool fine) noexcept
{
    const auto& range = param_.getNormalisableRange();
    const float span = range.end - range.start;
    if (! (span > 0.0f) || direction == 0)
        return;

    float step = std::max (range.interval, span * 0.02f);
    if (fine)
        step *= 0.1f;

    slider_.setValue (slider_.getValue() + (direction > 0 ? step : -step),
                      juce::sendNotificationSync);
    setReadoutVisible (true);
    startTimer (650);
}

bool Knob::keyPressed (const juce::KeyPress& key)
{
    const auto& range = param_.getNormalisableRange();
    const bool fine = key.getModifiers().isShiftDown();

    if (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::downKey))
    {
        nudge (-1, fine);
        return true;
    }
    if (key.isKeyCode (juce::KeyPress::rightKey) || key.isKeyCode (juce::KeyPress::upKey))
    {
        nudge (1, fine);
        return true;
    }
    if (key.isKeyCode (juce::KeyPress::homeKey) || key.isKeyCode (juce::KeyPress::endKey))
    {
        slider_.setValue (key.isKeyCode (juce::KeyPress::homeKey) ? range.start : range.end,
                          juce::sendNotificationSync);
        setReadoutVisible (true);
        startTimer (650);
        return true;
    }
    return false;
}

void Knob::paintOverChildren (juce::Graphics& g)
{
    if (hasKeyboardFocus (true))
        drawControlFocusRing (g, getLocalBounds());
}

void Knob::focusGained (juce::Component::FocusChangeType) { repaint(); }
void Knob::focusLost (juce::Component::FocusChangeType)   { repaint(); }

void Knob::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    repaint();
}

void Knob::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    repaint();
}

void Knob::paint (juce::Graphics& g)
{
    const float w = static_cast<float> (getWidth());
    const float h = static_cast<float> (getHeight());
    const float scaleHint = juce::jlimit (0.85f, 1.30f, h / 66.0f);
    const float legendH = juce::jmax (13.0f, 15.0f * scaleHint);
    const float dialSpaceH = juce::jmax (26.0f, h - legendH - 2.0f);

    const float maxCap = (tier_ == Tier::hero)    ? 50.0f
                       : (tier_ == Tier::utility) ? 36.0f
                                                  : 41.0f;
    const float capDiameter = juce::jlimit (22.0f, maxCap,
                                            juce::jmin (w - 16.0f, dialSpaceH - 11.0f));
    const float cy = 2.0f + dialSpaceH * 0.5f + (pressed_ ? 0.6f : 0.0f);
    const auto cap = juce::Rectangle<float> (w * 0.5f - capDiameter * 0.5f,
                                             cy - capDiameter * 0.5f,
                                             capDiameter, capDiameter);
    const auto centre = cap.getCentre();
    const float radius = capDiameter * 0.5f;

    const float unit = juce::jlimit (0.0f, 1.0f,
                                     static_cast<float> (param_.convertTo0to1 (static_cast<float> (slider_.getValue()))));
    const auto vibrantAccent = hot_ ? theme::hot : theme::mint;
    const auto calmAccent    = hot_ ? theme::hotSubtle.brighter (0.18f) : theme::mintDeep;
    // Untouched init controls recede calmly; tweaked or hovered controls carry emphasis.
    const auto activeAccent  = (! atInit_ || hovered_ || pressed_) ? vibrantAccent : calmAccent;

    // 264-degree arc track (clockwise from 12 o'clock).
    constexpr float kMaxSweepDeg = 132.0f;
    const float startRad = juce::degreesToRadians (-kMaxSweepDeg);
    const float endRad   = juce::degreesToRadians (kMaxSweepDeg);
    const float valDeg   = (unit * 2.0f - 1.0f) * kMaxSweepDeg;
    const float valRad   = juce::degreesToRadians (valDeg);
    const float arcR     = radius + (tier_ == Tier::hero ? 5.5f : 4.5f);

    // Subtle start, center, end calibration ticks around the arc track.
    const auto drawTick = [&] (float angleRad, float len, float alpha)
    {
        const float tx = std::sin (angleRad);
        const float ty = -std::cos (angleRad);
        g.setColour (theme::inkMuted.withAlpha (alpha));
        g.drawLine (centre.x + tx * (arcR + 1.2f), centre.y + ty * (arcR + 1.2f),
                    centre.x + tx * (arcR + 1.2f + len), centre.y + ty * (arcR + 1.2f + len), 1.0f);
    };
    const float tickLen = (tier_ == Tier::hero) ? 3.2f : 2.2f;
    drawTick (startRad, tickLen, 0.55f);
    drawTick (endRad, tickLen, 0.55f);

    const auto range = param_.getNormalisableRange();
    const bool isBipolar = range.start < 0.0f && range.end > 0.0f;
    if (isBipolar || tier_ == Tier::hero)
        drawTick (0.0f, tickLen + 0.6f, isBipolar ? 0.85f : 0.45f);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startRad, endRad, true);
    g.setColour (theme::panelRule.brighter (0.14f));
    g.strokePath (track, juce::PathStrokeType (tier_ == Tier::hero ? 2.4f : 1.9f,
                                               juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    const float arcFrom = isBipolar ? juce::jmin (0.0f, valRad) : startRad;
    const float arcTo   = isBipolar ? juce::jmax (0.0f, valRad) : valRad;
    if (arcTo - arcFrom > 0.02f)
    {
        juce::Path activeArc;
        activeArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, arcFrom, arcTo, true);
        if (! atInit_ || hovered_)
        {
            g.setColour (activeAccent.withAlpha (0.20f));
            g.strokePath (activeArc, juce::PathStrokeType (tier_ == Tier::hero ? 5.0f : 4.0f,
                                                           juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));
        }
        g.setColour (activeAccent.withAlpha (atInit_ && ! hovered_ ? 0.82f : 0.96f));
        g.strokePath (activeArc, juce::PathStrokeType (tier_ == Tier::hero ? 2.7f : 2.1f,
                                                       juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
    }

    // 45-deg top-left cast drop shadow + recessed socket.
    g.setColour (juce::Colour (0x66000000));
    g.fillEllipse (cap.expanded (1.8f).translated (1.4f, 2.0f));
    g.setColour (theme::knobWell);
    g.fillEllipse (cap.expanded (1.4f));

    // Matte phenolic cap lit from 45-deg top-left.
    const auto topCol = hovered_ ? theme::knobCapHi.brighter (0.14f) : theme::knobCapHi;
    juce::ColourGradient capGrad (topCol, cap.getTopLeft(),
                                  theme::knobSide, cap.getBottomRight(), false);
    g.setGradientFill (capGrad);
    g.fillEllipse (cap);

    // Subtle recessed top face dish for tactile depth.
    const auto innerFace = cap.reduced (tier_ == Tier::hero ? 4.2f : 3.2f);
    juce::ColourGradient faceGrad (theme::knobCap.brighter (0.06f), innerFace.getTopLeft(),
                                   theme::knobSide.brighter (0.04f), innerFace.getBottomRight(), false);
    g.setGradientFill (faceGrad);
    g.fillEllipse (innerFace);

    // Rim bezel (amber lacquer collar on hero/hot saturation knobs, steel rim on standard).
    const auto rimCol = hovered_ ? vibrantAccent.withAlpha (0.85f)
                      : hot_     ? theme::hotDeep.withAlpha (tier_ == Tier::hero ? 0.92f : 0.72f)
                                 : theme::knobRim.withAlpha (0.48f);
    g.setColour (rimCol);
    g.drawEllipse (cap.reduced (0.5f), tier_ == Tier::hero ? 1.35f : 0.95f);

    // 45-deg top-left specular bevel arc on the cap edge.
    juce::Path bevelArc;
    bevelArc.addCentredArc (centre.x, centre.y, radius - 1.1f, radius - 1.1f, 0.0f,
                            juce::degreesToRadians (-110.0f), juce::degreesToRadians (10.0f), true);
    g.setColour (juce::Colour (0x26ffffff));
    g.strokePath (bevelArc, juce::PathStrokeType (1.0f));

    // Crisp pointer bar (0 rad = 12 o'clock).
    const float dx = std::sin (valRad);
    const float dy = -std::cos (valRad);
    const float rIn  = radius * 0.24f;
    const float rOut = radius - 2.6f;
    g.setColour (hot_ ? juce::Colour (0xffffebd6) : theme::knobPointer);
    g.drawLine (centre.x + dx * rIn, centre.y + dy * rIn,
                centre.x + dx * rOut, centre.y + dy * rOut,
                tier_ == Tier::hero ? 2.4f : 2.0f);

    // Value readout capsule while dragging, wheeling, nudging, or hovering.
    if (readoutVisible_ || hovered_)
    {
        const auto text = slider_.getTextFromValue (slider_.getValue());
        const float pillW = juce::jmin (w - 2.0f, 74.0f);
        const float pillH = 19.0f;
        const auto r = juce::Rectangle<float> (centre.x - pillW * 0.5f,
                                               centre.y - pillH * 0.5f, pillW, pillH);
        g.setColour (juce::Colour (0xf2081018));
        g.fillRoundedRectangle (r, theme::radius::sm);
        g.setColour (vibrantAccent.withAlpha (0.85f));
        g.drawRoundedRectangle (r.reduced (0.5f), theme::radius::sm, 1.0f);
        g.setColour (theme::ink);
        g.setFont (makeDisplayFont (responsiveFontPt (theme::type::label, scaleHint), true));
        g.drawFittedText (text, r.reduced (3.0f, 0.0f).toNearestInt(),
                          juce::Justification::centred, 1, 0.78f);
    }

    const auto legend = name_.getText();
    if (legend.isNotEmpty())
    {
        const float pt = responsiveFontPt (theme::type::caption, scaleHint);
        g.setFont (makeFont (pt, true));
        g.setColour ((tier_ == Tier::hero || hovered_) ? theme::ink : theme::inkSoft);
        const int legH = juce::roundToInt (legendH);
        g.drawFittedText (legend, 1, juce::jmax (0, getHeight() - legH),
                          juce::jmax (1, getWidth() - 2), legH,
                          juce::Justification::centred, 1, 0.78f);
    }
}

void Knob::resized()
{
    slider_.setBounds (getLocalBounds());

    const int w = getWidth();
    const int h = getHeight();
    name_.setBounds (0, juce::jmax (0, h - 15), w, 15);
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    stopTimer();
    pressed_ = true;
    setReadoutVisible (true);
    lastDragY_ = e.y;
    setMouseCursor (juce::MouseCursor::IBeamCursor);
}

void Knob::mouseDoubleClick (const juce::MouseEvent&)
{
    const auto& range = param_.getNormalisableRange();
    const float defaultValue = range.convertFrom0to1 (param_.getDefaultValue());
    slider_.setValue (defaultValue, juce::sendNotificationSync);
    setReadoutVisible (true);
    startTimer (650);
    refreshInitState();
    repaint();
}

void Knob::mouseUp (const juce::MouseEvent&)
{
    pressed_ = false;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    setReadoutVisible (false);
    refreshInitState();
    repaint();
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    const auto range = param_.getNormalisableRange();
    const float pixelsPerFullRange = 200.0f;
    float delta = (lastDragY_ - e.y) * (range.end - range.start) / pixelsPerFullRange;
    if (e.mods.isShiftDown())
        delta *= 0.1f;
    lastDragY_ = e.y;
    slider_.setValue (slider_.getValue() + delta, juce::sendNotificationSync);
}

void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto range = param_.getNormalisableRange();
    const float span = range.end - range.start;
    if (! (span > 0.0f) || std::abs (wheel.deltaY) < 1.0e-6f)
        return;

    setReadoutVisible (true);
    startTimer (650);

    const float delta = wheel.deltaY * (wheel.isReversed ? -1.0f : 1.0f) * 0.15f * span;
    float step = std::max (range.interval, std::abs (delta));
    if (e.mods.isShiftDown())
        step *= 0.1f;

    slider_.setValue (slider_.getValue() + (delta < 0.0f ? -step : step), juce::sendNotificationSync);
}

// ============================================================================
// Switch
// ============================================================================

Switch::Switch (juce::AudioParameterChoice& param, const juce::String& label, bool leds)
    : param_ (param), leds_ (leds)
{
    addChildComponent (label_);
    label_.setText (label.isEmpty() ? param.getName (32).toUpperCase() : label, juce::dontSendNotification);
    label_.setJustificationType (juce::Justification::centred);
    label_.setColour (juce::Label::textColourId, theme::inkSoft);
    label_.setFont (makeFont (theme::type::caption, true));
    label_.setVisible (label_.getText().isNotEmpty());

    for (const auto& choice : param.getAllValueStrings())
        box_.addItem (choice, box_.getNumItems() + 1);
    attachment_ = std::make_unique<juce::ComboBoxParameterAttachment> (param, box_);

    setTooltip ((label.isEmpty() ? param.getName (64) : juce::String (label))
                + ": click or drag to cycle choices, Alt-click or right-click for the previous one");

    publishAccessibleNode (box_, *this,
                           label.isEmpty() ? param.getName (32).toUpperCase() : juce::String (label),
                           "Click or drag to cycle the choices; Alt-click steps back");
    setWantsKeyboardFocus (true);

    setSize (110, 44);
}

Switch::~Switch() = default;

void Switch::resized()
{
    box_.setBounds (getLocalBounds());

    const int w = getWidth();
    const int h = getHeight();
    const bool vertical = leds_ && h > w;

    if (vertical)
    {
        const int pillW = juce::jlimit (26, juce::jmax (26, w - 2), 36);
        pill_ = juce::Rectangle<int> ((w - pillW) / 2, 4, pillW, 22);
        return;
    }

    // Horizontal segmented capsule.
    const bool showLbl = label_.getText().isNotEmpty();
    const int lblH = showLbl ? juce::jlimit (11, 14, h / 3) : 0;
    if (showLbl)
        label_.setBounds (0, 0, w, lblH);

    const int topY = showLbl ? (lblH + 2) : 4;
    const int pillW = juce::jlimit (56, juce::jmax (56, w - 4), 180);
    const int availH = juce::jmax (16, h - topY - (leds_ ? 10 : 2));
    const int pillH = juce::jlimit (16, 24, availH);
    pill_ = juce::Rectangle<int> ((w - pillW) / 2, topY, pillW, pillH);
}

void Switch::advanceChoice (int direction)
{
    const int n = box_.getNumItems();
    if (n <= 1 || direction == 0)
        return;

    const int cur = juce::jlimit (1, n, box_.getSelectedId());
    const int next = ((cur - 1 + (direction > 0 ? 1 : -1) + n) % n) + 1;
    box_.setSelectedId (next, juce::sendNotificationSync);
    repaint();
}

bool Switch::keyPressed (const juce::KeyPress& key)
{
    if (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::upKey))
    {
        advanceChoice (-1);
        return true;
    }
    if (key.isKeyCode (juce::KeyPress::rightKey) || key.isKeyCode (juce::KeyPress::downKey)
        || key.isKeyCode (juce::KeyPress::spaceKey) || key.isKeyCode (juce::KeyPress::returnKey))
    {
        advanceChoice (1);
        return true;
    }
    return false;
}

void Switch::paintOverChildren (juce::Graphics& g)
{
    if (hasKeyboardFocus (true))
        drawControlFocusRing (g, getLocalBounds());
}

void Switch::focusGained (juce::Component::FocusChangeType) { repaint(); }
void Switch::focusLost (juce::Component::FocusChangeType)   { repaint(); }

void Switch::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    repaint();
}

void Switch::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    repaint();
}

void Switch::paint (juce::Graphics& g)
{
    const int w = getWidth();
    const int h = getHeight();
    const int n = box_.getNumItems();
    const int selectedIdx = box_.getSelectedItemIndex();

    if (leds_ && h > w)
    {
        // Compact vertical oversampling strip (top readout + 4 LED pips + OS footer).
        const auto boxRect = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
        drawRecessedWell (g, boxRect, theme::radius::sm,
                          hovered_ ? theme::mint.withAlpha (0.8f) : theme::panelEdge);

        const float scaleHint = juce::jlimit (0.86f, 1.25f, static_cast<float> (h) / 124.0f);
        const juce::String name = selectedIdx >= 0 ? box_.getItemText (selectedIdx).toUpperCase() : "4X";
        g.setColour (hovered_ ? theme::mintGlow : theme::displayOn);
        g.setFont (makeDisplayFont (responsiveFontPt (theme::type::label, scaleHint), true));
        g.drawFittedText (name, boxRect.withHeight (22.0f).reduced (2.0f, 0.0f).toNearestInt(),
                          juce::Justification::centred, 1, 0.8f);

        g.setColour (theme::panelRule);
        g.drawHorizontalLine (juce::roundToInt (boxRect.getY() + 23.0f), boxRect.getX() + 5.0f, boxRect.getRight() - 5.0f);

        const float footerH = 16.0f;
        const int pips = juce::jmax (1, n);
        const float pipD = 6.5f;
        const float pipsTop = boxRect.getY() + 26.0f;
        const float pipsH = juce::jmax (16.0f, boxRect.getHeight() - 28.0f - footerH);
        const float rowH = pipsH / static_cast<float> (pips);
        for (int i = 0; i < pips; ++i)
        {
            const float cy = pipsTop + (static_cast<float> (i) + 0.5f) * rowH;
            const auto pip = juce::Rectangle<float> (boxRect.getCentreX() - pipD * 0.5f,
                                                     cy - pipD * 0.5f, pipD, pipD);
            const bool on = i >= (pips - 1 - selectedIdx);
            const auto col = (i == 0) ? theme::hot : theme::mint;
            g.setColour (on ? col : theme::ledOff);
            g.fillEllipse (pip);
            if (on)
            {
                g.setColour (col.withAlpha (0.35f));
                g.drawEllipse (pip.expanded (1.2f), 0.9f);
            }
        }

        g.setColour (theme::inkMuted);
        g.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));
        g.drawFittedText ("OS",
                          juce::Rectangle<float> (boxRect.getX() + 2.0f, boxRect.getBottom() - footerH,
                                                  boxRect.getWidth() - 4.0f, footerH - 2.0f).toNearestInt(),
                          juce::Justification::centred, 1, 0.8f);
        return;
    }

    // Horizontal segmented capsule.
    const auto well = pill_.toFloat();
    const float scaleHint = juce::jlimit (0.86f, 1.25f, static_cast<float> (h) / 44.0f);
    drawRecessedWell (g, well, theme::radius::sm,
                      hovered_ ? theme::panelEdgeHi : theme::panelEdge);

    if (n > 0)
    {
        const float segW = well.getWidth() / static_cast<float> (n);
        g.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));
        for (int i = 0; i < n; ++i)
        {
            const auto seg = juce::Rectangle<float> (well.getX() + static_cast<float> (i) * segW,
                                                     well.getY(), segW, well.getHeight());
            const bool active = (i == selectedIdx);
            if (active)
            {
                g.setColour (hovered_ ? juce::Colour (0xff1c3a4f) : juce::Colour (0xff173042));
                g.fillRoundedRectangle (seg.reduced (1.5f), 2.5f);
                g.setColour (theme::mint);
                g.fillRect (seg.getX() + 4.0f, seg.getBottom() - 2.5f, seg.getWidth() - 8.0f, 1.8f);
            }
            else if (i > 0)
            {
                g.setColour (theme::panelRule);
                g.drawVerticalLine (juce::roundToInt (seg.getX()), well.getY() + 4.0f, well.getBottom() - 4.0f);
            }

            juce::String txt = box_.getItemText (i).toUpperCase();
            if (txt == "TRANSFORMER")
                txt = "XFMR";
            g.setColour (active ? theme::ink : theme::inkMuted);
            g.drawFittedText (txt, seg.reduced (2.0f, 0.0f).toNearestInt(),
                              juce::Justification::centred, 1, 0.80f);
        }
    }

    const auto legend = label_.getText();
    if (legend.isNotEmpty())
    {
        g.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));
        g.setColour (hovered_ ? theme::ink : theme::inkSoft);
        g.drawFittedText (legend, 1, 0, juce::jmax (1, w - 2), juce::jlimit (11, 14, h / 3),
                          juce::Justification::centred, 1, 0.80f);
    }
}

void Switch::mouseDown (const juce::MouseEvent& e)
{
    steppedByDrag_ = false;
    lastDragY_ = e.y;
    setMouseCursor (juce::MouseCursor::IBeamCursor);
}

void Switch::mouseUp (const juce::MouseEvent& e)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
    if (! steppedByDrag_)
        advanceChoice ((e.mods.isAltDown() || e.mods.isPopupMenu()) ? -1 : 1);
}

void Switch::mouseDrag (const juce::MouseEvent& e)
{
    const float dy = lastDragY_ - e.y;
    if (std::abs (dy) > 24.0f)
    {
        lastDragY_ = e.y;
        steppedByDrag_ = true;
        advanceChoice (e.mods.isAltDown() ? -1 : 1);
    }
}

void Switch::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (wheel.deltaY > 0.0f)
        advanceChoice (-1);
    else if (wheel.deltaY < 0.0f)
        advanceChoice();
}

// ============================================================================
// Toggle (2-way)
// ============================================================================

Toggle::Toggle (juce::AudioParameterChoice& param, const juce::String& label, bool labelAtBottom)
    : param_ (param), labelAtBottom_ (labelAtBottom)
{
    addChildComponent (label_);
    label_.setText (label.isEmpty() ? param.getName (32).toUpperCase() : label, juce::dontSendNotification);
    label_.setJustificationType (juce::Justification::centred);
    label_.setColour (juce::Label::textColourId, theme::inkSoft);
    label_.setFont (makeFont (theme::type::caption, true));

    for (const auto& choice : param.getAllValueStrings())
        box_.addItem (choice, box_.getNumItems() + 1);
    attachment_ = std::make_unique<juce::ComboBoxParameterAttachment> (param, box_);

    setTooltip ((label.isEmpty() ? param.getName (64) : juce::String (label)) + ": click to toggle");

    publishAccessibleNode (box_, *this,
                           label.isEmpty() ? param.getName (32).toUpperCase() : juce::String (label),
                           "Click to flip between the two positions");
    setWantsKeyboardFocus (true);

    setSize (100, 44);
}

Toggle::~Toggle() = default;

void Toggle::resized()
{
    const int w = getWidth();
    const int h = getHeight();
    box_.setBounds (getLocalBounds());

    if (labelAtBottom_)
    {
        // Tall cell (aligned beside Knobs in VOICE top row at every window scale).
        const int lblH = 15;
        label_.setBounds (0, juce::jmax (0, h - lblH), w, lblH);
        const int pillW = juce::jlimit (64, juce::jmax (64, w - 6), 94);
        const int pillH = juce::jlimit (20, 26, juce::jmax (20, h - lblH - 12));
        const int dialSpaceH = h - lblH - 2;
        pill_ = juce::Rectangle<int> ((w - pillW) / 2, (dialSpaceH - pillH) / 2 + 2, pillW, pillH);
    }
    else
    {
        // Compact row (FILTER ROUTE in VOICE bottom row).
        const int lblH = juce::jlimit (11, 14, h / 3);
        label_.setBounds (0, 0, w, lblH);
        const int topY = lblH + 2;
        const int pillW = juce::jlimit (64, juce::jmax (64, w - 6), 128);
        const int pillH = juce::jlimit (16, 24, juce::jmax (16, h - topY - 2));
        pill_ = juce::Rectangle<int> ((w - pillW) / 2, topY, pillW, pillH);
    }
}

void Toggle::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    repaint();
}

void Toggle::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    repaint();
}

void Toggle::paint (juce::Graphics& g)
{
    const auto well = pill_.toFloat();
    const float scaleHint = juce::jlimit (0.86f, 1.25f,
                                          static_cast<float> (getHeight()) / (labelAtBottom_ ? 66.0f : 44.0f));
    drawRecessedWell (g, well, theme::radius::sm,
                      hovered_ ? theme::panelEdgeHi : theme::panelEdge);

    const int selectedIdx = box_.getSelectedItemIndex();
    const float halfW = well.getWidth() * 0.5f;
    g.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));

    for (int i = 0; i < 2; ++i)
    {
        const auto seg = juce::Rectangle<float> (well.getX() + static_cast<float> (i) * halfW,
                                                 well.getY(), halfW, well.getHeight());
        const bool active = (i == selectedIdx);
        if (active)
        {
            g.setColour (hovered_ ? juce::Colour (0xff1c3a4f) : juce::Colour (0xff173042));
            g.fillRoundedRectangle (seg.reduced (1.5f), 2.5f);
            g.setColour (theme::mint);
            g.fillRect (seg.getX() + 5.0f, seg.getBottom() - 2.5f, seg.getWidth() - 10.0f, 1.8f);
        }

        const juce::String txt = (i < box_.getNumItems()) ? box_.getItemText (i).toUpperCase()
                                                          : (i == 0 ? "PRE" : "POST");
        g.setColour (active ? theme::ink : theme::inkMuted);
        g.drawFittedText (txt, seg.reduced (2.0f, 0.0f).toNearestInt(),
                          juce::Justification::centred, 1, 0.78f);
    }

    const auto legend = label_.getText();
    if (legend.isNotEmpty())
    {
        g.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));
        g.setColour (hovered_ ? theme::ink : theme::inkSoft);
        const int labelH = labelAtBottom_ ? 15 : juce::jlimit (11, 14, getHeight() / 3);
        const int labelY = labelAtBottom_ ? juce::jmax (0, getHeight() - labelH) : 0;
        g.drawFittedText (legend, 1, labelY, juce::jmax (1, getWidth() - 2), labelH,
                          juce::Justification::centred, 1, 0.80f);
    }
}

void Toggle::mouseDown (const juce::MouseEvent&)
{
    box_.setSelectedId ((box_.getSelectedId() == 1) ? 2 : 1, juce::sendNotificationSync);
    repaint();
}

bool Toggle::keyPressed (const juce::KeyPress& key)
{
    if (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::upKey)
        || key.isKeyCode (juce::KeyPress::rightKey) || key.isKeyCode (juce::KeyPress::downKey)
        || key.isKeyCode (juce::KeyPress::spaceKey) || key.isKeyCode (juce::KeyPress::returnKey))
    {
        box_.setSelectedId ((box_.getSelectedId() == 1) ? 2 : 1, juce::sendNotificationSync);
        repaint();
        return true;
    }
    return false;
}

void Toggle::paintOverChildren (juce::Graphics& g)
{
    if (hasKeyboardFocus (true))
        drawControlFocusRing (g, getLocalBounds());
}

void Toggle::focusGained (juce::Component::FocusChangeType) { repaint(); }
void Toggle::focusLost (juce::Component::FocusChangeType)   { repaint(); }

// ============================================================================
// PitchWheel / ModWheel
// ============================================================================

namespace
{
void paintWheelSlot (juce::Graphics& g, juce::Rectangle<float> track, float fillFraction,
                     bool showCentreTick, bool hovered)
{
    drawRecessedWell (g, track, theme::radius::sm,
                      hovered ? theme::panelEdgeHi : theme::panelEdge);

    const auto slot = track.reduced (4.0f, 5.0f);
    g.setColour (juce::Colour (0xff05090e));
    g.fillRoundedRectangle (slot, 2.5f);

    if (showCentreTick)
    {
        const float tickY = slot.getCentreY();
        g.setColour (theme::inkMuted.withAlpha (0.65f));
        g.drawLine (track.getX() + 2.0f, tickY, track.getRight() - 2.0f, tickY, 0.9f);
    }

    const float thumbH = 14.0f;
    const float travel = juce::jmax (1.0f, slot.getHeight() - thumbH);
    const float thumbY = slot.getBottom() - thumbH - fillFraction * travel;
    const auto thumb = juce::Rectangle<float> (slot.getX() - 1.5f, thumbY, slot.getWidth() + 3.0f, thumbH);

    juce::ColourGradient thumbGrad (juce::Colour (hovered ? 0xff334759 : 0xff293948), thumb.getTopLeft(),
                                    juce::Colour (0xff141d26), thumb.getBottomRight(), false);
    g.setGradientFill (thumbGrad);
    g.fillRoundedRectangle (thumb, 2.5f);
    g.setColour (hovered ? theme::mint.withAlpha (0.85f) : theme::knobRim.withAlpha (0.55f));
    g.drawRoundedRectangle (thumb, 2.5f, 0.9f);
    g.setColour (theme::mint);
    g.fillRect (thumb.getX() + 3.0f, thumb.getCentreY() - 0.9f, thumb.getWidth() - 6.0f, 1.8f);
}
} // namespace

PitchWheel::PitchWheel (std::function<void (float)> onChange)
    : onChange_ (std::move (onChange))
{
    addAndMakeVisible (label_);
    label_.setText ("PITCH", juce::dontSendNotification);
    label_.setJustificationType (juce::Justification::centred);
    label_.setColour (juce::Label::textColourId, theme::inkSoft);
    label_.setFont (makeFont (theme::type::caption, true));
    setSize (42, 110);
}

PitchWheel::~PitchWheel() = default;

void PitchWheel::resized()
{
    const float scaleHint = juce::jlimit (0.86f, 1.25f, static_cast<float> (getHeight()) / 104.0f);
    label_.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));
    label_.setBounds (getLocalBounds().removeFromBottom (15));
}

void PitchWheel::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    repaint();
}

void PitchWheel::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    repaint();
}

void PitchWheel::paint (juce::Graphics& g)
{
    const auto track = getLocalBounds().toFloat().withTrimmedBottom (17.0f).reduced (5.0f, 3.0f);
    const float fillFraction = (value_ + 1.0f) * 0.5f;
    paintWheelSlot (g, track, fillFraction, true, hovered_ || dragging_);
}

void PitchWheel::mouseDown (const juce::MouseEvent& e)
{
    dragging_ = true;
    dragStartY_ = e.position.y;
    dragStartValue_ = value_;
}

void PitchWheel::mouseDrag (const juce::MouseEvent& e)
{
    const float travel = static_cast<float> (getHeight()) - 28.0f;
    const float delta = (dragStartY_ - e.position.y) / juce::jmax (1.0f, travel);
    value_ = juce::jlimit (-1.0f, 1.0f, dragStartValue_ + delta * 2.0f);
    if (onChange_)
        onChange_ (value_);
    repaint();
}

void PitchWheel::mouseUp (const juce::MouseEvent&)
{
    dragging_ = false;
    value_ = 0.0f;
    if (onChange_)
        onChange_ (value_);
    repaint();
}

void PitchWheel::setValue (float normalizedValue)
{
    if (dragging_)
        return;
    const float clamped = juce::jlimit (-1.0f, 1.0f, normalizedValue);
    if (! juce::approximatelyEqual (clamped, value_))
    {
        value_ = clamped;
        repaint();
    }
}

ModWheel::ModWheel (std::function<void (float)> onChange)
    : onChange_ (std::move (onChange))
{
    addAndMakeVisible (label_);
    label_.setText ("MOD", juce::dontSendNotification);
    label_.setJustificationType (juce::Justification::centred);
    label_.setColour (juce::Label::textColourId, theme::inkSoft);
    label_.setFont (makeFont (theme::type::caption, true));
    setSize (42, 110);
}

ModWheel::~ModWheel() = default;

void ModWheel::resized()
{
    const float scaleHint = juce::jlimit (0.86f, 1.25f, static_cast<float> (getHeight()) / 104.0f);
    label_.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));
    label_.setBounds (getLocalBounds().removeFromBottom (15));
}

void ModWheel::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    repaint();
}

void ModWheel::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    repaint();
}

void ModWheel::paint (juce::Graphics& g)
{
    const auto track = getLocalBounds().toFloat().withTrimmedBottom (17.0f).reduced (5.0f, 3.0f);
    paintWheelSlot (g, track, value_, false, hovered_ || dragging_);
}

void ModWheel::mouseDown (const juce::MouseEvent& e)
{
    dragging_ = true;
    dragStartY_ = e.position.y;
    dragStartValue_ = value_;
}

void ModWheel::mouseDrag (const juce::MouseEvent& e)
{
    const float travel = static_cast<float> (getHeight()) - 28.0f;
    const float delta = (dragStartY_ - e.position.y) / juce::jmax (1.0f, travel);
    value_ = juce::jlimit (0.0f, 1.0f, dragStartValue_ + delta);
    if (onChange_)
        onChange_ (value_);
    repaint();
}

void ModWheel::mouseUp (const juce::MouseEvent&)
{
    dragging_ = false;
}

void ModWheel::setValue (float normalizedValue)
{
    if (dragging_)
        return;
    const float clamped = juce::jlimit (0.0f, 1.0f, normalizedValue);
    if (! juce::approximatelyEqual (clamped, value_))
    {
        value_ = clamped;
        repaint();
    }
}

// ============================================================================
// Stepper
// ============================================================================

Stepper::Stepper (juce::RangedAudioParameter& param, const juce::String& label)
    : param_ (param)
{
    addChildComponent (label_);
    label_.setText (label.isEmpty() ? param.getName (32).toUpperCase() : label, juce::dontSendNotification);
    label_.setJustificationType (juce::Justification::centred);
    label_.setColour (juce::Label::textColourId, theme::inkSoft);
    label_.setFont (makeFont (theme::type::caption, true));

    slider_.setRange (param.getNormalisableRange().start, param.getNormalisableRange().end, 1.0);
    slider_.setValue (param.convertFrom0to1 (param.getValue()), juce::dontSendNotification);
    slider_.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    attachment_ = std::make_unique<juce::SliderParameterAttachment> (param, slider_);

    param_.addListener (this);

    setTooltip ((label.isEmpty() ? param.getName (64) : juce::String (label))
                + ": drag or scroll to step the value");

    publishAccessibleNode (slider_, *this,
                           label.isEmpty() ? param.getName (32).toUpperCase() : juce::String (label),
                           "Drag or scroll to step the value");
    setWantsKeyboardFocus (true);

    setSize (90, 68);
}

Stepper::~Stepper()
{
    cancelPendingUpdate();
    param_.removeListener (this);
}

void Stepper::parameterValueChanged (int, float)
{
    triggerAsyncUpdate();
}

void Stepper::handleAsyncUpdate()
{
    repaint();
}

void Stepper::resized()
{
    const int w = getWidth();
    const int h = getHeight();
    slider_.setBounds (getLocalBounds());
    label_.setBounds (0, juce::jmax (0, h - 15), w, 15);

    const int boxW = juce::jlimit (58, juce::jmax (58, w - 6), 78);
    const int boxH = 26;
    const int dialSpaceH = h - 17;
    readoutRect_ = juce::Rectangle<int> ((w - boxW) / 2, (dialSpaceH - boxH) / 2 + 2, boxW, boxH);
}

void Stepper::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    repaint();
}

void Stepper::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    repaint();
}

void Stepper::paint (juce::Graphics& g)
{
    const auto r = readoutRect_.toFloat();
    const int value = juce::roundToInt (slider_.getValue());
    const float scaleHint = juce::jlimit (0.86f, 1.25f, static_cast<float> (getHeight()) / 66.0f);

    drawRecessedWell (g, r, theme::radius::sm,
                      hovered_ ? theme::panelEdgeHi : theme::panelEdge);

    g.setColour (hovered_ ? theme::ink : theme::inkSoft);
    g.setFont (makeFont (responsiveFontPt (theme::type::label, scaleHint), true));
    g.drawText ("-", r.withWidth (18.0f), juce::Justification::centred, false);
    g.drawText ("+", r.withLeft (r.getRight() - 18.0f), juce::Justification::centred, false);

    g.setColour (hovered_ ? theme::mintGlow : theme::displayOn);
    g.setFont (makeDisplayFont (responsiveFontPt (theme::type::body, scaleHint), true));
    g.drawText (juce::String (value).paddedLeft ('0', 2),
                r.reduced (16.0f, 0.0f), juce::Justification::centred, false);

    const auto legend = label_.getText();
    if (legend.isNotEmpty())
    {
        g.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));
        g.setColour (hovered_ ? theme::ink : theme::inkSoft);
        g.drawFittedText (legend, 1, juce::jmax (0, getHeight() - 15),
                          juce::jmax (1, getWidth() - 2), 15,
                          juce::Justification::centred, 1, 0.80f);
    }
}

void Stepper::mouseDown (const juce::MouseEvent& e)
{
    lastDragY_ = e.y;
    dragged_ = false;
    setMouseCursor (juce::MouseCursor::IBeamCursor);
}

void Stepper::mouseUp (const juce::MouseEvent& e)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
    if (! dragged_ && readoutRect_.contains (e.getPosition()))
    {
        if (e.getPosition().x < readoutRect_.getX() + 18)
            slider_.setValue (slider_.getValue() - 1.0, juce::sendNotificationSync);
        else if (e.getPosition().x > readoutRect_.getRight() - 18)
            slider_.setValue (slider_.getValue() + 1.0, juce::sendNotificationSync);
    }
}

void Stepper::mouseDrag (const juce::MouseEvent& e)
{
    if (std::abs (lastDragY_ - e.y) > 2.0f)
        dragged_ = true;

    const auto range = param_.getNormalisableRange();
    const float pixelsPerFullRange = 200.0f;
    float delta = (lastDragY_ - e.y) * (range.end - range.start) / pixelsPerFullRange;
    if (e.mods.isShiftDown())
        delta *= 0.1f;
    lastDragY_ = e.y;
    slider_.setValue (slider_.getValue() + delta, juce::sendNotificationSync);
}

void Stepper::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const auto range = param_.getNormalisableRange();
    const float interval = range.interval > 0.0f ? range.interval : 1.0f;
    const float direction = wheel.deltaY > 0.0f ? 1.0f : (wheel.deltaY < 0.0f ? -1.0f : 0.0f);
    if (std::abs (direction) < 0.5f)
        return;

    slider_.setValue (slider_.getValue() + direction * interval, juce::sendNotificationSync);
}

bool Stepper::keyPressed (const juce::KeyPress& key)
{
    const auto range = param_.getNormalisableRange();
    const float interval = range.interval > 0.0f ? range.interval : 1.0f;

    if (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::downKey))
    {
        slider_.setValue (slider_.getValue() - interval, juce::sendNotificationSync);
        return true;
    }
    if (key.isKeyCode (juce::KeyPress::rightKey) || key.isKeyCode (juce::KeyPress::upKey))
    {
        slider_.setValue (slider_.getValue() + interval, juce::sendNotificationSync);
        return true;
    }
    if (key.isKeyCode (juce::KeyPress::homeKey) || key.isKeyCode (juce::KeyPress::endKey))
    {
        slider_.setValue (key.isKeyCode (juce::KeyPress::homeKey) ? range.start : range.end,
                          juce::sendNotificationSync);
        return true;
    }
    return false;
}

void Stepper::paintOverChildren (juce::Graphics& g)
{
    if (hasKeyboardFocus (true))
        drawControlFocusRing (g, getLocalBounds());
}

void Stepper::focusGained (juce::Component::FocusChangeType) { repaint(); }
void Stepper::focusLost (juce::Component::FocusChangeType)   { repaint(); }

// ============================================================================
// PeakMeter
// ============================================================================

PeakMeter::PeakMeter()
{
    setTooltip ("Output peak with peak hold: the top segment latches red when the safety ceiling engages; click to reset");
}

PeakMeter::~PeakMeter() = default;

void PeakMeter::setLevel (float level)
{
    level_ = juce::jlimit (0.0f, 1.0f, level);
    peakHold_ = juce::jmax (level_, juce::jmax (0.0f, peakHold_ - peakHoldFall));
    if (level_ >= clipThreshold)
        clipped_ = true;
    repaint();
}

void PeakMeter::mouseDown (const juce::MouseEvent&)
{
    if (clipped_ || peakHold_ > level_)
    {
        clipped_ = false;
        peakHold_ = level_;
        repaint();
    }
}

void PeakMeter::paint (juce::Graphics& g)
{
    const auto well = getLocalBounds().toFloat().reduced (0.5f);
    drawRecessedWell (g, well, theme::radius::sm,
                      clipped_ ? theme::ledRed.withAlpha (0.85f) : theme::panelEdge);

    const auto inner = well.reduced (4.0f, 4.0f);
    const float gap = 2.0f;
    const float ledW = (inner.getWidth() - gap * static_cast<float> (numSegments - 1)) / static_cast<float> (numSegments);
    const int lit = juce::roundToInt (level_ * static_cast<float> (numSegments));
    const int holdIdx = (peakHold_ > 0.02f)
        ? juce::jlimit (0, numSegments - 1, juce::roundToInt (peakHold_ * static_cast<float> (numSegments)) - 1)
        : -1;

    for (int i = 0; i < numSegments; ++i)
    {
        const auto r = juce::Rectangle<float> (inner.getX() + static_cast<float> (i) * (ledW + gap),
                                               inner.getY(), ledW, inner.getHeight());
        const bool isClipSeg = (i == numSegments - 1);
        const bool on = i < lit || (isClipSeg && clipped_);
        const auto colour = isClipSeg                ? theme::ledRed
                          : (i >= numSegments - 4)   ? theme::ledHot
                                                     : theme::ledMint;
        g.setColour (on ? colour : theme::ledOff);
        g.fillRoundedRectangle (r, 1.5f);
        if (! on && i == holdIdx)
        {
            g.setColour (colour.withAlpha (0.85f));
            g.fillRoundedRectangle (r.withSizeKeepingCentre (juce::jmin (3.0f, r.getWidth()), r.getHeight()), 1.0f);
        }
    }
}

// ============================================================================
// GainReductionMeter
// ============================================================================

GainReductionMeter::GainReductionMeter()
{
    setTooltip ("Compressor gain reduction with a slow-falling peak hold; click to clear the hold");
}

GainReductionMeter::~GainReductionMeter() = default;

void GainReductionMeter::setReductionDb (float reductionDb)
{
    reductionDb_ = juce::jlimit (0.0f, 24.0f, reductionDb);
    peakHoldDb_ = juce::jlimit (reductionDb_, 24.0f, peakHoldDb_ - holdFallDb);
    repaint();
}

void GainReductionMeter::mouseDown (const juce::MouseEvent&)
{
    if (peakHoldDb_ > 0.0f)
    {
        peakHoldDb_ = reductionDb_;
        repaint();
    }
}

int GainReductionMeter::holdSegmentFor (int lit) const noexcept
{
    if (peakHoldDb_ <= 0.0f)
        return -1;

    const int hold = juce::jlimit (0, numSegments - 1,
                                   juce::roundToInt ((peakHoldDb_ / 24.0f) * static_cast<float> (numSegments)) - 1);
    return hold >= lit ? hold : -1;
}

void GainReductionMeter::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    drawRecessedWell (g, bounds, theme::radius::sm, theme::panelEdge);

    const auto inner = bounds.reduced (4.0f, 2.5f);
    constexpr float labelWidth = 18.0f;
    constexpr float gap = 2.0f;
    const auto ledArea = inner.withTrimmedLeft (labelWidth + 2.0f);
    const float ledWidth = (ledArea.getWidth() - gap * static_cast<float> (numSegments - 1)) / static_cast<float> (numSegments);
    const int lit = juce::jlimit (0, numSegments,
                                  juce::roundToInt ((reductionDb_ / 24.0f) * static_cast<float> (numSegments)));
    const int hold = holdSegmentFor (lit);

    const float scaleHint = juce::jlimit (0.86f, 1.25f, static_cast<float> (getHeight()) / 17.0f);
    g.setColour (theme::inkSoft);
    g.setFont (makeDisplayFont (responsiveFontPt (theme::type::caption, scaleHint), true));
    g.drawFittedText ("GR", inner.withWidth (labelWidth).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.8f);

    for (int i = 0; i < numSegments; ++i)
    {
        const auto segment = juce::Rectangle<float> (ledArea.getX() + static_cast<float> (i) * (ledWidth + gap),
                                                      ledArea.getY() + 1.0f,
                                                      ledWidth,
                                                      std::max (2.0f, ledArea.getHeight() - 2.0f));
        const auto colour = i >= numSegments - 1 ? theme::ledRed
                          : i >= numSegments - 3 ? theme::ledHot
                                                  : theme::ledMint;
        g.setColour (theme::ledOff);
        g.fillRoundedRectangle (segment, 1.2f);
        if (i < lit)
        {
            g.setColour (colour);
            g.fillRoundedRectangle (segment, 1.2f);
        }
        else if (i == hold)
        {
            g.setColour (theme::ledRed.withAlpha (0.85f));
            g.fillRoundedRectangle (segment.withSizeKeepingCentre (2.0f, segment.getHeight()), 0.8f);
        }
    }
}

// ============================================================================
// Keyboard
// ============================================================================

Keyboard::Keyboard()
{
    setSize (800, 110);
}

Keyboard::~Keyboard() = default;

void Keyboard::setKeyRange (int lowNote, int numKeys)
{
    keys_.clear();
    lit_.clear();
    numWhite_ = 0;

    static constexpr int isBlack[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
    for (int i = 0; i < numKeys; ++i)
    {
        const int note = lowNote + i;
        const int pc = ((note % 12) + 12) % 12;
        if (isBlack[pc] != 0)
            keys_.push_back ({ note, true, juce::jmax (0, numWhite_ - 1) });
        else
        {
            keys_.push_back ({ note, false, numWhite_ });
            ++numWhite_;
        }
    }
    repaint();
}

juce::Rectangle<int> Keyboard::boundsFor (const PianoKey& k) const
{
    const auto b = getLocalBounds().withTrimmedTop (3);
    const float whiteW = (numWhite_ > 0) ? static_cast<float> (b.getWidth()) / static_cast<float> (numWhite_) : 0.0f;

    if (! k.black)
    {
        const int x0 = b.getX() + static_cast<int> (std::floor (static_cast<float> (k.whiteIndex) * whiteW));
        const int x1 = b.getX() + static_cast<int> (std::floor (static_cast<float> (k.whiteIndex + 1) * whiteW));
        return { x0, b.getY(), juce::jmax (1, x1 - x0), b.getHeight() };
    }

    const int blackW = juce::jmax (6, static_cast<int> (std::lround (whiteW * 0.60f)));
    const int seamX = b.getX() + static_cast<int> (std::lround (static_cast<float> (k.whiteIndex + 1) * whiteW));
    const int blackH = static_cast<int> (std::lround (static_cast<float> (b.getHeight()) * 0.61f));
    return { seamX - blackW / 2, b.getY(), blackW, blackH };
}

int Keyboard::findNote (juce::Point<float> p) const
{
    for (const auto& k : keys_)
        if (k.black && boundsFor (k).toFloat().contains (p))
            return k.note;
    for (const auto& k : keys_)
        if (! k.black && boundsFor (k).toFloat().contains (p))
            return k.note;
    return -1;
}

void Keyboard::setNoteOn (int note, bool on)
{
    lit_.set (note, on);
    repaint();
}

bool Keyboard::isNoteLit (int note) const
{
    for (auto it = lit_.begin(); it != lit_.end(); ++it)
        if (it.getKey() == note)
            return it.getValue();

    return false;
}

void Keyboard::paint (juce::Graphics& g)
{
    g.fillAll (theme::body2);

    // Traditional crimson lacquer felt rail along the keybed top + soft depth shadow.
    g.setColour (theme::keyFelt);
    g.fillRect (0, 0, getWidth(), 3);

    for (const auto& k : keys_)
        if (! k.black)
        {
            const auto r = boundsFor (k).toFloat();
            const bool lit = lit_[k.note];
            const juce::Colour top = lit ? theme::mint : theme::knobCream;
            const juce::Colour bot = lit ? theme::mintDeep : juce::Colour (0xffcac1ac);
            g.setGradientFill (juce::ColourGradient (top, r.getTopLeft(), bot, r.getBottomLeft(), false));
            g.fillRoundedRectangle (r, 1.5f);
            // Soft shadow cast by the felt rail at the top of each white key.
            g.setColour (juce::Colour (0x24000000));
            g.fillRect (r.getX(), r.getY(), r.getWidth(), 3.0f);
            g.setColour (juce::Colour (0xff676e74));
            g.drawRoundedRectangle (r.reduced (0.25f), 1.5f, 0.75f);
        }

    for (const auto& k : keys_)
        if (k.black)
        {
            const auto r = boundsFor (k).toFloat();
            const bool lit = lit_[k.note];
            // 45-deg cast shadow onto adjacent white keys.
            g.setColour (juce::Colour (0x45000000));
            g.fillRoundedRectangle (r.translated (1.5f, 2.0f), 1.5f);

            const juce::Colour top = lit ? theme::mint : juce::Colour (0xff2c3641);
            const juce::Colour bot = lit ? theme::mintDeep : juce::Colour (0xff0c1117);
            g.setGradientFill (juce::ColourGradient (top, r.getTopLeft(), bot, r.getBottomLeft(), false));
            g.fillRoundedRectangle (r, 1.5f);
            g.setColour (lit ? theme::mintGlow : juce::Colour (0x38ffffff));
            g.drawVerticalLine (juce::roundToInt (r.getX() + 1.0f), r.getY() + 2.0f, r.getBottom() - 4.0f);
            g.setColour (lit ? theme::mintGlow : juce::Colour (0xff3f4d5b));
            g.drawRoundedRectangle (r.reduced (0.4f), 1.5f, 0.7f);
        }
}

void Keyboard::resized()
{
    repaint();
}

void Keyboard::mouseDown (const juce::MouseEvent& e)
{
    const int note = findNote (e.position);
    if (note >= 0)
    {
        pressedNote_ = note;
        setNoteOn (pressedNote_, true);
        if (noteCallback_)
            noteCallback_ (pressedNote_, true);
    }
}

void Keyboard::mouseDrag (const juce::MouseEvent& e)
{
    const int note = findNote (e.position);
    if (note == pressedNote_)
        return;

    if (pressedNote_ >= 0)
    {
        setNoteOn (pressedNote_, false);
        if (noteCallback_)
            noteCallback_ (pressedNote_, false);
    }

    pressedNote_ = note;
    if (pressedNote_ >= 0)
    {
        setNoteOn (pressedNote_, true);
        if (noteCallback_)
            noteCallback_ (pressedNote_, true);
    }
}

void Keyboard::mouseUp (const juce::MouseEvent&)
{
    if (pressedNote_ >= 0)
    {
        setNoteOn (pressedNote_, false);
        if (noteCallback_)
            noteCallback_ (pressedNote_, false);
        pressedNote_ = -1;
    }
}

// ============================================================================
// BankBrowser
// ============================================================================

BankBrowser::BankBrowser()
{
    addAndMakeVisible (headerLabel_);
    headerLabel_.setText ("SF2 PRESETS", juce::dontSendNotification);
    headerLabel_.setJustificationType (juce::Justification::centredLeft);
    headerLabel_.setColour (juce::Label::textColourId, theme::ink);
    headerLabel_.setFont (makeFont (theme::type::label, true));

    addAndMakeVisible (bankCombo_);
    bankCombo_.setColour (juce::ComboBox::backgroundColourId, theme::displayBg);
    bankCombo_.setColour (juce::ComboBox::textColourId, theme::displayOn);
    bankCombo_.setColour (juce::ComboBox::arrowColourId, theme::mint);
    bankCombo_.setColour (juce::PopupMenu::backgroundColourId, theme::panel);
    bankCombo_.setColour (juce::PopupMenu::textColourId, theme::ink);
    bankCombo_.setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::mintDeep);
    bankCombo_.setColour (juce::PopupMenu::highlightedTextColourId, theme::ink);
    bankCombo_.setJustificationType (juce::Justification::centredLeft);
    bankCombo_.setTextWhenNothingSelected ("BANK --");
    bankCombo_.setTextWhenNoChoicesAvailable ("NO BANKS");
    bankCombo_.setColour (juce::ComboBox::outlineColourId, theme::panelEdge);
    bankCombo_.onChange = [this]
    {
        const int sel = bankCombo_.getSelectedId() - 1;
        if (sel >= 0 && sel < static_cast<int> (banks_.size()))
            filterFor (banks_[static_cast<std::size_t> (sel)]);
    };

    addAndMakeVisible (list_);
    list_.setOutlineThickness (0);
    list_.setColour (juce::ListBox::backgroundColourId, theme::displayBg);
    list_.setColour (juce::ListBox::outlineColourId, theme::panelEdge);
    list_.getViewport()->setScrollBarsShown (true, false);
    list_.setRowHeight (24);

    addAndMakeVisible (emptyHint_);
    emptyHint_.setJustificationType (juce::Justification::centred);
    emptyHint_.setColour (juce::Label::textColourId, theme::inkSoft);
    emptyHint_.setFont (makeFont (theme::type::label, false));
    emptyHint_.setText ("Load a SoundFont (.sf2)\nto browse banks & programs",
                        juce::dontSendNotification);
}

BankBrowser::~BankBrowser() = default;

void BankBrowser::buildBanks()
{
    juce::SortedSet<int> seen;
    for (const auto& p : presets_)
        seen.add (p.bank);

    banks_.clear();
    bankCombo_.clear (juce::dontSendNotification);
    for (int b : seen)
    {
        banks_.push_back (b);
        bankCombo_.addItem ("BANK " + juce::String (b).paddedLeft ('0', 3),
                            static_cast<int> (banks_.size()));
    }

    selectedBank_ = banks_.empty() ? -1 : banks_.front();
    if (! banks_.empty())
        bankCombo_.setSelectedId (1, juce::dontSendNotification);
    else
        bankCombo_.setText ("BANK --", juce::dontSendNotification);
    filterFor (selectedBank_);
}

void BankBrowser::filterFor (int bank)
{
    selectedBank_ = bank;
    filtered_.clear();
    for (int i = 0; i < static_cast<int> (presets_.size()); ++i)
        if (presets_[static_cast<std::size_t> (i)].bank == bank)
            filtered_.push_back (i);
    list_.updateContent();
    list_.deselectAllRows();
    if (auto* vp = list_.getViewport())
        vp->setViewPosition (0, 0);
    repaint();
}

void BankBrowser::setPresets (std::vector<PresetEntry> presets)
{
    presets_ = std::move (presets);
    buildBanks();
    list_.setVisible (! filtered_.empty());
    emptyHint_.setVisible (filtered_.empty());
}

void BankBrowser::setCurrent (int bank, int program)
{
    if (! banks_.empty())
    {
        for (std::size_t i = 0; i < banks_.size(); ++i)
        {
            if (banks_[i] == bank && bankCombo_.getSelectedId() != static_cast<int> (i + 1))
            {
                bankCombo_.setSelectedId (static_cast<int> (i + 1), juce::dontSendNotification);
                filterFor (bank);
                break;
            }
        }
    }

    for (std::size_t row = 0; row < filtered_.size(); ++row)
    {
        const auto& p = presets_[static_cast<std::size_t> (filtered_[row])];
        if (p.bank == bank && p.program == program)
        {
            if (list_.getSelectedRow() != static_cast<int> (row))
            {
                juce::SparseSet<int> selection;
                selection.addRange ({ static_cast<int> (row), static_cast<int> (row) + 1 });
                list_.setSelectedRows (selection, juce::dontSendNotification);
                if (list_.getHeight() > 0)
                {
                    const int rowIdx = static_cast<int> (row);
                    if ((rowIdx + 1) * list_.getRowHeight() <= list_.getHeight())
                    {
                        list_.getVerticalScrollBar().setCurrentRangeStart (0.0, juce::dontSendNotification);
                        if (auto* vp = list_.getViewport())
                            vp->setViewPosition (0, 0);
                    }
                    else
                    {
                        list_.scrollToEnsureRowIsOnscreen (rowIdx);
                    }
                }
            }
            return;
        }
    }
}

int BankBrowser::getNumRows()
{
    return static_cast<int> (filtered_.size());
}

void BankBrowser::paintListBoxItem (int rowNumber, juce::Graphics& g, int width,
                                    int height, bool rowIsSelected)
{
    if (rowNumber < 0 || rowNumber >= static_cast<int> (filtered_.size()))
        return;

    const auto r = juce::Rectangle<int> (0, 0, width, height).reduced (2, 1).toFloat();
    const auto& p = presets_[static_cast<std::size_t> (filtered_[static_cast<std::size_t> (rowNumber)])];

    if (rowIsSelected)
    {
        g.setColour (juce::Colour (0xff152b3b));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (theme::mint);
        g.fillRect (r.getX(), r.getY() + 2.5f, 2.5f, r.getHeight() - 5.0f);
        g.setColour (theme::ink);
    }
    else
    {
        g.setColour ((rowNumber % 2 != 0) ? juce::Colour (0xff0c151f) : theme::displayBg);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (theme::ink.withAlpha (0.82f));
    }

    const auto num = juce::String (p.bank).paddedLeft ('0', 2) + ":"
                     + juce::String (p.program).paddedLeft ('0', 3);
    g.setFont (makeDisplayFont (theme::type::caption, true));
    g.drawText (num, 8, 0, 50, height, juce::Justification::centredLeft, false);
    g.setFont (makeFont (theme::type::label, rowIsSelected));
    g.drawText (p.name, 60, 0, width - 66, height, juce::Justification::centredLeft, true);
}

void BankBrowser::selectedRowsChanged (int lastRowChanged)
{
    if (lastRowChanged < 0 || lastRowChanged >= static_cast<int> (filtered_.size()))
        return;
    const auto& p = presets_[static_cast<std::size_t> (filtered_[static_cast<std::size_t> (lastRowChanged)])];
    if (onSelect_)
        onSelect_ (p.bank, p.program);
}

void BankBrowser::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    drawLitPlate (g, bounds, theme::radius::md, theme::panelPrimary, theme::panelEdgeHi, true);

    g.setColour (theme::mint);
    g.fillRoundedRectangle (10.0f, 7.0f, 3.0f, 11.0f, 1.5f);
    g.setColour (theme::panelRule);
    g.drawLine (10.0f, 24.5f, bounds.getWidth() - 10.0f, 24.5f, 1.0f);

    // Subtle recessed well behind the preset list / empty hint.
    const auto listBounds = list_.getBounds().toFloat();
    if (! listBounds.isEmpty())
        drawRecessedWell (g, listBounds, theme::radius::sm, theme::panelRule);
}

void BankBrowser::resized()
{
    const float scaleHint = juce::jlimit (0.86f, 1.25f, static_cast<float> (getWidth()) / 216.0f);
    headerLabel_.setFont (makeFont (responsiveFontPt (theme::type::label, scaleHint), true));
    emptyHint_.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), false));

    auto b = getLocalBounds().reduced (theme::space::s8, theme::space::s4);
    headerLabel_.setBounds (b.removeFromTop (18).withTrimmedLeft (12));
    b.removeFromTop (theme::space::s8);
    bankCombo_.setBounds (b.removeFromTop (24));
    b.removeFromTop (theme::space::s8);
    list_.setBounds (b);
    emptyHint_.setBounds (b.reduced (theme::space::s8));
    if (list_.getHeight() > 0)
    {
        list_.updateContent();
        const int sel = list_.getSelectedRow();
        if (sel < 0 || (sel + 1) * list_.getRowHeight() <= list_.getHeight())
        {
            list_.getVerticalScrollBar().setCurrentRangeStart (0.0, juce::dontSendNotification);
            if (auto* vp = list_.getViewport())
                vp->setViewPosition (0, 0);
            list_.updateContent();
        }
        else
        {
            list_.scrollToEnsureRowIsOnscreen (sel);
        }
    }
}

// ============================================================================
// EnvelopeGraph
// ============================================================================

EnvelopeGraph::EnvelopeGraph (juce::RangedAudioParameter& attack,
                              juce::RangedAudioParameter& decay,
                              juce::RangedAudioParameter& sustain,
                              juce::RangedAudioParameter& release)
    : params_ { &attack, &decay, &sustain, &release }
{
    for (size_t i = 0; i < params_.size(); ++i)
    {
        sliders_[i].setRange (params_[i]->getNormalisableRange().start,
                              params_[i]->getNormalisableRange().end, 0.01);
        sliders_[i].setValue (params_[i]->getValue(), juce::dontSendNotification);
        attachments_[i] = std::make_unique<juce::SliderParameterAttachment> (*params_[i], sliders_[i]);
        params_[i]->addListener (this);
    }
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

EnvelopeGraph::~EnvelopeGraph()
{
    cancelPendingUpdate();
    for (auto* p : params_)
        p->removeListener (this);
}

juce::Point<float> EnvelopeGraph::pointFor (int stage, juce::Rectangle<float> area) const
{
    const float a = static_cast<float> (sliders_[0].getValue() / 100.0);
    const float d = static_cast<float> (sliders_[1].getValue() / 100.0);
    const float s = static_cast<float> (sliders_[2].getValue() / 100.0);
    const float r = static_cast<float> (sliders_[3].getValue() / 100.0);
    const float x1 = area.getX() + area.getWidth() * 0.04f;
    const float x2 = x1 + area.getWidth() * (0.14f + a * 0.18f);
    const float x3 = x2 + area.getWidth() * (0.18f + d * 0.20f);
    const float x4 = area.getRight() - area.getWidth() * (0.08f + r * 0.16f);
    const float yTop = area.getY() + area.getHeight() * 0.14f;
    const float yBase = area.getBottom() - area.getHeight() * 0.27f;
    const float ySus  = yBase - area.getHeight() * (s * 0.56f);
    switch (stage)
    {
        case 0: return { x1, yBase };
        case 1: return { x2, yTop };
        case 2: return { x3, ySus };
        default: return { x4, yBase };
    }
}

void EnvelopeGraph::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f);
    drawRecessedWell (g, area, theme::radius::sm, theme::panelEdge);

    // Subtle sumi-e night backdrop behind the interactive ADSR trace.
    drawSumieLandscape (g, area.reduced (1.0f), 0.26f);

    // Re-stroke frame crisp over backdrop.
    g.setColour (theme::panelEdge);
    g.drawRoundedRectangle (area, theme::radius::sm, 1.0f);

    const auto plot = area.reduced (6.0f, 3.0f);
    const auto p0 = pointFor (0, plot);
    const auto pA = pointFor (1, plot);
    const auto pD = pointFor (2, plot);
    const auto pR = pointFor (3, plot);

    // Subtle shaded wash beneath the ADSR trace.
    juce::Path fill;
    fill.startNewSubPath (p0);
    fill.lineTo (pA);
    fill.lineTo (pD);
    fill.lineTo (pR);
    fill.closeSubPath();
    juce::ColourGradient wash (theme::mint.withAlpha (0.20f), plot.getTopLeft(),
                               theme::mint.withAlpha (0.02f), plot.getBottomLeft(), false);
    g.setGradientFill (wash);
    g.fillPath (fill);

    juce::Path curve;
    curve.startNewSubPath (p0);
    curve.lineTo (pA);
    curve.lineTo (pD);
    curve.lineTo (pR);
    g.setColour (theme::mintGlow.withAlpha (0.20f));
    g.strokePath (curve, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved));
    g.setColour (theme::displayOn);
    g.strokePath (curve, juce::PathStrokeType (1.85f, juce::PathStrokeType::curved));

    // Three handles sit on the anchors whose position encodes their value:
    // the peak (A), the decay end (D) and the release end (R). The sustain
    // level is the height of the decay end, so it is dragged on D vertically.
    const auto drawHandle = [&] (juce::Point<float> p, int stage)
    {
        const bool active = (stage == activeStage_);
        g.setColour (juce::Colour (0xa8000000));
        g.fillEllipse (p.x - 4.4f, p.y - 3.8f, 8.8f, 8.8f);
        g.setColour (active ? theme::hot : theme::knobCream);
        g.fillEllipse (p.x - 3.4f, p.y - 3.4f, 6.8f, 6.8f);
        g.setColour (active ? theme::ink : theme::displayBg);
        g.fillEllipse (p.x - 1.3f, p.y - 1.3f, 2.6f, 2.6f);
    };
    drawHandle (pA, 1);
    drawHandle (pD, 2);
    drawHandle (pR, 3);

    // Non-overlapping stage labels pinned safely inside the frame along the bottom rail.
    const float scaleHint = juce::jlimit (0.86f, 1.25f, area.getWidth() / 240.0f);
    g.setColour (theme::inkSoft);
    g.setFont (makeFont (responsiveFontPt (theme::type::caption, scaleHint), true));
    const float lblH = 12.0f;
    const float baseLblY = area.getBottom() - lblH - 1.5f;
    const auto drawStageLabel = [&] (const char* text, float cx)
    {
        const float clampedX = juce::jlimit (area.getX() + 10.0f, area.getRight() - 10.0f, cx);
        g.drawText (text, juce::Rectangle<float> (clampedX - 8.0f, baseLblY, 16.0f, lblH),
                    juce::Justification::centred, false);
    };
    drawStageLabel ("A", (p0.x + pA.x) * 0.5f);
    drawStageLabel ("D", (pA.x + pD.x) * 0.5f);
    drawStageLabel ("S", (pD.x + pR.x) * 0.5f);
    drawStageLabel ("R", juce::jmin (area.getRight() - 12.0f, pR.x + 8.0f));
}

void EnvelopeGraph::mouseDown (const juce::MouseEvent& e)
{
    const auto plot = getLocalBounds().toFloat().reduced (7.0f, 4.0f);
    activeStage_ = -1;
    float best = 14.0f;
    for (int i = 1; i < 4; ++i)
    {
        const auto d = e.position.getDistanceFrom (pointFor (i, plot));
        if (d < best) { best = d; activeStage_ = i; }
    }
    repaint();
}

void EnvelopeGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (activeStage_ < 1)
        return;

    const auto plot = getLocalBounds().toFloat().reduced (7.0f, 4.0f);
    const auto x = (e.position.x - plot.getX()) / juce::jmax (1.0f, plot.getWidth());
    const auto y = (e.position.y - plot.getY()) / juce::jmax (1.0f, plot.getHeight());

    const auto setNormalised = [this] (size_t index, float value)
    {
        const auto& range = params_[index]->getNormalisableRange();
        sliders_[index].setValue (range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, value)),
                                  juce::sendNotificationSync);
    };

    // pointFor places the handles at these fractions of the plot, so the drag
    // inverts that placement. Mapping the whole width to one parameter made a
    // grabbed handle jump to wherever it sat.
    switch (activeStage_)
    {
        case 1:
            setNormalised (0, (x - 0.18f) / 0.18f);
            break;
        case 2:
        {
            const float attack = static_cast<float> (params_[0]->convertTo0to1 (
                static_cast<float> (sliders_[0].getValue())));
            setNormalised (1, (x - 0.36f - 0.18f * attack) / 0.20f);
            setNormalised (2, (0.73f - y) / 0.56f);
            break;
        }
        case 3:
            setNormalised (3, (0.92f - x) / 0.16f);
            break;
        default:
            break;
    }
    repaint();
}

void EnvelopeGraph::mouseUp (const juce::MouseEvent&)
{
    activeStage_ = -1;
    repaint();
}

void EnvelopeGraph::parameterValueChanged (int, float)
{
    triggerAsyncUpdate();
}

// ============================================================================
// RomplerEditor
// ============================================================================

RomplerEditor::RomplerEditor (RomplerProcessor& processorRef)
    : juce::AudioProcessorEditor (processorRef),
      processor_ (processorRef),
      presetLibrary_ (PresetStorage::userLibraryDirectory(), PresetStorage::factoryLibraryDirectory()),
      voiceBox_ ("VOICE", "SATURATION, FILTER & POLY", SectionBox::Tier::primary),
      busBox_ ("BUS", "TAPE, FOLD & OUT", SectionBox::Tier::secondary),
      compBox_ ("COMP", {}, SectionBox::Tier::secondary),
      envBox_ ("ENVELOPE", "ADSR", SectionBox::Tier::secondary),
      fxBox_ ("FX", juce::String::fromUTF8 ("CHORUS  \xc2\xb7  REVERB  \xc2\xb7  PING-PONG DELAY"), SectionBox::Tier::utility),
      lnf_ (std::make_unique<DeckLookAndFeel>())
{
    setLookAndFeel (lnf_.get());
    tooltipWindow_ = std::make_unique<juce::TooltipWindow> (this, 700);
    setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);

    addChildComponent (brandTitle_);
    brandTitle_.setText ("Aoi YUME", juce::dontSendNotification);
    brandTitle_.setJustificationType (juce::Justification::centredLeft);
    brandTitle_.setColour (juce::Label::textColourId, theme::ink);
    brandTitle_.setFont (makeFont (theme::type::title, true));

    addAndMakeVisible (brandSub2_);
    brandSub2_.setText (juce::String::fromUTF8 ("BLUE DREAM  \xc2\xb7  SF2 ROMPLER"), juce::dontSendNotification);
    brandSub2_.setJustificationType (juce::Justification::centredLeft);
    brandSub2_.setColour (juce::Label::textColourId, theme::mint);
    brandSub2_.setFont (makeDisplayFont (theme::type::caption, true));

    addAndMakeVisible (presetName_);
    presetName_.setJustificationType (juce::Justification::centredLeft);
    presetName_.setColour (juce::Label::textColourId, theme::ink);
    presetName_.setColour (juce::Label::backgroundColourId, theme::displayBg);
    presetName_.setFont (makeDisplayFont (theme::type::body, true));
    presetName_.setText ("  UNTITLED", juce::dontSendNotification);
    presetName_.setDescription ("Current preset; a star marks unsaved changes");

    addAndMakeVisible (presetDirtyIndicator_);
    presetDirtyIndicator_.setJustificationType (juce::Justification::centred);
    presetDirtyIndicator_.setColour (juce::Label::textColourId, theme::hot);
    presetDirtyIndicator_.setFont (makeDisplayFont (theme::type::subhead, true));
    presetDirtyIndicator_.setText ("", juce::dontSendNotification);

    addAndMakeVisible (presetButton_);
    presetButton_.onClick = [this] { openPresetBrowser(); };
    presetButton_.setDescription ("Open the preset library: name search and category filter");

    addAndMakeVisible (voiceBox_);
    addAndMakeVisible (busBox_);
    addAndMakeVisible (compBox_);
    addAndMakeVisible (envBox_);
    addAndMakeVisible (fxBox_);

    auto& apvts = processor_.getValueTreeState();
    // Hero tier + warm amber accent reserved strictly for nonlinear drive/saturation.
    controls_[0]  = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::voiceDrive)), true, Knob::Tier::hero);
    controls_[1]  = std::make_unique<Switch>  (*dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ParamIDs::voiceCurve)));
    controls_[2]  = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::voiceVelToDrive)), false, Knob::Tier::standard);
    controls_[3]  = std::make_unique<Toggle>  (*dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ParamIDs::voiceFilterRouting)));
    controls_[4]  = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::voiceFilterOffset)), false, Knob::Tier::standard);
    controls_[5]  = std::make_unique<Stepper> (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::polyLimit)));
    controls_[6]  = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::busTapeDrive)), true, Knob::Tier::standard);
    controls_[7]  = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::busFold)), true, Knob::Tier::standard);
    controls_[29] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::busFilterCutoff)), false, Knob::Tier::standard);
    controls_[30] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::busFilterResonance)), false, Knob::Tier::standard);
    controls_[8]  = std::make_unique<Switch>  (*dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ParamIDs::busOsFactor)), juce::String(), true);
    controls_[9]  = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::outTrim)), false, Knob::Tier::standard);
    controls_[10] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::outMix)), false, Knob::Tier::standard);
    controls_[11] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::fxChorusRate)), false, Knob::Tier::utility);
    controls_[12] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::fxChorusDepth)), false, Knob::Tier::utility);
    controls_[13] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::fxChorusMix)), false, Knob::Tier::utility);
    controls_[14] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::fxReverbRoom)), false, Knob::Tier::utility);
    controls_[15] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::fxReverbDamp)), false, Knob::Tier::utility);
    controls_[16] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::fxReverbMix)), false, Knob::Tier::utility);
    controls_[27] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::fxDelayMix)), false, Knob::Tier::utility);
    controls_[28] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::fxDelayFeedback)), false, Knob::Tier::utility);
    controls_[17] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::envAttack)), false, Knob::Tier::standard);
    controls_[18] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::envDecay)), false, Knob::Tier::standard);
    controls_[19] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::envSustain)), false, Knob::Tier::standard);
    controls_[20] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::envRelease)), false, Knob::Tier::standard);
    controls_[21] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::compThreshold)), false, Knob::Tier::utility);
    controls_[22] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::compRatio)), false, Knob::Tier::utility);
    controls_[23] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::compAttack)), false, Knob::Tier::utility);
    controls_[24] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::compRelease)), false, Knob::Tier::utility);
    controls_[25] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::compMakeup)), false, Knob::Tier::utility);
    controls_[26] = std::make_unique<Knob>    (*dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::compMix)), false, Knob::Tier::utility);
    controls_[31] = std::make_unique<Toggle>  (*dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ParamIDs::voiceLegato)), juce::String(), true);
    envGraph_ = std::make_unique<EnvelopeGraph> (
        *dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::envAttack)),
        *dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::envDecay)),
        *dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::envSustain)),
        *dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamIDs::envRelease)));

    for (auto& c : controls_)
        if (c)
            addAndMakeVisible (*c);

    // Panel reading order (VOICE -> BUS -> COMP -> ENV -> FX).
    const int panelOrder[] = {
        0, 2, 4, 5, 31, 1, 3,
        6, 7, 29, 30, 8, 9, 10,
        21, 22, 23, 24, 25, 26,
        17, 18, 19, 20,
        11, 12, 13, 14, 15, 16, 28, 27
    };

    int order = 1;
    for (const auto idx : panelOrder)
        if (auto* control = controls_[static_cast<std::size_t> (idx)].get())
            control->setExplicitFocusOrder (order++);

    for (int i = 0; i < static_cast<int> (controls_.size()); ++i)
        if (auto* control = controls_[static_cast<std::size_t> (i)].get())
            if (control->getExplicitFocusOrder() == 0)
                control->setExplicitFocusOrder (order++);

    addAndMakeVisible (*envGraph_);

    addAndMakeVisible (compPathLabel_);
    compPathLabel_.setText ("POST BUS", juce::dontSendNotification);
    compPathLabel_.setJustificationType (juce::Justification::centredLeft);
    compPathLabel_.setColour (juce::Label::textColourId, theme::inkMuted);
    compPathLabel_.setFont (makeFont (theme::type::caption, false));
    addAndMakeVisible (gainReductionMeter_);

    const auto setKnobLabel = [] (std::unique_ptr<juce::Component>& c, const juce::String& s)
    {
        if (auto* k = dynamic_cast<Knob*> (c.get()))
            k->setNameOverride (s);
    };
    const auto setChoiceLabel = [] (std::unique_ptr<juce::Component>& c, const juce::String& s)
    {
        if (auto* sw = dynamic_cast<Switch*> (c.get()))
            sw->setLabel (s);
        if (auto* t = dynamic_cast<Toggle*> (c.get()))
            t->setLabel (s);
        if (auto* st = dynamic_cast<Stepper*> (c.get()))
            st->setLabel (s);
    };
    setKnobLabel (controls_[0], "DRIVE");
    setChoiceLabel (controls_[1], "CURVE");
    setKnobLabel (controls_[2], "VELOCITY > DRIVE");
    setChoiceLabel (controls_[3], "FILTER ROUTE");
    setKnobLabel (controls_[4], "FILTER OFFSET");
    setChoiceLabel (controls_[5], "POLYPHONY");
    setKnobLabel (controls_[6], "TAPE DRIVE");
    setKnobLabel (controls_[7], "FOLD");
    setKnobLabel (controls_[29], "FILTER CUTOFF");
    setKnobLabel (controls_[30], "RESONANCE");
    setChoiceLabel (controls_[8], "");
    setKnobLabel (controls_[9], "OUTPUT TRIM");
    setKnobLabel (controls_[10], "OUTPUT MIX");
    setKnobLabel (controls_[11], "CHORUS RATE");
    setKnobLabel (controls_[12], "CHORUS DEPTH");
    setKnobLabel (controls_[13], "CHORUS MIX");
    setKnobLabel (controls_[14], "REVERB ROOM");
    setKnobLabel (controls_[15], "REVERB DAMP");
    setKnobLabel (controls_[16], "REVERB MIX");
    setKnobLabel (controls_[28], "PING-PONG FEEDBACK");
    setKnobLabel (controls_[27], "DELAY MIX");
    setKnobLabel (controls_[17], "ATTACK");
    setKnobLabel (controls_[18], "DECAY");
    setKnobLabel (controls_[19], "SUSTAIN");
    setKnobLabel (controls_[20], "RELEASE");
    setKnobLabel (controls_[21], "THRESHOLD");
    setKnobLabel (controls_[22], "RATIO");
    setKnobLabel (controls_[23], "ATTACK");
    setKnobLabel (controls_[24], "RELEASE");
    setKnobLabel (controls_[25], "MAKEUP");
    setKnobLabel (controls_[26], "COMP MIX");
    setChoiceLabel (controls_[31], "LEGATO");

    const auto setKnobAccessibleName = [] (std::unique_ptr<juce::Component>& c, const juce::String& s)
    {
        if (auto* k = dynamic_cast<Knob*> (c.get()))
            k->setAccessibleName (s);
    };
    setKnobAccessibleName (controls_[17], "Envelope Attack");
    setKnobAccessibleName (controls_[20], "Envelope Release");
    setKnobAccessibleName (controls_[23], "Compressor Attack");
    setKnobAccessibleName (controls_[24], "Compressor Release");

    // SoundFont & output dock.
    addAndMakeVisible (sfLabel_);
    sfLabel_.setText ("SOUNDFONT", juce::dontSendNotification);
    sfLabel_.setJustificationType (juce::Justification::centredLeft);
    sfLabel_.setColour (juce::Label::textColourId, theme::mint);
    sfLabel_.setFont (makeFont (theme::type::caption, true));

    addAndMakeVisible (sfDisplay_);
    sfDisplay_.setJustificationType (juce::Justification::centredLeft);
    sfDisplay_.setColour (juce::Label::textColourId, theme::ink);
    sfDisplay_.setColour (juce::Label::backgroundColourId, theme::displayBg);
    sfDisplay_.setFont (makeDisplayFont (theme::type::body, false));
    refreshDisplay();

    addAndMakeVisible (bankDigits_);
    bankDigits_.setJustificationType (juce::Justification::centred);
    bankDigits_.setColour (juce::Label::textColourId, theme::displayOn);
    bankDigits_.setColour (juce::Label::backgroundColourId, theme::displayBg);
    bankDigits_.setFont (makeDisplayFont (theme::type::body, true));
    updateBankDigits();

    addAndMakeVisible (outputLabel_);
    outputLabel_.setText ("OUT", juce::dontSendNotification);
    outputLabel_.setJustificationType (juce::Justification::centredRight);
    outputLabel_.setColour (juce::Label::textColourId, theme::inkSoft);
    outputLabel_.setFont (makeFont (theme::type::caption, true));

    addAndMakeVisible (loadButton_);
    loadButton_.onClick = [this] { onLoadButtonClicked(); };
    loadButton_.setDescription ("Load a SoundFont file (.sf2)");

    addAndMakeVisible (peakMeter_);

    bankBrowser_ = std::make_unique<BankBrowser>();
    bankBrowser_->setOnSelect ([this] (int bank, int program) {
        processor_.selectPreset (bank, program);
        for (auto& control : controls_)
            if (auto* knob = dynamic_cast<Knob*> (control.get()))
                knob->syncFromParameter();
        updateBankDigits();
    });
    addAndMakeVisible (*bankBrowser_);

    presetOverlay_ = std::make_unique<PresetBrowserOverlay> (presetLibrary_);
    presetOverlay_->onLoadRequested = [this] (juce::String uuid) { loadPresetUuid (uuid); };
    presetOverlay_->onDirtyChoice = [this] (juce::String uuid, PresetBrowserOverlay::DirtyChoice choice)
    {
        handlePresetDirtyChoice (uuid, choice);
    };
    presetOverlay_->onCloseRequested = [this] { closePresetBrowser(); };
    presetLibrary_.onCatalogueChanged = [this]
    {
        if (presetOverlay_)
            presetOverlay_->refresh();
    };
    addAndMakeVisible (*presetOverlay_);
    presetOverlay_->setVisible (false);

    addAndMakeVisible (keyboard_);
    keyboard_.setKeyRange (36, 53);
    keyboard_.setNoteCallback ([this] (int note, bool on) {
        processor_.postNote (note, on, 100);
    });

    pitchWheel_ = std::make_unique<PitchWheel> ([this] (float v) { processor_.postPitchWheel (v); });
    modWheel_   = std::make_unique<ModWheel>   ([this] (float v) { processor_.postModWheel (v); });
    addAndMakeVisible (*pitchWheel_);
    addAndMakeVisible (*modWheel_);

    setResizable (true, true);
    setResizeLimits (kMinimumWidth, kMinimumHeight, kMaximumWidth, kMaximumHeight);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (kDesignAspectRatio);

    setSize (juce::roundToInt (kDesignWidth), juce::roundToInt (kDesignHeight));
    refreshPresetList();

    startTimerHz (20);
    activePreset_ = processor_.capturePreset();
    hasActivePreset_ = true;
    refreshPresetHeader();
}

RomplerEditor::~RomplerEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Rectangle<float> RomplerEditor::skinCanvasBounds() const noexcept
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.isEmpty())
        return {};

    const float scale = juce::jmin (bounds.getWidth() / kDesignWidth,
                                    bounds.getHeight() / kDesignHeight);
    const float width = kDesignWidth * juce::jmax (0.0f, scale);
    const float height = kDesignHeight * juce::jmax (0.0f, scale);
    return { bounds.getX() + (bounds.getWidth() - width) * 0.5f,
             bounds.getY() + (bounds.getHeight() - height) * 0.5f,
             width, height };
}

juce::Rectangle<int> RomplerEditor::getSkinCanvasBoundsForTesting() const noexcept
{
    return skinCanvasBounds().toNearestInt();
}

void RomplerEditor::setPresetHeaderDocument (const PresetDocument& document)
{
    activePreset_ = document;
    hasActivePreset_ = true;
    presetDirty_ = false;
    refreshPresetHeader();
}

void RomplerEditor::markPresetHeaderSaved()
{
    if (! hasActivePreset_)
        return;
    const auto name = activePreset_.name;
    activePreset_ = processor_.capturePreset();
    activePreset_.name = name;
    presetDirty_ = false;
    refreshPresetHeader();
}

void RomplerEditor::refreshPresetHeader()
{
    if (! hasActivePreset_)
        return;
    const auto name = activePreset_.name.isEmpty() ? juce::String ("UNTITLED") : activePreset_.name;
    presetName_.setText ("  " + name, juce::dontSendNotification);
    presetDirtyIndicator_.setText (presetDirty_ ? "*" : "", juce::dontSendNotification);
}

void RomplerEditor::openPresetBrowser()
{
    if (! presetOverlay_)
        return;

    presetLibrary_.rescan();
    presetOverlay_->setDirty (presetDirty_);
    presetOverlay_->setBounds (getLocalBounds());
    presetOverlay_->setVisible (true);
    presetOverlay_->toFront (false);
}

void RomplerEditor::closePresetBrowser()
{
    if (presetOverlay_)
        presetOverlay_->setVisible (false);
}

void RomplerEditor::loadPresetUuid (const juce::String& uuid)
{
    const auto* entry = presetLibrary_.findByUuid (uuid);
    if (entry == nullptr)
        return;

    const auto resolved = presetLibrary_.resolveSoundFont (entry->document);
    if (resolved.status == SoundFontResolver::Status::missing
        || processor_.applyPreset (entry->document, resolved.file) != RomplerProcessor::ApplyStatus::ok)
        return;

    setPresetHeaderDocument (entry->document);
    for (auto& control : controls_)
        if (auto* knob = dynamic_cast<Knob*> (control.get()))
            knob->syncFromParameter();
    refreshDisplay();
    refreshPresetList();
    if (presetOverlay_)
        presetOverlay_->setCurrentUuid (uuid);
    closePresetBrowser();
}

void RomplerEditor::handlePresetDirtyChoice (const juce::String& uuid,
                                             PresetBrowserOverlay::DirtyChoice choice)
{
    if (choice == PresetBrowserOverlay::DirtyChoice::cancel)
        return;

    if (choice == PresetBrowserOverlay::DirtyChoice::save)
    {
        juce::String savedUuid;
        const auto name = activePreset_.name.isEmpty() ? juce::String ("UNTITLED") : activePreset_.name;
        if (presetLibrary_.saveAs (processor_.capturePreset(), name, savedUuid) != LibraryStatus::ok)
            return;
        markPresetHeaderSaved();
    }

    loadPresetUuid (uuid);
}

void RomplerEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::body2);

    const auto canvas = skinCanvasBounds();
    if (canvas.isEmpty())
        return;

    const float s = canvas.getWidth() / kDesignWidth;
    const auto R = [&] (float x, float y, float w, float h)
    {
        return juce::Rectangle<float> (canvas.getX() + x * s, canvas.getY() + y * s, w * s, h * s);
    };

    const auto face = canvas.reduced (4.0f * s);
    drawLitPlate (g, face, theme::radius::lg * s, theme::body, theme::bodyEdge, true);

    // Restrained maker's seal beside the script signature.
    drawMakerSeal (g, R (16.0f, 18.0f, 22.0f, 22.0f));

    // Moonlit signature halo + crisp cursive brand engraving.
    const auto sigRect = R (46.0f, 12.0f, 146.0f, 30.0f);
    juce::ColourGradient halo (theme::mintGlow.withAlpha (0.14f), sigRect.getCentre(),
                               juce::Colour (0x0010171f), sigRect.getTopLeft(), true);
    g.setGradientFill (halo);
    g.fillRoundedRectangle (sigRect.expanded (16.0f * s, 6.0f * s), theme::radius::lg * s);

    const auto sigFont = juce::Font (juce::FontOptions ("Snell Roundhand", theme::type::title * s, juce::Font::italic)
                                         .withKerningFactor (0.02f));
    g.setFont (sigFont);
    g.setColour (juce::Colour (0x90000000));
    g.drawFittedText ("Aoi YUME", sigRect.translated (0.0f, 1.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.9f);
    g.setColour (theme::ink);
    g.drawFittedText ("Aoi YUME", sigRect.toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.9f);

    // Architectural header divider with celadon anchor bar.
    const float ruleY = canvas.getY() + 56.0f * s;
    g.setColour (theme::panelRule);
    g.drawLine (canvas.getX() + 16.0f * s, ruleY, canvas.getRight() - 16.0f * s, ruleY, 1.0f);
    g.setColour (theme::mintDeep);
    g.fillRect (canvas.getX() + 16.0f * s, ruleY - 0.5f, 48.0f * s, 1.5f);

    // SoundFont dock well & performance wheel housing.
    if (! dockRect_.isEmpty())
        drawLitPlate (g, dockRect_.toFloat(), theme::radius::md * s, theme::panelUtility, theme::bodyEdge, false);

    if (! wheelWellRect_.isEmpty())
        drawLitPlate (g, wheelWellRect_.toFloat(), theme::radius::md * s, theme::panelUtility, theme::bodyEdge, false);

    const auto drawFrame = [&g] (juce::Rectangle<int> bounds)
    {
        if (bounds.isEmpty())
            return;
        const auto bf = bounds.toFloat().reduced (0.5f);
        g.setColour (juce::Colour (0x40000000));
        g.drawHorizontalLine (juce::roundToInt (bf.getY() + 1.0f), bf.getX() + 4.0f, bf.getRight() - 4.0f);
        g.setColour (theme::panelEdge);
        g.drawRoundedRectangle (bf, theme::radius::sm, 1.0f);
    };
    drawFrame (presetName_.getBounds());
    drawFrame (sfDisplay_.getBounds());
    drawFrame (bankDigits_.getBounds());
}

void RomplerEditor::paintOverChildren (juce::Graphics& g)
{
    const auto canvas = skinCanvasBounds();
    if (canvas.isEmpty())
        return;

    const float s = canvas.getWidth() / kDesignWidth;

    // Nocturne sumi-e mountain & moonlight window inside VOICE (above voiceBox_).
    if (! nocturneRect_.isEmpty() && (presetOverlay_ == nullptr || ! presetOverlay_->isVisible()))
    {
        const auto noct = nocturneRect_.toFloat();
        drawSumieLandscape (g, noct, 0.94f);

        // Recessed inner shadow & refined obsidian bezel.
        g.setColour (juce::Colour (0x66000000));
        g.drawHorizontalLine (juce::roundToInt (noct.getY() + 1.0f), noct.getX() + 4.0f, noct.getRight() - 4.0f);
        g.setColour (theme::panelEdgeHi.withAlpha (0.80f));
        g.drawRoundedRectangle (noct.reduced (0.5f), theme::radius::sm, 1.0f);

        // Subtle live engine status engraving in bottom-left corner of the nocturne window.
        const auto& apvts = processor_.getValueTreeState();
        const int osIdx = apvts.getRawParameterValue (ParamIDs::busOsFactor) != nullptr
            ? juce::jlimit (0, Choices::osFactor.size() - 1,
                            static_cast<int> (apvts.getRawParameterValue (ParamIDs::busOsFactor)->load()))
            : 2;
        const int poly = apvts.getRawParameterValue (ParamIDs::polyLimit) != nullptr
            ? juce::roundToInt (apvts.getRawParameterValue (ParamIDs::polyLimit)->load())
            : 32;
        const auto badge = Choices::osFactor[osIdx].toUpperCase()
                         + juce::String::fromUTF8 (" OS  \xc2\xb7  ")
                         + juce::String (poly) + "V";
        g.setFont (makeDisplayFont (responsiveFontPt (theme::type::caption, s), true));
        g.setColour (theme::inkSoft.withAlpha (0.80f));
        g.drawFittedText (badge,
                          juce::Rectangle<float> (noct.getX() + 8.0f * s, noct.getBottom() - 18.0f * s,
                                                  noct.getWidth() - 16.0f * s, 14.0f * s).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.85f);
    }

    // Subtle divider hairlines inside FX rail (Chorus | Reverb | Ping-Pong Delay).
    const auto fxBounds = fxBox_.getBounds().toFloat();
    if (! fxBounds.isEmpty() && (presetOverlay_ == nullptr || ! presetOverlay_->isVisible()))
    {
        const float fxInnerX = fxBounds.getX() + 8.0f * s;
        const float fxInnerW = fxBounds.getWidth() - 16.0f * s;
        const float colW = fxInnerW / 8.0f;
        const float divTop = fxBounds.getY() + 30.0f * s;
        const float divBot = fxBounds.getBottom() - 8.0f * s;
        g.setColour (theme::panelRule);
        g.drawLine (fxInnerX + 3.0f * colW, divTop, fxInnerX + 3.0f * colW, divBot, 1.0f);
        g.drawLine (fxInnerX + 6.0f * colW, divTop, fxInnerX + 6.0f * colW, divBot, 1.0f);
    }
}

void RomplerEditor::resized()
{
    const auto canvas = skinCanvasBounds();
    if (canvas.isEmpty())
        return;

    const float s = canvas.getWidth() / kDesignWidth;
    const auto R = [&] (float x, float y, float w, float h)
    {
        return juce::Rectangle<int> (
            juce::roundToInt (canvas.getX() + x * s),
            juce::roundToInt (canvas.getY() + y * s),
            juce::roundToInt (w * s),
            juce::roundToInt (h * s));
    };

    // Keep header & dock typography aligned with window scale (>= 10.5px at 100%, >= 9.5px at min).
    brandSub2_.setFont   (makeDisplayFont (responsiveFontPt (theme::type::caption, s), true));
    presetName_.setFont  (makeDisplayFont (responsiveFontPt (theme::type::body, s), true));
    compPathLabel_.setFont (makeFont      (responsiveFontPt (theme::type::caption, s), false));
    sfLabel_.setFont     (makeFont        (responsiveFontPt (theme::type::caption, s), true));
    sfDisplay_.setFont   (makeDisplayFont (responsiveFontPt (theme::type::body, s), false));
    bankDigits_.setFont  (makeDisplayFont (responsiveFontPt (theme::type::body, s), true));
    outputLabel_.setFont (makeFont        (responsiveFontPt (theme::type::caption, s), true));

    // Header (y = 12..52, strict 4/8px grid).
    brandTitle_.setBounds           (R (46,  12, 146, 30));
    brandSub2_.setBounds            (R (196, 22, 236, 16));
    presetName_.setBounds           (R (660, 16, 248, 28));
    presetDirtyIndicator_.setBounds (R (908, 16, 16,  28));
    presetButton_.setBounds         (R (928, 16, 96,  28));

    // Left preset browser (x = 16..232, y = 64..380).
    bankBrowser_->setBounds (R (16, 64, 216, 316));

    // Top-right VOICE hero section (x = 240..1024, y = 64..212).
    voiceBox_.setBounds (R (240, 64, 784, 148));
    voiceBox_.setUiScale (s);
    layoutVoiceControls (R (248, 92, 524, 114));
    nocturneRect_ = R (780, 94, 232, 108);

    // Middle-right BUS | COMP | ENVELOPE (x = 240..1024, y = 220..380, 8px gaps).
    busBox_.setBounds  (R (240, 220, 284, 160));
    busBox_.setUiScale (s);
    compBox_.setBounds (R (532, 220, 228, 160));
    compBox_.setUiScale (s);
    envBox_.setBounds  (R (768, 220, 256, 160));
    envBox_.setUiScale (s);

    layoutBusControls  (R (246, 248, 272, 126));
    layoutCompControls (R (538, 248, 216, 126));
    compPathLabel_.setBounds      (R (604, 225, 56, 16));
    gainReductionMeter_.setBounds (R (664, 224, 88, 17));

    envGraph_->setBounds (R (776, 250, 240, 56));
    layoutEnvControls    (R (774, 310, 244, 64));

    // FX utility rail (y = 388..488, full width).
    fxBox_.setBounds (R (16, 388, 1008, 100));
    fxBox_.setUiScale (s);
    layoutFxControls (R (24, 416, 992, 68));

    // SoundFont & output dock (y = 496..536).
    dockRect_ = R (16, 496, 1008, 40);
    sfLabel_.setBounds     (R (28,  502, 82,  28));
    sfDisplay_.setBounds   (R (112, 502, 444, 28));
    bankDigits_.setBounds  (R (564, 502, 80,  28));
    loadButton_.setBounds  (R (652, 502, 80,  28));
    outputLabel_.setBounds (R (740, 502, 36,  28));
    peakMeter_.setBounds   (R (782, 505, 230, 22));

    // Performance wheels + Keybed (y = 544..656).
    wheelWellRect_ = R (16, 544, 96, 112);
    if (pitchWheel_)
        pitchWheel_->setBounds (R (20, 548, 42, 104));
    if (modWheel_)
        modWheel_->setBounds   (R (66, 548, 42, 104));
    keyboard_.setBounds        (R (120, 544, 904, 112));

    if (presetOverlay_ && presetOverlay_->isVisible())
        presetOverlay_->setBounds (getLocalBounds());
}

void RomplerEditor::layoutVoiceControls (juce::Rectangle<int> area)
{
    auto topRow = area.removeFromTop (juce::roundToInt (static_cast<float> (area.getHeight()) * 0.61f));
    const int totalW = topRow.getWidth();
    // Weighted columns give the hero DRIVE knob & wide VELOCITY > DRIVE extra breathing room.
    const int w0 = juce::roundToInt (static_cast<float> (totalW) * 0.215f);
    const int w1 = juce::roundToInt (static_cast<float> (totalW) * 0.215f);
    const int w2 = juce::roundToInt (static_cast<float> (totalW) * 0.200f);
    const int w3 = juce::roundToInt (static_cast<float> (totalW) * 0.185f);
    const int w4 = totalW - w0 - w1 - w2 - w3;
    const std::array<int, 5> colWidths { w0, w1, w2, w3, w4 };
    const std::array<int, 5> topIndices { 0, 2, 4, 5, 31 };

    int x = topRow.getX();
    for (std::size_t col = 0; col < colWidths.size(); ++col)
    {
        if (auto* ctrl = controls_[static_cast<std::size_t> (topIndices[col])].get())
            ctrl->setBounds (x, topRow.getY(), colWidths[col], topRow.getHeight());
        x += colWidths[col];
    }

    area.removeFromTop (theme::space::s4);
    const int curveW = juce::roundToInt (static_cast<float> (area.getWidth()) * 0.44f);
    if (controls_[1])
        controls_[1]->setBounds (area.getX() + 4, area.getY(), curveW - 8, area.getHeight());
    if (controls_[3])
        controls_[3]->setBounds (area.getX() + curveW + 8, area.getY(),
                                 juce::roundToInt (static_cast<float> (area.getWidth()) * 0.36f), area.getHeight());
}

void RomplerEditor::layoutBusControls (juce::Rectangle<int> area)
{
    auto osArea = area.removeFromLeft (juce::jmax (34, juce::roundToInt (static_cast<float> (area.getWidth()) * 0.15f)));
    if (controls_[8])
        controls_[8]->setBounds (osArea.reduced (1, 2));

    area.removeFromLeft (4);
    const int cols = 3;
    const int rows = 2;
    const int cellW = area.getWidth() / cols;
    const int cellH = area.getHeight() / rows;

    auto place = [&] (int idx, int row, int col)
    {
        if (controls_[static_cast<size_t> (idx)])
            controls_[static_cast<size_t> (idx)]->setBounds (
                area.getX() + col * cellW, area.getY() + row * cellH, cellW, cellH);
    };
    place (6, 0, 0);   // Tape Drive
    place (7, 0, 1);   // Fold
    place (29, 0, 2);  // Filter Cutoff
    place (30, 1, 0);  // Resonance
    place (9, 1, 1);   // Out Trim
    place (10, 1, 2);  // Out Mix
}

void RomplerEditor::layoutCompControls (juce::Rectangle<int> area)
{
    const int cols = 3;
    const int rows = 2;
    const int cellW = area.getWidth() / cols;
    const int cellH = area.getHeight() / rows;

    auto place = [&] (int idx, int row, int col)
    {
        if (controls_[static_cast<size_t> (idx)])
            controls_[static_cast<size_t> (idx)]->setBounds (
                area.getX() + col * cellW, area.getY() + row * cellH, cellW, cellH);
    };
    place (21, 0, 0);  // Threshold
    place (22, 0, 1);  // Ratio
    place (23, 0, 2);  // Attack
    place (24, 1, 0);  // Release
    place (25, 1, 1);  // Makeup
    place (26, 1, 2);  // Comp Mix
}

void RomplerEditor::layoutEnvControls (juce::Rectangle<int> area)
{
    const int count = 4;
    const int cellW = area.getWidth() / count;
    for (int i = 0; i < count; ++i)
    {
        const int idx = 17 + i;
        if (controls_[static_cast<std::size_t> (idx)])
            controls_[static_cast<std::size_t> (idx)]->setBounds (
                area.getX() + i * cellW, area.getY(), cellW, area.getHeight());
    }
}

void RomplerEditor::layoutFxControls (juce::Rectangle<int> area)
{
    const int count = 8;
    const int cellW = area.getWidth() / count;
    for (int i = 0; i < count; ++i)
    {
        const int idx = i < 6 ? 11 + i : (i == 6 ? 28 : 27);
        if (controls_[static_cast<std::size_t> (idx)])
            controls_[static_cast<std::size_t> (idx)]->setBounds (
                area.getX() + i * cellW, area.getY(), cellW, area.getHeight());
    }
}

void RomplerEditor::refreshDisplay()
{
    const auto file = processor_.getLoadedFileName();
    lastLoadedFile_ = file;
    sfDisplay_.setText (file.isEmpty() ? "  No SoundFont loaded" : "  " + file,
                        juce::dontSendNotification);
}

void RomplerEditor::refreshPresetList()
{
    std::vector<PresetEntry> presets;
    const int count = processor_.getPresetCount();
    presets.reserve (static_cast<std::size_t> (count));
    for (int i = 0; i < count; ++i)
    {
        const auto [bank, program] = processor_.getPresetBankProgram (i);
        presets.push_back ({ bank, program, processor_.getPresetName (i) });
    }
    bankBrowser_->setPresets (std::move (presets));
    const auto [bank, program] = processor_.getCurrentBankProgram();
    bankBrowser_->setCurrent (bank, program);
    updateBankDigits();
}

void RomplerEditor::updateBankDigits()
{
    const auto [bank, program] = processor_.getCurrentBankProgram();
    bankDigits_.setText (juce::String (bank).paddedLeft ('0', 2) + " : "
                             + juce::String (program).paddedLeft ('0', 3),
                         juce::dontSendNotification);
}

void RomplerEditor::onLoadButtonClicked()
{
    fileChooser_ = std::make_unique<juce::FileChooser> (
        "Load a SoundFont...", processor_.getBundledSoundFontsDirectory(), "*.sf2");
    fileChooser_->launchAsync (
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile())
            {
                if (processor_.loadSoundFont (file))
                {
                    refreshDisplay();
                    refreshPresetList();
                }
                else
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                            "Load failed",
                                                            file.getFileName() + " is not a SoundFont 2 file this plugin can read.");
            }
            fileChooser_.reset();
        });
}

void RomplerEditor::timerCallback()
{
    if (processor_.getLoadedFileName() != lastLoadedFile_)
    {
        refreshDisplay();
        refreshPresetList();
    }

    peakMeter_.setLevel (processor_.getLastPeak());
    gainReductionMeter_.setReductionDb (processor_.getLastCompressionReductionDb());

    updateBankDigits();
    const auto [bank, program] = processor_.getCurrentBankProgram();
    if (bankBrowser_)
        bankBrowser_->setCurrent (bank, program);

    if (presetOverlay_ && presetOverlay_->isVisible())
        presetOverlay_->setBounds (getLocalBounds());

    if (pitchWheel_)
        pitchWheel_->setValue (processor_.getPitchWheelNormalized());
    if (modWheel_)
        modWheel_->setValue (processor_.getModWheelNormalized());

    std::uint64_t lo = 0;
    std::uint64_t hi = 0;
    processor_.getActiveNotes (lo, hi);
    const std::uint64_t loChanged = lo ^ uiNotesLo_;
    const std::uint64_t hiChanged = hi ^ uiNotesHi_;
    if ((loChanged | hiChanged) != 0)
    {
        for (int note = 0; note < 64; ++note)
        {
            const auto bit = std::uint64_t { 1 } << static_cast<unsigned> (note);
            if ((loChanged & bit) != 0)
                keyboard_.setNoteOn (note, (lo & bit) != 0);
        }
        for (int note = 64; note < 128; ++note)
        {
            const auto bit = std::uint64_t { 1 } << static_cast<unsigned> (note - 64);
            if ((hiChanged & bit) != 0)
                keyboard_.setNoteOn (note, (hi & bit) != 0);
        }
        uiNotesLo_ = lo;
        uiNotesHi_ = hi;
    }

    if (hasActivePreset_)
    {
        const bool nowDirty = ! presetStateEqual (processor_.capturePreset(), activePreset_);
        if (nowDirty != presetDirty_)
        {
            presetDirty_ = nowDirty;
            refreshPresetHeader();
        }
    }

    const auto& apvts = processor_.getValueTreeState();
    const int osIdx = apvts.getRawParameterValue (ParamIDs::busOsFactor) != nullptr
        ? juce::jlimit (0, Choices::osFactor.size() - 1,
                        static_cast<int> (apvts.getRawParameterValue (ParamIDs::busOsFactor)->load()))
        : 2;
    const int poly = apvts.getRawParameterValue (ParamIDs::polyLimit) != nullptr
        ? juce::roundToInt (apvts.getRawParameterValue (ParamIDs::polyLimit)->load())
        : 32;
    if (osIdx != uiOsFactorIdx_ || poly != uiPolyLimit_)
    {
        uiOsFactorIdx_ = osIdx;
        uiPolyLimit_ = poly;
        if (! nocturneRect_.isEmpty())
            repaint (nocturneRect_);
    }
}

} // namespace aod
