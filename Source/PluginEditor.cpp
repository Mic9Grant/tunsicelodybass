// © 2026 Danvion Michael Grant — all rights reserved
#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

//==============================================================================
// Positions measured on the artwork (Assets/background.jpg, 2720 x 1530).
// The window is exactly half that size, so window coordinate = image coordinate / 2.
namespace layout
{
// Painted keyboard: white-key edges along y = 1470, black keys along y = 1350.
const int whiteEdges[] = { 278, 323, 367, 415, 464, 513, 562, 611, 659, 708, 758, 808, 859, 911, 962,
                           1012, 1061, 1110, 1159, 1209, 1258, 1308, 1358, 1407, 1456, 1506, 1557, 1608,
                           1659, 1710, 1762, 1814, 1866, 1916, 1967, 2018, 2069, 2120, 2171, 2222, 2274,
                           2325, 2377, 2430 };
const int blackKeys[][2] = { { 368, 401 }, { 421, 453 }, { 508, 540 }, { 561, 592 }, { 609, 640 }, { 697, 729 },
                             { 752, 785 }, { 843, 876 }, { 899, 932 }, { 955, 988 }, { 1045, 1078 }, { 1101, 1133 },
                             { 1190, 1222 }, { 1245, 1277 }, { 1298, 1331 }, { 1387, 1420 }, { 1443, 1476 },
                             { 1536, 1569 }, { 1594, 1628 }, { 1688, 1722 }, { 1746, 1779 }, { 1803, 1836 },
                             { 1896, 1929 }, { 1953, 1986 }, { 2044, 2077 }, { 2099, 2131 }, { 2152, 2184 },
                             { 2244, 2276 }, { 2298, 2331 } };
constexpr float keyTop = 1306.0f, blackBottom = 1438.0f, whiteBottom = 1496.0f;
const Rectangle<int> keyboardArea { 135, 650, 1085, 100 };   // window coordinates

const Rectangle<int> pitchWheel { 35, 662, 31, 72 };
const Rectangle<int> modWheel   { 89, 662, 30, 72 };
const Rectangle<int> meter      { 1232, 661, 28, 89 };
const Rectangle<int> legato     { 1271, 662, 64, 24 };
const Rectangle<int> poly       { 1271, 693, 64, 25 };
const Rectangle<int> mono       { 1271, 724, 64, 24 };
} // namespace layout

//==============================================================================
const Colour TunsicelodyLookAndFeel::cyan  { 0xff1fe6f5 };
const Colour TunsicelodyLookAndFeel::pink  { 0xffff3d8e };
const Colour TunsicelodyLookAndFeel::track { 0xff16252e };

TunsicelodyLookAndFeel::TunsicelodyLookAndFeel()
{
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (BubbleComponent::backgroundColourId, Colour (0xf0101820));
    setColour (BubbleComponent::outlineColourId, cyan);
    setColour (TooltipWindow::textColourId, Colours::white);
}

Font TunsicelodyLookAndFeel::boldFont (float size)
{
    return Font (FontOptions (size, Font::bold));
}

Font TunsicelodyLookAndFeel::getLabelFont (Label&)                { return boldFont (15.0f); }
Font TunsicelodyLookAndFeel::getTextButtonFont (TextButton&, int) { return boldFont (15.0f); }
Font TunsicelodyLookAndFeel::getComboBoxFont (ComboBox&)          { return boldFont (15.0f); }
Font TunsicelodyLookAndFeel::getSliderPopupFont (Slider&)         { return boldFont (15.0f); }
int  TunsicelodyLookAndFeel::getSliderPopupPlacement (Slider&)    { return BubbleComponent::above; }

void TunsicelodyLookAndFeel::drawBubble (Graphics& g, BubbleComponent&, const Point<float>&, const Rectangle<float>& body)
{
    auto b = body.reduced (0.5f);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (b.translated (1.0f, 2.0f), 6.0f);
    g.setColour (Colour (0xf0101820));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (cyan);
    g.drawRoundedRectangle (b, 6.0f, 1.5f);
}

void TunsicelodyLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                               float startAngle, float endAngle, Slider& slider)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = bounds.getCentre();
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float ringR = r * 0.865f;
    const float capR  = r * 0.575f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // --- ring: cover the painted (static) arc, then draw the live value arc
    {
        Path full;
        full.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, startAngle - 0.12f, endAngle + 0.12f, true);
        g.setColour (Colour (0xff0b1622));
        g.strokePath (full, PathStrokeType (r * 0.20f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (track);
        g.strokePath (full, PathStrokeType (r * 0.10f, PathStrokeType::curved, PathStrokeType::rounded));

        const bool bipolar = (bool) slider.getProperties().getWithDefault ("bipolar", false);
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (angle - from) > 0.01f)
        {
            Path arc;
            arc.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, jmin (from, angle), jmax (from, angle), true);
            g.setColour (cyan.withAlpha (0.25f));
            g.strokePath (arc, PathStrokeType (r * 0.22f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (cyan.withAlpha (0.45f));
            g.strokePath (arc, PathStrokeType (r * 0.14f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (cyan);
            g.strokePath (arc, PathStrokeType (r * 0.075f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

    // --- gold cap (covers the painted cap and its fixed pointer)
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillEllipse (Rectangle<float> (capR * 2.0f + 3.0f, capR * 2.0f + 3.0f).withCentre (c.translated (0.0f, 1.5f)));

    ColourGradient gold (Colour (0xfffbe3a2), c.x - capR * 0.35f, c.y - capR * 0.45f,
                         Colour (0xff7a4f17), c.x + capR * 0.9f, c.y + capR * 0.9f, true);
    gold.addColour (0.45, Colour (0xffd9a650));
    gold.addColour (0.8, Colour (0xff9c6a26));
    g.setGradientFill (gold);
    g.fillEllipse (Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c));

    // brushed-metal rings
    for (int k = 1; k <= 9; ++k)
    {
        const float rr = capR * (float) k / 10.0f;
        g.setColour (Colours::white.withAlpha (k % 2 == 0 ? 0.05f : 0.025f));
        g.drawEllipse (Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c), 0.7f);
    }
    // sheen
    g.setColour (Colours::white.withAlpha (0.12f));
    g.fillEllipse (Rectangle<float> (capR * 1.1f, capR * 0.6f).withCentre (c.translated (-capR * 0.18f, -capR * 0.42f)));

    g.setColour (Colour (0xff3d2a0c));
    g.drawEllipse (Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c), 1.4f);
    g.setColour (Colour (0xfffff1c4).withAlpha (0.45f));
    g.drawEllipse (Rectangle<float> (capR * 2.0f - 2.6f, capR * 2.0f - 2.6f).withCentre (c), 0.8f);

    // pointer
    const auto dir = Point<float> (std::sin (angle), -std::cos (angle));
    const auto p1 = c + dir * (capR * 0.42f);
    const auto p2 = c + dir * (capR * 0.9f);
    g.setColour (cyan.withAlpha (0.35f));
    g.drawLine ({ p1, p2 }, 5.0f);
    g.setColour (cyan);
    g.drawLine ({ p1, p2 }, 2.4f);
}

//==============================================================================
GoldKnob::GoldKnob()
{
    setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    setMouseDragSensitivity (220);
    setVelocityBasedMode (false);
}

//==============================================================================
WheelComponent::WheelComponent (bool springsBack, std::function<void (float)> onMove)
    : spring (springsBack), callback (std::move (onMove))
{
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void WheelComponent::setDisplayValue (float v)
{
    if (dragging) return;
    v = spring ? jlimit (-1.0f, 1.0f, v) : jlimit (0.0f, 1.0f, v);
    if (std::abs (v - value) > 0.001f) { value = v; repaint(); }
}

void WheelComponent::mouseDown (const MouseEvent&)
{
    dragging = true;
    dragStartValue = value;
}

void WheelComponent::mouseDrag (const MouseEvent& e)
{
    const float range = spring ? 2.0f : 1.0f;
    float v = dragStartValue - (float) e.getDistanceFromDragStartY() / ((float) getHeight() * 0.8f) * range;
    v = spring ? jlimit (-1.0f, 1.0f, v) : jlimit (0.0f, 1.0f, v);
    if (std::abs (v - value) > 1.0e-6f) { value = v; if (callback) callback (value); repaint(); }
}

void WheelComponent::mouseUp (const MouseEvent&)
{
    dragging = false;
    if (spring) { value = 0.0f; if (callback) callback (0.0f); repaint(); }
}

void WheelComponent::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    // slot
    g.setColour (Colour (0xff060c16));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (Colour (0xff1d3550));
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);

    // wheel body
    auto wheel = b.reduced (5.0f, 4.0f);
    ColourGradient body (Colour (0xff0d1520), wheel.getX(), 0.0f, Colour (0xff0d1520), wheel.getRight(), 0.0f, false);
    body.addColour (0.5, Colour (0xff3a4a60));
    g.setGradientFill (body);
    g.fillRoundedRectangle (wheel, 4.0f);

    // ridges move with the value
    const float norm = spring ? (value + 1.0f) * 0.5f : value;   // 0..1
    const float travel = wheel.getHeight() * 0.5f;
    const float offset = (0.5f - norm) * travel;
    g.saveState();
    g.reduceClipRegion (wheel.toNearestInt());
    for (float yy = wheel.getY() - travel; yy < wheel.getBottom() + travel; yy += 4.0f)
    {
        const float yPos = yy + std::fmod (offset + 400.0f, 4.0f);
        const float rel = (yPos - wheel.getCentreY()) / (wheel.getHeight() * 0.5f);
        const float alpha = jlimit (0.0f, 1.0f, 1.0f - rel * rel);
        g.setColour (Colours::black.withAlpha (0.55f * alpha));
        g.fillRect (wheel.getX() + 2.0f, yPos, wheel.getWidth() - 4.0f, 1.2f);
        g.setColour (Colours::white.withAlpha (0.10f * alpha));
        g.fillRect (wheel.getX() + 2.0f, yPos + 1.2f, wheel.getWidth() - 4.0f, 0.8f);
    }
    g.restoreState();

    // glowing position marker
    const float markerY = wheel.getCentreY() + offset;
    g.setColour (TunsicelodyLookAndFeel::cyan.withAlpha (0.3f));
    g.fillRoundedRectangle (wheel.getX() - 1.0f, markerY - 4.0f, wheel.getWidth() + 2.0f, 8.0f, 3.0f);
    g.setColour (TunsicelodyLookAndFeel::cyan);
    g.fillRoundedRectangle (wheel.getX() + 1.0f, markerY - 1.5f, wheel.getWidth() - 2.0f, 3.0f, 1.5f);

    // side glow like the artwork
    g.setColour (Colour (0xff2a8cff).withAlpha (0.35f));
    g.drawRoundedRectangle (wheel.expanded (1.0f), 5.0f, 1.2f);
}

//==============================================================================
void LedMeter::setLevels (float l, float r)
{
    if (std::abs (l - levels[0]) > 0.002f || std::abs (r - levels[1]) > 0.002f)
    {
        levels[0] = l; levels[1] = r;
        repaint();
    }
}

void LedMeter::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (Colour (0xff070d18));
    g.fillRoundedRectangle (b, 4.0f);
    g.setColour (Colour (0xff22344a));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 1.0f);

    constexpr int segments = 12;
    const auto inner = b.reduced (4.0f, 5.0f);
    const float colW = (inner.getWidth() - 3.0f) * 0.5f;
    const float segH = inner.getHeight() / (float) segments;

    for (int ch = 0; ch < 2; ++ch)
    {
        const float db = Decibels::gainToDecibels (levels[ch], -60.0f);
        const float lit = jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f) * (float) segments;
        const float x = inner.getX() + (float) ch * (colW + 3.0f);
        for (int s = 0; s < segments; ++s)
        {
            const float y = inner.getBottom() - (float) (s + 1) * segH;
            auto seg = Rectangle<float> (x, y + 1.0f, colW, segH - 2.0f);
            const bool on = (float) s < lit;
            const Colour onColour = s >= segments - 1 ? TunsicelodyLookAndFeel::pink
                                                      : TunsicelodyLookAndFeel::cyan;
            if (on)
            {
                g.setColour (onColour.withAlpha (0.35f));
                g.fillRoundedRectangle (seg.expanded (1.0f), 1.5f);
                g.setColour (onColour);
            }
            else
                g.setColour (Colour (0xff1a2838));
            g.fillRoundedRectangle (seg, 1.0f);
        }
    }
}

//==============================================================================
void ModeButton::paintButton (Graphics& g, bool highlighted, bool down)
{
    const auto b = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();

    g.setColour (Colour (0xff0a1322));
    g.fillRoundedRectangle (b.expanded (0.5f), 5.0f);

    if (on)
    {
        ColourGradient grad (Colour (0xff5fb4ff), b.getX(), b.getY(), Colour (0xff1063d8), b.getX(), b.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (b.reduced (1.0f), 4.0f);
        g.setColour (Colour (0xffa8dcff));
        g.drawRoundedRectangle (b.reduced (1.0f), 4.0f, 1.2f);
    }
    else
    {
        ColourGradient grad (Colour (0xff22314a), b.getX(), b.getY(), Colour (0xff111a2a), b.getX(), b.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (b.reduced (1.0f), 4.0f);
        g.setColour ((highlighted ? TunsicelodyLookAndFeel::cyan : Colour (0xff4a5a70)).withAlpha (highlighted ? 0.8f : 1.0f));
        g.drawRoundedRectangle (b.reduced (1.0f), 4.0f, 1.0f);
    }

    g.setFont (TunsicelodyLookAndFeel::boldFont (down ? 13.5f : 14.0f));
    g.setColour (on ? Colour (0xff0a1a33) : Colours::white.withAlpha (0.92f));
    g.drawText (getName(), b, Justification::centred);
}

//==============================================================================
PaintedKeyboard::PaintedKeyboard (MidiKeyboardState& state, Rectangle<int> boundsInEditor)
    : keyboardState (state)
{
    setBounds (boundsInEditor);
    const auto origin = boundsInEditor.getPosition().toFloat();
    auto toLocal = [origin] (float ix, float iy, float iw, float ih)
    {
        return Rectangle<float> (ix * 0.5f - origin.x, iy * 0.5f - origin.y, iw * 0.5f, ih * 0.5f);
    };

    std::vector<Key> all;
    const int numWhite = (int) std::size (layout::whiteEdges) - 1;
    for (int i = 0; i < numWhite; ++i)
    {
        const float x0 = (float) layout::whiteEdges[i], x1 = (float) layout::whiteEdges[i + 1];
        Key k;
        k.black = false;
        k.area = toLocal (x0, layout::keyTop, x1 - x0, layout::whiteBottom - layout::keyTop);
        k.glow = toLocal (x0 + 3.0f, layout::blackBottom + 8.0f, x1 - x0 - 6.0f, layout::whiteBottom - layout::blackBottom - 12.0f);
        all.push_back (k);
    }
    for (const auto& bk : layout::blackKeys)
    {
        Key k;
        k.black = true;
        k.area = toLocal ((float) bk[0], layout::keyTop, (float) (bk[1] - bk[0]), layout::blackBottom - layout::keyTop);
        k.glow = k.area.reduced (1.5f, 1.0f);
        all.push_back (k);
    }
    // The painted keyboard is not a textbook layout, so every key plays one
    // semitone above the key to its left: left-to-right is always upwards.
    std::sort (all.begin(), all.end(), [] (const Key& a, const Key& b) { return a.area.getCentreX() < b.area.getCentreX(); });
    for (size_t i = 0; i < all.size(); ++i) all[i].note = kLowestNote + (int) i;
    keys = std::move (all);

    setMouseCursor (MouseCursor::PointingHandCursor);
}

Rectangle<float> PaintedKeyboard::getKeyBounds (int note) const
{
    for (auto& k : keys)
        if (k.note == note) return k.area;
    return {};
}

int PaintedKeyboard::noteAt (Point<float> p, float& velocity) const
{
    for (auto& k : keys)   // black keys sit on top
        if (k.black && k.area.contains (p))
        {
            velocity = jlimit (0.15f, 1.0f, 0.35f + 0.65f * (p.y - k.area.getY()) / k.area.getHeight());
            return k.note;
        }
    for (auto& k : keys)
        if (! k.black && k.area.contains (p))
        {
            velocity = jlimit (0.15f, 1.0f, 0.35f + 0.65f * (p.y - k.area.getY()) / k.area.getHeight());
            return k.note;
        }
    return -1;
}

void PaintedKeyboard::play (int note, float velocity)
{
    if (note == currentNote) return;
    if (currentNote >= 0) keyboardState.noteOff (1, currentNote, 0.0f);
    currentNote = note;
    if (note >= 0) keyboardState.noteOn (1, note, velocity);
    repaint();
}

void PaintedKeyboard::mouseDown (const MouseEvent& e) { float v = 0.8f; play (noteAt (e.position, v), v); }
void PaintedKeyboard::mouseDrag (const MouseEvent& e) { float v = 0.8f; play (noteAt (e.position, v), v); }
void PaintedKeyboard::mouseUp (const MouseEvent&)     { play (-1, 0.0f); }

void PaintedKeyboard::mouseMove (const MouseEvent& e)
{
    float v;
    const int n = noteAt (e.position, v);
    if (n != hoverNote) { hoverNote = n; repaint(); }
}

void PaintedKeyboard::mouseExit (const MouseEvent&)
{
    if (hoverNote != -1) { hoverNote = -1; repaint(); }
}

void PaintedKeyboard::paint (Graphics& g)
{
    const auto cyan = TunsicelodyLookAndFeel::cyan;
    for (int pass = 0; pass < 2; ++pass)   // white keys first, then black keys on top
        for (auto& k : keys)
        {
            if (k.black != (pass == 1)) continue;
            const bool on = keyboardState.isNoteOnForChannels (0xffff, k.note);
            if (on)
            {
                g.setColour (cyan.withAlpha (0.25f));
                g.fillRoundedRectangle (k.glow.expanded (2.0f), 3.0f);
                g.setColour (cyan.withAlpha (k.black ? 0.75f : 0.6f));
                g.fillRoundedRectangle (k.glow, 2.5f);
            }
            else if (k.note == hoverNote)
            {
                g.setColour (cyan.withAlpha (0.18f));
                g.fillRoundedRectangle (k.glow, 2.5f);
            }
        }

    if (hoverNote >= 0)   // FL Studio note names (C5 = MIDI 60)
    {
        const auto r = getKeyBounds (hoverNote);
        const String name = MidiMessage::getMidiNoteName (hoverNote, true, true, 5);
        auto tag = Rectangle<float> (r.getCentreX() - 18.0f, 1.0f, 36.0f, 15.0f);
        tag = tag.withX (jlimit (0.0f, (float) getWidth() - tag.getWidth(), tag.getX()));
        g.setColour (Colour (0xe0101820));
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (cyan);
        g.drawRoundedRectangle (tag, 4.0f, 1.0f);
        g.setFont (TunsicelodyLookAndFeel::boldFont (11.5f));
        g.setColour (Colours::white);
        g.drawText (name, tag, Justification::centred);
    }
}

//==============================================================================
TunsicelodyBassEditor::TunsicelodyBassEditor (TunsicelodyBassProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      pitchWheel (true,  [this] (float v) { proc.setUiPitchWheel (v); }),
      modWheel   (false, [this] (float v) { proc.setUiModWheel (v); }),
      keyboard (p.keyboardState, layout::keyboardArea)
{
    setLookAndFeel (&lnf);
    background = ImageCache::getFromMemory (BinaryData::background_jpg, BinaryData::background_jpgSize);

    // Knob centres on the artwork (window coordinates)
    const int top = 84, bottom = 66;
    addKnob (knobs[0],  "expression",   97.0f,  470.0f, top);
    addKnob (knobs[1],  "dynamics",    214.0f,  470.0f, top);
    addKnob (knobs[2],  "vibrato",     325.0f,  470.0f, top);
    addKnob (knobs[3],  "tone",       1047.0f,  470.0f, top);
    addKnob (knobs[4],  "filter",     1160.0f,  470.0f, top);
    addKnob (knobs[5],  "resonance",  1276.0f,  470.0f, top);
    addKnob (knobs[6],  "attack",       84.0f,  590.0f, bottom);
    addKnob (knobs[7],  "decay",       174.0f,  590.0f, bottom);
    addKnob (knobs[8],  "sustain",     271.5f,  590.0f, bottom);
    addKnob (knobs[9],  "release",     367.5f,  590.0f, bottom);
    addKnob (knobs[10], "volume",     1035.0f,  590.0f, bottom);
    addKnob (knobs[11], "pan",        1156.0f,  590.0f, bottom);
    addKnob (knobs[12], "reverb",     1277.5f,  590.0f, bottom);
    knobs[11].getProperties().set ("bipolar", true);   // pan lights from the centre

    pitchWheel.setBounds (layout::pitchWheel);
    modWheel.setBounds (layout::modWheel);
    pitchWheel.setTooltip ("Pitch bend (+/- 2 semitones)");
    modWheel.setTooltip ("Mod wheel: adds vibrato");
    addAndMakeVisible (pitchWheel);
    addAndMakeVisible (modWheel);

    meter.setBounds (layout::meter);
    addAndMakeVisible (meter);

    legatoButton.setBounds (layout::legato);
    polyButton.setBounds (layout::poly);
    monoButton.setBounds (layout::mono);
    legatoButton.onClick = [this] { setMode (2); };
    polyButton.onClick   = [this] { setMode (0); };
    monoButton.onClick   = [this] { setMode (1); };
    legatoButton.setTooltip ("Legato: one note at a time; overlapping notes slide without re-plucking");
    polyButton.setTooltip ("Poly: up to 8 notes at once");
    monoButton.setTooltip ("Mono: one note at a time; every note is re-plucked");
    for (auto* b : { &legatoButton, &polyButton, &monoButton }) addAndMakeVisible (b);

    addAndMakeVisible (keyboard);

    setSize (kWidth, kHeight);
    setResizable (false, false);
    timerCallback();
    startTimerHz (30);
}

TunsicelodyBassEditor::~TunsicelodyBassEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TunsicelodyBassEditor::addKnob (GoldKnob& knob, const String& paramID, float cx, float cy, int size)
{
    knob.setBounds (Rectangle<int> (size, size).withCentre ({ roundToInt (cx), roundToInt (cy) }));
    knob.setPopupDisplayEnabled (true, true, this, 1200);
    addAndMakeVisible (knob);
    attachments.push_back (std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramID, knob));
    if (auto* param = proc.apvts.getParameter (paramID))
    {
        knob.setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
        knob.setTooltip (param->getName (64) + "  (double-click to reset)");
    }
}

void TunsicelodyBassEditor::setMode (int index)
{
    if (auto* param = proc.apvts.getParameter ("mode"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
        param->endChangeGesture();
    }
    timerCallback();
}

void TunsicelodyBassEditor::timerCallback()
{
    const int mode = roundToInt (proc.apvts.getRawParameterValue ("mode")->load());
    polyButton.setToggleState (mode == 0, dontSendNotification);
    monoButton.setToggleState (mode == 1, dontSendNotification);
    legatoButton.setToggleState (mode == 2, dontSendNotification);

    pitchWheel.setDisplayValue (proc.getPitchWheelPosition());
    modWheel.setDisplayValue (proc.getModWheelPosition());

    meterL = jmax (proc.takeMeterLevel (0), meterL * 0.82f);
    meterR = jmax (proc.takeMeterLevel (1), meterR * 0.82f);
    meter.setLevels (meterL, meterR);

    keyboard.repaint();
}

void TunsicelodyBassEditor::paint (Graphics& g)
{
    g.fillAll (Colours::black);
    if (background.isValid())
        g.drawImage (background, getLocalBounds().toFloat(), RectanglePlacement::fillDestination);

    // copyright notice, drawn into the window
    const String notice = String::fromUTF8 ("\xc2\xa9 2026 Danvion Michael Grant \xe2\x80\x94 all rights reserved");
    g.setFont (TunsicelodyLookAndFeel::boldFont (11.5f));
    const auto area = Rectangle<int> (980, 76, 360, 16);
    g.setColour (Colours::black.withAlpha (0.8f));
    g.drawText (notice, area.translated (1, 1), Justification::centredRight);
    g.setColour (Colours::white.withAlpha (0.85f));
    g.drawText (notice, area, Justification::centredRight);
}
