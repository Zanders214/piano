#include "PianoLookAndFeel.h"
#include "BinaryData.h"

// ---------------------------------------------------------------------------
// Fonts: load the four bundled typefaces from BinaryData once.
// ---------------------------------------------------------------------------
PianoFonts::PianoFonts()
{
    sansRegular = juce::Typeface::createSystemTypefaceFor (
        BinaryData::SpaceGroteskRegular_ttf,  BinaryData::SpaceGroteskRegular_ttfSize);
    sansSemi    = juce::Typeface::createSystemTypefaceFor (
        BinaryData::SpaceGroteskSemiBold_ttf, BinaryData::SpaceGroteskSemiBold_ttfSize);
    sansBold    = juce::Typeface::createSystemTypefaceFor (
        BinaryData::SpaceGroteskBold_ttf,     BinaryData::SpaceGroteskBold_ttfSize);
    monoFace    = juce::Typeface::createSystemTypefaceFor (
        BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);
}

// ---------------------------------------------------------------------------
// Gradient sliders.
// ---------------------------------------------------------------------------
const juce::Identifier ZandersPianoLookAndFeel::gradStartId { "pianoGradStart" };
const juce::Identifier ZandersPianoLookAndFeel::gradEndId   { "pianoGradEnd" };

void ZandersPianoLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                                float /*sliderPos*/, float /*minSliderPos*/, float /*maxSliderPos*/,
                                                juce::Slider::SliderStyle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();

    // Metrics derive from the row height (design: 18px row, 4px track, 13px thumb).
    const float trackH = juce::jmax (2.0f, bounds.getHeight() * (4.0f  / 18.0f));
    const float thumbD = juce::jmax (6.0f, bounds.getHeight() * (13.0f / 18.0f));
    const float cy     = bounds.getCentreY();

    const float prop      = (float) slider.valueToProportionOfLength (slider.getValue());
    const float fillRight = bounds.getX() + prop * bounds.getWidth();

    auto trackRect = juce::Rectangle<float> (bounds.getX(), cy - trackH * 0.5f, bounds.getWidth(), trackH);
    g.setColour (piano::whiteAlpha (0.10f));
    g.fillRoundedRectangle (trackRect, trackH * 0.5f);

    const auto props    = slider.getProperties();
    const auto gradFrom = juce::Colour ((juce::uint32) (juce::int64) props.getWithDefault (gradStartId, (juce::int64) piano::cyan.getARGB()));
    const auto gradTo   = juce::Colour ((juce::uint32) (juce::int64) props.getWithDefault (gradEndId,   (juce::int64) piano::violet.getARGB()));

    if (fillRight > bounds.getX() + 0.5f)
    {
        auto fillRect = trackRect.withWidth (fillRight - bounds.getX());
        juce::ColourGradient grad (gradFrom, bounds.getX(), cy, gradTo, bounds.getRight(), cy, false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (fillRect, trackH * 0.5f);
    }

    const float tx = juce::jlimit (bounds.getX(), bounds.getRight(), fillRight);
    auto thumb = juce::Rectangle<float> (thumbD, thumbD).withCentre ({ tx, cy });

    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (thumb.translated (0.0f, thumbD * 0.08f).expanded (thumbD * 0.06f));

    g.setColour (piano::textStrong);
    g.fillEllipse (thumb);
}
