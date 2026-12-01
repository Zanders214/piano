#pragma once

#include "Zanders/ZandersLookAndFeel.h"

/**
    The shared Zanders rack look (Zanders Plugins Designs, see Source/Zanders/)
    with the one part the piano draws its own way: its three mic knobs. Each is
    the design system's BigKnob scaled down with the same parts (knurled skirt,
    spun-metal cap, red pointer) over the engraved 270 degree scale. At this
    size the scale keeps its eleven ticks and drops its numbers; the LED strip
    under the knobs names each one and reads out its value.
*/
class PianoLookAndFeel final : public Zanders::LookAndFeel
{
public:
    PianoLookAndFeel() = default;

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        const auto& t = Zanders::theme();
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
        const auto centre = bounds.getCentre();

        // The BigKnob's proportions: a 128 px skirt and a 92 px cap in a 172 px footprint.
        const float k     = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 172.0f;
        const float skirt = 128.0f * k;
        const float cap   = 92.0f * k;

        Zanders::Draw::dialScale (g, centre, k, t, getUiScale(), false);
        knobs.draw (g, centre, skirt, cap, t);
        Zanders::Draw::knobPointer (g, centre, skirt, cap,
                                    startAngle + (endAngle - startAngle) * juce::jlimit (0.0f, 1.0f, position), t);
    }

private:
    Zanders::Draw::KnobCache knobs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoLookAndFeel)
};
