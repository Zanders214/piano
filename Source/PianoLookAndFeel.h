#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

/**
    Shared visual language for the "Neon Grand" editor — design tokens, the
    spectrum maths the widgets share, the bundled-font loader, and a custom
    LookAndFeel for the gradient sliders. Plugin-side only (pulls in
    juce_gui_basics); the headless DSP core never includes it.
*/
namespace piano
{
    // Spectrum / accent palette (left -> right across the design).
    inline const juce::Colour cyan   { 0xff34d8ff };
    inline const juce::Colour violet { 0xff8b7bff };
    inline const juce::Colour pink   { 0xffff5fa8 };
    inline const juce::Colour amber  { 0xffffc24b };

    inline const juce::Colour brand    { 0xff5e93ff };
    inline const juce::Colour activeInk { 0xff081019 };

    // Text.
    inline const juce::Colour textStrong { 0xffe8ecf3 };
    inline const juce::Colour textMid    { 0xffcfd4dc };
    inline const juce::Colour textDim    { 0xff7e8794 };
    inline const juce::Colour textFaint  { 0xff5b6470 };
    inline const juce::Colour grey       { 0xff8a93a3 };

    // Surfaces.
    inline const juce::Colour panelTop { 0xff1a2030 };
    inline const juce::Colour panelBot { 0xff0a0b12 };

    // Keyboard.
    inline const juce::Colour whiteKey   { 0xffe9edf1 };
    inline const juce::Colour whitePress { 0xffbdeeff };
    inline const juce::Colour blackKey   { 0xff11151b };
    inline const juce::Colour blackPress { 0xff1f6f8f };

    inline juce::Colour whiteAlpha (float a) { return juce::Colour::fromFloatRGBA (1.0f, 1.0f, 1.0f, a); }

    /** Per-channel lerp, matching the prototype's mix2(). */
    inline juce::Colour mix2 (juce::Colour a, juce::Colour b, float t)
    {
        return a.interpolatedWith (b, juce::jlimit (0.0f, 1.0f, t));
    }

    /** Samples the 4-stop spectrum (cyan -> violet -> pink -> amber) at x in [0,1].
        Matches the prototype's spectrum(): split at 0.4 and 0.7. */
    inline juce::Colour spectrum (float x)
    {
        x = juce::jlimit (0.0f, 1.0f, x);
        if (x < 0.4f) return mix2 (cyan,   violet, x / 0.4f);
        if (x < 0.7f) return mix2 (violet, pink,  (x - 0.4f) / 0.3f);
        return                mix2 (pink,   amber, (x - 0.7f) / 0.3f);
    }
}

/**
    Loads and vends the bundled fonts (Space Grotesk + JetBrains Mono). One
    instance is owned by the editor; widgets borrow it by reference.
*/
struct PianoFonts
{
    PianoFonts();

    juce::Font sans (float height) const { return make (sansRegular, height); } // labels
    juce::Font semi (float height) const { return make (sansSemi,    height); } // title / pills
    juce::Font bold (float height) const { return make (sansBold,    height); } // SUSTAIN button
    juce::Font mono (float height) const { return make (monoFace,    height); } // numeric read-outs

    juce::Typeface::Ptr sansRegular, sansSemi, sansBold, monoFace;

private:
    static juce::Font make (juce::Typeface::Ptr tf, float height)
    {
        if (tf == nullptr)
            return juce::Font (juce::FontOptions().withHeight (height));
        return juce::Font (juce::FontOptions().withTypeface (tf).withHeight (height));
    }
};

/**
    LookAndFeel for the five gradient sliders (REVERB / TONE / DYNAMICS / PEDAL
    NOISE / KEY NOISE): a thin rounded track, a gradient fill from left to thumb,
    and a round light thumb with a soft shadow. The per-slider fill gradient is
    supplied through two component properties. Ported from TapeStopLookAndFeel.
*/
class ZandersPianoLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ZandersPianoLookAndFeel() = default;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    static const juce::Identifier gradStartId;
    static const juce::Identifier gradEndId;
};
