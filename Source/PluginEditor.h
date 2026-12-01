// © 2026 Danvion Michael Grant — all rights reserved
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

//==============================================================================
/** Draws the knobs, value bubbles and buttons so they sit on top of the painted artwork. */
class TunsicelodyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TunsicelodyLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    juce::Font getSliderPopupFont (juce::Slider&) override;
    int getSliderPopupPlacement (juce::Slider&) override;
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip,
                     const juce::Rectangle<float>& body) override;

    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;

    static juce::Font boldFont (float size);

    static const juce::Colour cyan, pink, track;
};

//==============================================================================
class GoldKnob : public juce::Slider
{
public:
    GoldKnob();
};

//==============================================================================
/** Pitch / Mod wheel drawn over the painted wheels. */
class WheelComponent : public juce::Component, public juce::SettableTooltipClient
{
public:
    WheelComponent (bool springsBack, std::function<void (float)> onMove);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void setDisplayValue (float v);   // from the processor (MIDI)
    float getValue() const noexcept { return value; }
    bool isDragging() const noexcept { return dragging; }

private:
    bool spring;
    std::function<void (float)> callback;
    float value = 0.0f;   // pitch: -1..1, mod: 0..1
    float dragStartValue = 0.0f;
    bool dragging = false;
};

//==============================================================================
/** Two-column LED meter over the painted one. */
class LedMeter : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void setLevels (float l, float r);

private:
    float levels[2] { 0.0f, 0.0f };
};

//==============================================================================
/** Legato / Poly / Mono buttons. */
class ModeButton : public juce::Button
{
public:
    explicit ModeButton (const juce::String& name) : juce::Button (name) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

//==============================================================================
/** Makes the keyboard painted in the artwork playable and lights the keys that sound. */
class PaintedKeyboard : public juce::Component
{
public:
    PaintedKeyboard (juce::MidiKeyboardState& state, juce::Rectangle<int> boundsInEditor);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    int noteAt (juce::Point<float> p, float& velocity) const;
    int getNumKeys() const noexcept { return (int) keys.size(); }
    juce::Rectangle<float> getKeyBounds (int note) const;

    static constexpr int kLowestNote = 24;   // FL Studio "C1"

private:
    struct Key { juce::Rectangle<float> area; juce::Rectangle<float> glow; bool black; int note; };
    std::vector<Key> keys;
    juce::MidiKeyboardState& keyboardState;
    int currentNote = -1, hoverNote = -1;
    void play (int note, float velocity);
};

//==============================================================================
class TunsicelodyBassEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TunsicelodyBassEditor (TunsicelodyBassProcessor&);
    ~TunsicelodyBassEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override {}

    static constexpr int kWidth = 1360, kHeight = 765;

    PaintedKeyboard& getKeyboard() noexcept { return keyboard; }

private:
    void timerCallback() override;
    void addKnob (GoldKnob& knob, const juce::String& paramID, float cx, float cy, int size);
    void setMode (int index);

    TunsicelodyBassProcessor& proc;
    TunsicelodyLookAndFeel lnf;
    juce::Image background;

    std::array<GoldKnob, 13> knobs;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;

    WheelComponent pitchWheel, modWheel;
    LedMeter meter;
    ModeButton legatoButton { "LEGATO" }, polyButton { "POLY" }, monoButton { "MONO" };
    PaintedKeyboard keyboard;
    float meterL = 0.0f, meterR = 0.0f;
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunsicelodyBassEditor)
};
