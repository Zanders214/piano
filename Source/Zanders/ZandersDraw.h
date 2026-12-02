#pragma once

#include "ZandersTheme.h"

#include <cmath>
#include <map>
#include <tuple>

/**
    Drawing for the parts of a Zanders faceplate: the brushed plate and its
    screws, engraved legends and dividers, windows cut into the plate, push
    keys and their lamps, LEDs, knobs and faders.

    Sizes are the design system's, at 1x; `s` is the face's scale (1 to 2).
*/
namespace Zanders::Draw
{
    inline float hairline (float s) noexcept { return juce::jmax (1.0f, s); }

    //==============================================================================
    /** A legend engraved in the plate: the text over its engrave shadow. */
    inline void engravedText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                              juce::Justification justification, juce::Colour colour, const Theme& t, float s)
    {
        g.setColour (t.engrave);
        g.drawText (text, area.translated (0.0f, t.engraveOffset * hairline (s)), justification, false);
        g.setColour (colour);
        g.drawText (text, area, justification, false);
    }

    /** An engraved divider: a groove line with a bevel highlight under it. */
    inline void engravedLineH (juce::Graphics& g, float x1, float x2, float y, const Theme& t, float s)
    {
        const float w = hairline (s);
        g.setColour (t.grooveLine);
        g.fillRect (juce::Rectangle (x1, y, x2 - x1, w));
        g.setColour (t.bevelLight);
        g.fillRect (juce::Rectangle (x1, y + w, x2 - x1, w));
    }

    inline void engravedLineV (juce::Graphics& g, float x, float y1, float y2, const Theme& t, float s)
    {
        const float w = hairline (s);
        g.setColour (t.grooveLine);
        g.fillRect (juce::Rectangle (x, y1, w, y2 - y1));
        g.setColour (t.bevelLight);
        g.fillRect (juce::Rectangle (x + w, y1, w, y2 - y1));
    }

    /** An engraved outline around a group of controls. */
    inline void engravedBox (juce::Graphics& g, juce::Rectangle<float> r, float radius, const Theme& t, float s)
    {
        const float w = hairline (s);
        g.setColour (t.bevelLight);
        g.drawRoundedRectangle (r.translated (0.0f, w).reduced (w * 0.5f), radius, w);
        g.setColour (t.grooveLine);
        g.drawRoundedRectangle (r.reduced (w * 0.5f), radius, w);
    }

    //==============================================================================
    /** How a recess is cut: `deep` is the LED meter's deeper window; `outline`
        draws the key-edge line round it. */
    struct RecessStyle
    {
        bool deep    = false;
        bool outline = true;
    };

    /** Something cut into the plate (a black window, a groove, a switch tray):
        the plate's bevel under it, the fill, an inner shadow from the top edge,
        and a key-edge outline. */
    inline void recess (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill,
                        const Theme& t, float s, RecessStyle style = {})
    {
        const bool deep = style.deep;
        const float w = hairline (s);
        g.setColour (juce::Colours::white.withAlpha (deep ? t.meterBevel : t.recessBevel));
        g.fillRoundedRectangle (r.translated (0.0f, w), radius);
        g.setColour (fill);
        g.fillRoundedRectangle (r, radius);

        {
            juce::Graphics::ScopedSaveState state (g);
            juce::Path clip;
            clip.addRoundedRectangle (r, radius);
            g.reduceClipRegion (clip);
            const float depth = (deep ? 7.0f : 3.5f) * s;
            const float alpha = (deep ? t.meterInner : t.recessInner) * 0.7f;
            g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (alpha), r.getY(),
                                                               juce::Colours::transparentBlack, r.getY() + depth));
            g.fillRect (r.withHeight (depth));
        }

        if (style.outline)
        {
            g.setColour (t.keyEdge);
            g.drawRoundedRectangle (r.reduced (w * 0.5f), radius, w);
        }
    }

    //==============================================================================
    /** A signal LED in its socket. `level` 0 is off; 1 is fully lit. */
    inline void led (juce::Graphics& g, juce::Point<float> centre, float diameter, juce::Colour colour,
                     float level, const Theme& t, float s)
    {
        const float w = hairline (s);
        const auto lens = juce::Rectangle (diameter, diameter).withCentre (centre);
        g.setColour (t.bevelLight);
        g.fillEllipse (lens.expanded (w * 0.5f).translated (0.0f, w));
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (lens.expanded (w * 0.5f));
        g.setColour (t.ledSocket);
        g.fillEllipse (lens);

        level = juce::jlimit (0.0f, 1.0f, level);
        if (level <= 0.001f)
            return;

        juce::Path shape;
        shape.addEllipse (lens);
        juce::DropShadow (colour.withAlpha (0.85f * level), juce::jmax (1, juce::roundToInt (8.0f * s)), {})
            .drawForPath (g, shape);

        const juce::Point hot (lens.getX() + 0.35f * diameter, lens.getY() + 0.35f * diameter);
        juce::ColourGradient lit (juce::Colours::white.withAlpha (level), hot,
                                  colour.withAlpha (level), hot.translated (0.7f * diameter, 0.0f), true);
        lit.addColour (0.45, colour.withAlpha (level));
        g.setGradientFill (lit);
        g.fillEllipse (lens);
    }

    //==============================================================================
    /** A raised black push key. Keys are black in both themes; only the
        shadows change. */
    inline void key (juce::Graphics& g, juce::Rectangle<float> r, bool pressed, const Theme& t, float s,
                     float radius = 3.0f)
    {
        const float w   = hairline (s);
        const float rad = radius * s;

        juce::Path shape;
        shape.addRoundedRectangle (r, rad);
        juce::DropShadow (juce::Colours::black.withAlpha (pressed ? t.keyDrop * 0.5f : t.keyDrop),
                          juce::jmax (1, juce::roundToInt (t.keyDropBlur * s)),
                          { 0, juce::roundToInt ((pressed ? 1.0f : 2.0f) * s) })
            .drawForPath (g, shape);

        g.setColour (juce::Colours::white.withAlpha (t.keyPlateHighlight));
        g.fillRoundedRectangle (r.translated (0.0f, w), rad);

        g.setGradientFill (juce::ColourGradient::vertical (pressed ? t.keyBottom : t.keyTop, r.getY(),
                                                           pressed ? t.keyTop : t.keyBottom, r.getBottom()));
        g.fillRoundedRectangle (r, rad);

        if (! pressed)
        {
            g.setColour (juce::Colours::white.withAlpha (t.keyShine));
            g.fillRect (r.reduced (rad, 0.0f).withY (r.getY() + w).withHeight (w));
        }

        g.setColour (t.keyEdge);
        g.drawRoundedRectangle (r.reduced (w * 0.5f), rad, w);
    }

    /** A key's rectangular lamp: amber with a glow when on. */
    inline void keyLamp (juce::Graphics& g, juce::Rectangle<float> r, bool on, const Theme& t, float s)
    {
        if (on)
        {
            juce::Path shape;
            shape.addRectangle (r);
            juce::DropShadow (t.ledAmber.withAlpha (0.8f), juce::jmax (1, juce::roundToInt (5.0f * s)), {})
                .drawForPath (g, shape);
        }
        g.setColour (on ? t.ledAmber : t.keyLampOff);
        g.fillRect (r);
    }

    /** A key's round status lamp. */
    inline void statusLamp (juce::Graphics& g, juce::Point<float> centre, float diameter, juce::Colour colour, float s)
    {
        const auto r = juce::Rectangle (diameter, diameter).withCentre (centre);
        juce::Path shape;
        shape.addEllipse (r);
        juce::DropShadow (colour.withAlpha (0.8f), juce::jmax (1, juce::roundToInt (5.0f * s)), {})
            .drawForPath (g, shape);
        g.setColour (colour);
        g.fillEllipse (r);
    }

    //==============================================================================
    /** A slotted screw head, `angle` radians across. */
    inline void screw (juce::Graphics& g, juce::Point<float> centre, float diameter, float angle, const Theme& t, float s)
    {
        const float w = hairline (s);
        const auto head = juce::Rectangle (diameter, diameter).withCentre (centre);
        g.setColour (t.bevelLight);
        g.fillEllipse (head.translated (0.0f, w));

        const juce::Point hot (centre.x - 0.2f * diameter, centre.y - 0.25f * diameter);
        juce::ColourGradient body (t.screwHi, hot, t.screwLo, hot.translated (0.8f * diameter, 0.0f), true);
        body.addColour (0.5, t.screwMid);
        g.setGradientFill (body);
        g.fillEllipse (head);

        const float k = diameter / 10.0f;
        juce::Path slot;
        slot.addRectangle (-3.5f * k, -0.75f * k, 7.0f * k, 1.5f * k);
        g.setColour (t.screwSlot);
        g.fillPath (slot, juce::AffineTransform::rotation (angle).translated (centre));
    }

    /** The faceplate: the plate gradient, the brushing, the outline and the
        four corner screws. Slow to draw: cache it (see PlateCache). */
    inline void faceplate (juce::Graphics& g, juce::Rectangle<float> r, const Theme& t, float s)
    {
        const float radius = 6.0f * s;
        juce::ColourGradient plate = juce::ColourGradient::vertical (t.plateTop, r.getY(), t.plateBottom, r.getBottom());
        plate.addColour (0.55, t.plateMid);
        g.setGradientFill (plate);
        g.fillRoundedRectangle (r, radius);

        {
            // 2 px brushing at 1x: a light line, then a dark line.
            const int line = juce::jmax (1, juce::roundToInt (s));
            juce::Image tile (juce::Image::ARGB, 8, 2 * line, true);
            {
                juce::Graphics tg (tile);
                tg.setColour (t.brushLight);
                tg.fillRect (0, 0, 8, line);
                tg.setColour (t.brushDark);
                tg.fillRect (0, line, 8, line);
            }
            g.setTiledImageFill (tile, 0, (int) r.getY(), 1.0f);
            g.fillRoundedRectangle (r, radius);
        }

        const float w = hairline (s);
        g.setColour (t.plateEdge);
        g.drawRoundedRectangle (r.reduced (w * 0.5f), radius, w);

        const float in = 12.0f * s;   // 7 px from the corner to a 10 px head
        const float d  = 10.0f * s;
        screw (g, { r.getX() + in,     r.getY() + in },      d, 0.35f, t, s);
        screw (g, { r.getRight() - in, r.getY() + in },      d, 1.95f, t, s);
        screw (g, { r.getX() + in,     r.getBottom() - in }, d, 1.10f, t, s);
        screw (g, { r.getRight() - in, r.getBottom() - in }, d, -0.5f, t, s);
    }

    //==============================================================================
    /** The knurled skirt and spun-metal cap, without the pointer, centred on
        `centre`. Doesn't change with the knob's value: cache it (KnobCache). */
    inline void knobBody (juce::Graphics& g, juce::Point<float> centre, float skirtD, float capD, const Theme& t)
    {
        const float k = skirtD / 128.0f;   // the big knob's skirt is 128 px
        const float w = juce::jmax (1.0f, k);
        const auto skirt = juce::Rectangle (skirtD, skirtD).withCentre (centre);

        juce::Path skirtShape;
        skirtShape.addEllipse (skirt);
        juce::DropShadow (juce::Colours::black.withAlpha (t.knobDrop), juce::jmax (1, juce::roundToInt (t.knobDropBlur * k)),
                          { 0, juce::roundToInt (7.0f * k) }).drawForPath (g, skirtShape);
        juce::DropShadow (juce::Colours::black.withAlpha (t.knobDrop + 0.05f), juce::jmax (1, juce::roundToInt (3.0f * k)),
                          { 0, juce::roundToInt (2.0f * k) }).drawForPath (g, skirtShape);
        if (t.knobRing > 0.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (t.knobRing));
            g.drawEllipse (skirt.expanded (0.5f * w), w);
        }

        // Knurling: ridges 3 degrees wide every 6.
        g.setColour (t.knurlLo);
        g.fillEllipse (skirt);
        juce::Path ridges;
        for (int i = 0; i < 60; ++i)
        {
            const float a = juce::degreesToRadians (6.0f * (float) i);
            ridges.addPieSegment (skirt, a, a + juce::degreesToRadians (3.0f), 0.0f);
        }
        g.setColour (t.knurlHi);
        g.fillPath (ridges);

        // Lit from above.
        const juce::Point light (centre.x, skirt.getY() + 0.32f * skirtD);
        juce::ColourGradient shade (juce::Colours::white.withAlpha (0.14f), light,
                                    juce::Colours::black.withAlpha (0.35f), light.translated (0.0f, 0.66f * skirtD), true);
        g.setGradientFill (shade);
        g.fillEllipse (skirt);

        // The cap: spun metal, four bright and four dark bands, starting 20 degrees round.
        const auto cap = juce::Rectangle (capD, capD).withCentre (centre);
        constexpr int wedges = 120;
        for (int i = 0; i < wedges; ++i)
        {
            const float a0 = juce::MathConstants<float>::twoPi * (float) i / (float) wedges;
            const float a1 = juce::MathConstants<float>::twoPi * (float) (i + 1) / (float) wedges;
            const float f  = ((a0 + a1) * 0.5f - juce::degreesToRadians (20.0f)) / juce::MathConstants<float>::twoPi;
            const float dark = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * 4.0f * f);
            juce::Path wedge;
            wedge.addPieSegment (cap, a0, a1 + 0.01f, 0.0f);
            g.setColour (t.capSilverHi.interpolatedWith (t.capSilverLo, dark));
            g.fillPath (wedge);
        }

        const juce::Point shine (cap.getX() + 0.4f * capD, cap.getY() + 0.3f * capD);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.35f), shine,
                                                 juce::Colours::white.withAlpha (0.0f), shine.translated (0.6f * capD, 0.0f), true));
        g.fillEllipse (cap);

        {
            juce::Graphics::ScopedSaveState state (g);
            juce::Path capShape;
            capShape.addEllipse (cap);
            g.reduceClipRegion (capShape);
            g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::transparentBlack, cap.getBottom() - 6.0f * k,
                                                               juce::Colours::black.withAlpha (0.25f), cap.getBottom()));
            g.fillRect (cap);
        }

        g.setColour (t.capRim);
        g.drawEllipse (cap.reduced (w * 0.5f), w);
    }

    /** The red pointer on a knob's cap, at `angle` radians from 12 o'clock. */
    inline void knobPointer (juce::Graphics& g, juce::Point<float> centre, float skirtD, float capD, float angle, const Theme& t)
    {
        const float k = skirtD / 128.0f;
        const float width = juce::jmax (1.5f, 3.0f * k);
        const float outer = capD * 0.5f - 5.0f * k;
        juce::Path pointer;
        pointer.addRoundedRectangle (-width * 0.5f, -outer, width, 26.0f * k, width * 0.5f);
        g.setColour (t.knobPointer);
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
    }

    /** The engraved 0 to 10 scale round a big knob: 11 ticks over 270 degrees. */
    inline void dialScale (juce::Graphics& g, juce::Point<float> centre, float k, const Theme& t, float s, bool numbers = true)
    {
        for (int i = 0; i <= 10; ++i)
        {
            const float a = juce::degreesToRadians (-135.0f + 27.0f * (float) i);
            const float len = (i % 5 == 0 ? 8.0f : 5.0f) * k;
            juce::Path tick;
            tick.addRectangle (-0.75f * k, -76.0f * k, 1.5f * k, len);
            g.setColour (t.ink);
            g.fillPath (tick, juce::AffineTransform::rotation (a).translated (centre));

            if (numbers)
            {
                const juce::Point at (centre.x + 84.0f * k * std::sin (a), centre.y - 84.0f * k * std::cos (a));
                g.setFont (Fonts::legend (10.0f * k, true));
                engravedText (g, juce::String (i), juce::Rectangle (16.0f * k, 10.0f * k).withCentre (at),
                              juce::Justification::centred, t.ink, t, s);
            }
        }
    }

    //==============================================================================
    /** Caches a knob's body as an image, one per size and theme. */
    class KnobCache
    {
    public:
        void draw (juce::Graphics& g, juce::Point<float> centre, float skirtD, float capD, const Theme& t)
        {
            const float scale  = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
            const float margin = std::ceil (26.0f * skirtD / 128.0f);
            const float size   = skirtD + 2.0f * margin;
            const Key key { juce::roundToInt (skirtD * 4.0f), juce::roundToInt (capD * 4.0f),
                            juce::roundToInt (scale * 100.0f), t.isDark };

            auto& image = images[key];
            if (image.isNull())
            {
                if (images.size() > 12)
                {
                    images.clear();
                    draw (g, centre, skirtD, capD, t);
                    return;
                }
                const auto pixels = (int) std::ceil (size * scale);
                image = juce::Image (juce::Image::ARGB, pixels, pixels, true);
                juce::Graphics ig (image);
                ig.addTransform (juce::AffineTransform::scale (scale));
                knobBody (ig, { size * 0.5f, size * 0.5f }, skirtD, capD, t);
            }

            g.drawImageTransformed (image, juce::AffineTransform::scale (1.0f / scale)
                                               .translated (centre.x - size * 0.5f, centre.y - size * 0.5f));
        }

    private:
        using Key = std::tuple<int, int, int, bool>;
        std::map<Key, juce::Image> images;
    };

    /** Caches a whole faceplate as an image. */
    class PlateCache
    {
    public:
        void draw (const juce::Graphics& g, juce::Rectangle<int> bounds, const Theme& t, float s)
        {
            const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
            if (image.isNull() || bounds != lastBounds || ! juce::exactlyEqual (scale, lastScale) || t.isDark != lastDark)
            {
                image = juce::Image (juce::Image::ARGB, (int) std::ceil ((float) bounds.getWidth() * scale),
                                     (int) std::ceil ((float) bounds.getHeight() * scale), true);
                juce::Graphics ig (image);
                ig.addTransform (juce::AffineTransform::scale (scale));
                faceplate (ig, bounds.withZeroOrigin().toFloat(), t, s);
                lastBounds = bounds;
                lastScale  = scale;
                lastDark   = t.isDark;
            }
            g.drawImageTransformed (image, juce::AffineTransform::scale (1.0f / scale)
                                               .translated ((float) bounds.getX(), (float) bounds.getY()));
        }

    private:
        juce::Image image;
        juce::Rectangle<int> lastBounds;
        float lastScale = 0.0f;
        bool  lastDark  = false;
    };

    //==============================================================================
    /** A horizontal fader: a cap with an index line in a groove cut into the
        plate. `x` is where the value is; the cap's centre follows it, kept
        inside the groove. */
    inline void fader (juce::Graphics& g, juce::Rectangle<float> r, float x, const Theme& t, float s)
    {
        const float grooveH = 6.0f * s;
        const auto groove = r.withSizeKeepingCentre (r.getWidth(), grooveH);
        recess (g, groove, grooveH * 0.5f, t.groove, t, s, { false, false });

        const float capW = 12.0f * s;
        const float capH = juce::jmin (20.0f * s, r.getHeight());
        const float cx = juce::jlimit (r.getX() + capW * 0.5f, r.getRight() - capW * 0.5f, x);
        const auto cap = juce::Rectangle (capW, capH).withCentre ({ cx, r.getCentreY() });

        juce::Path shape;
        shape.addRoundedRectangle (cap, 2.0f * s);
        juce::DropShadow (juce::Colours::black.withAlpha (0.45f), juce::jmax (1, juce::roundToInt (3.0f * s)),
                          { 0, juce::roundToInt (1.0f * s) }).drawForPath (g, shape);

        juce::ColourGradient body (t.faderCapEdge, cap.getX(), 0.0f, t.faderCapEdge, cap.getRight(), 0.0f, false);
        body.addColour (0.5, t.faderCapFace);
        g.setGradientFill (body);
        g.fillPath (shape);

        g.setColour (t.faderCapLine);
        g.fillRect (juce::Rectangle (1.5f * s, capH - 4.0f * s).withCentre (cap.getCentre()));
    }
}
