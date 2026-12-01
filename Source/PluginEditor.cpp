#include "PluginEditor.h"
#include <cmath>

namespace
{
    // Width of a (possibly kerned) string — JUCE 8 replacement for the deprecated
    // Font::getStringWidthFloat.
    float textWidth (const juce::Font& font, const juce::String& text)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (font, text, 0.0f, 0.0f);
        return ga.getBoundingBox (0, -1, true).getWidth();
    }

    void drawTracked (juce::Graphics& g, const juce::String& text, juce::Font font,
                      juce::Colour colour, juce::Rectangle<float> area,
                      juce::Justification just, float trackingEm = 0.0f)
    {
        g.setFont (font.withExtraKerningFactor (trackingEm));
        g.setColour (colour);
        g.drawText (text, area, just, false);
    }

    // Layered translucent halo behind a rounded rect (the tape-stop glow idiom).
    void glowRoundedRect (juce::Graphics& g, juce::Rectangle<float> r, float radius,
                          juce::Colour colour, float spread, int layers)
    {
        for (int i = layers; i >= 1; --i)
        {
            const float e = (float) i * spread;
            g.setColour (colour.withMultipliedAlpha (0.12f));
            g.fillRoundedRectangle (r.expanded (e), radius + e);
        }
    }

    juce::ColourGradient hSpectrum (juce::Rectangle<float> r)
    {
        juce::ColourGradient g (piano::cyan, r.getX(), r.getCentreY(),
                                piano::amber, r.getRight(), r.getCentreY(), false);
        g.addColour (1.0 / 3.0, piano::violet);
        g.addColour (2.0 / 3.0, piano::pink);
        return g;
    }
}

// ===========================================================================
// SUSTAIN button
// ===========================================================================
void SustainButton::paintButton (juce::Graphics& g, bool, bool shouldDrawDown)
{
    auto b = getLocalBounds().toFloat();
    const float s = b.getHeight() / 48.0f;
    const float radius = 12.0f * s;
    const bool on = isEngaged();

    if (on)
        glowRoundedRect (g, b, radius, piano::brand, 2.0f * s, 4);

    if (on)
        g.setGradientFill (juce::ColourGradient (piano::brand, b.getCentreX(), b.getY(),
                                                 piano::violet, b.getCentreX(), b.getBottom(), false));
    else
        g.setColour (piano::whiteAlpha (0.06f));
    g.fillRoundedRectangle (b, radius);

    if (shouldDrawDown)
    {
        g.setColour (juce::Colours::black.withAlpha (0.12f));
        g.fillRoundedRectangle (b, radius);
    }

    g.setColour (on ? juce::Colour::fromFloatRGBA (0.59f, 0.67f, 1.0f, 0.6f) : piano::whiteAlpha (0.12f));
    g.drawRoundedRectangle (b.reduced (0.5f), radius, juce::jmax (1.0f, s));

    {
        const float t = juce::jmax (1.0f, s);
        g.setColour (piano::whiteAlpha (on ? 0.30f : 0.06f));
        g.fillRect (juce::Rectangle<float> (b.getX() + radius, b.getY() + t, b.getWidth() - 2.0f * radius, t));
    }

    const juce::Colour fg = on ? juce::Colours::white : piano::textStrong;
    const juce::String label = on ? "PEDAL DOWN" : "SUSTAIN";
    auto font = fonts.bold (14.0f * s).withExtraKerningFactor (0.16f);
    const float tw = textWidth (font, label);

    const float dot = 9.0f * s, gap = 9.0f * s;
    const float x0 = b.getCentreX() - (dot + gap + tw) * 0.5f;
    const float cy = b.getCentreY();

    auto dotRect = juce::Rectangle<float> (x0, cy - dot * 0.5f, dot, dot);
    g.setColour (fg);
    g.fillRoundedRectangle (dotRect, 2.0f * s);

    g.setFont (font);
    g.setColour (fg);
    g.drawText (label, juce::Rectangle<float> (x0 + dot + gap, b.getY(), tw + 4.0f, b.getHeight()),
                juce::Justification::centredLeft, false);
}

// ===========================================================================
// MONO checkbox
// ===========================================================================
void MonoCheckbox::paintButton (juce::Graphics& g, bool, bool)
{
    auto b = getLocalBounds().toFloat();
    const float s = b.getHeight() / 15.0f;
    const bool on = getToggleState();

    const float boxD = 15.0f * s;
    auto box = juce::Rectangle<float> (b.getX(), b.getCentreY() - boxD * 0.5f, boxD, boxD);
    const float r = 4.0f * s;

    if (on)
    {
        glowRoundedRect (g, box, r, piano::brand, 1.5f * s, 3);
        g.setColour (piano::brand);
        g.fillRoundedRectangle (box, r);
        g.setColour (piano::brand);
        g.drawRoundedRectangle (box.reduced (0.5f), r, 1.5f * s);

        juce::Path tick;
        tick.startNewSubPath (box.getX() + boxD * 0.22f, box.getCentreY());
        tick.lineTo (box.getX() + boxD * 0.42f, box.getY() + boxD * 0.72f);
        tick.lineTo (box.getX() + boxD * 0.80f, box.getY() + boxD * 0.28f);
        g.setColour (piano::activeInk);
        g.strokePath (tick, juce::PathStrokeType (2.0f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setColour (piano::whiteAlpha (0.25f));
        g.drawRoundedRectangle (box.reduced (0.75f * s), r, 1.5f * s);
    }

    auto font = fonts.semi (10.0f * s).withExtraKerningFactor (0.12f);
    drawTracked (g, "MONO", fonts.semi (10.0f * s), on ? piano::textMid : piano::textDim,
                 juce::Rectangle<float> (box.getRight() + 8.0f * s, b.getY(),
                                         b.getWidth() - box.getWidth() - 8.0f * s, b.getHeight()),
                 juce::Justification::centredLeft, 0.12f);
    juce::ignoreUnused (font);
}

// ===========================================================================
// VIEW pill
// ===========================================================================
void ViewPill::paintButton (juce::Graphics& g, bool, bool)
{
    auto b = getLocalBounds().toFloat();
    const float s = b.getHeight() / 22.0f;
    const float radius = 7.0f * s;

    g.setColour (piano::whiteAlpha (0.05f));
    g.fillRoundedRectangle (b, radius);
    g.setColour (piano::brand.withAlpha (0.3f));
    g.drawRoundedRectangle (b.reduced (0.5f), radius, juce::jmax (1.0f, s));

    auto font = fonts.mono (9.0f * s);
    const juce::String state = audience ? "AUDIENCE" : "PLAYER";
    const juce::String glyph = juce::String::fromUTF8 ("\xe2\x87\x95");   // U+21D5 up-down arrow

    const float pad = 9.0f * s, gap = 5.0f * s;
    float x = b.getX() + pad;
    const float wView  = textWidth (font, "VIEW");
    const float wState = textWidth (font, state);

    g.setFont (font);
    g.setColour (piano::textDim);
    g.drawText ("VIEW", juce::Rectangle<float> (x, b.getY(), wView + 2.0f, b.getHeight()), juce::Justification::centredLeft, false);
    x += wView + gap;
    g.setColour (piano::textMid);
    g.drawText (state, juce::Rectangle<float> (x, b.getY(), wState + 2.0f, b.getHeight()), juce::Justification::centredLeft, false);
    x += wState + gap;
    g.setFont (fonts.mono (11.0f * s));
    g.setColour (piano::brand);
    g.drawText (glyph, juce::Rectangle<float> (x, b.getY(), 12.0f * s, b.getHeight()), juce::Justification::centredLeft, false);
}

// ===========================================================================
// Preset chip
// ===========================================================================
void PresetChip::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    auto b = getLocalBounds().toFloat();
    const float s = b.getHeight() / 24.0f;
    const float radius = 8.0f * s;

    if (active)
    {
        glowRoundedRect (g, b, radius, piano::brand, 2.0f * s, 3);
        g.setGradientFill (juce::ColourGradient (piano::cyan, b.getX(), b.getCentreY(),
                                                 piano::violet, b.getRight(), b.getCentreY(), false));
        g.fillRoundedRectangle (b, radius);
        g.setColour (piano::activeInk);
    }
    else
    {
        g.setColour (piano::whiteAlpha (highlighted ? 0.10f : 0.05f));
        g.fillRoundedRectangle (b, radius);
        g.setColour (piano::grey);
    }

    g.setFont (fonts.semi (10.0f * s));
    g.drawText (text, b, juce::Justification::centred, false);
}

// ===========================================================================
// Mic knob
// ===========================================================================
MicKnob::MicKnob (PianoFonts& f, juce::Colour accentColour, juce::String labelText)
    : fonts (f), accent (accentColour), label (std::move (labelText))
{
    slider.setRange (0.0, 1.0, 0.0);
    slider.setValue (0.4, juce::dontSendNotification);
    slider.onValueChange = [this] { repaint(); };
}

void MicKnob::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const float s = b.getWidth() / 158.0f;            // design third-column width
    const float arcD = juce::jmin (b.getWidth(), 104.0f * s);
    const float cx = b.getCentreX();
    const float cy = arcD * 0.5f;
    const float radius = arcD * 0.35f;
    const float stroke = arcD * 0.05f;

    const float level = (float) slider.getValue();
    const juce::Colour col = mono ? piano::grey : accent;

    // 270 deg arc with the gap at bottom-centre: start 225 deg, sweep clockwise 270 deg.
    const float start = juce::degreesToRadians (225.0f);
    const float full  = juce::degreesToRadians (270.0f);

    juce::Path track;
    track.addCentredArc (cx, cy, radius, radius, 0.0f, start, start + full, true);
    g.setColour (piano::whiteAlpha (0.12f));
    g.strokePath (track, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (level > 0.001f)
    {
        juce::Path val;
        val.addCentredArc (cx, cy, radius, radius, 0.0f, start, start + full * level, true);
        const float glow = mono ? 2.5f : (3.0f + level * 9.0f);
        // Glow: a wide soft stroke under the crisp one.
        g.setColour (col.withAlpha (0.35f));
        g.strokePath (val, juce::PathStrokeType (stroke + glow * 0.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (col);
        g.strokePath (val, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float dotR = (4.0f + level * 5.0f) * (arcD / 104.0f);
    g.setColour (col.withAlpha (0.4f));
    g.fillEllipse (juce::Rectangle<float> (dotR * 2.4f, dotR * 2.4f).withCentre ({ cx, cy }));
    g.setColour (col);
    g.fillEllipse (juce::Rectangle<float> (dotR * 2.0f, dotR * 2.0f).withCentre ({ cx, cy }));

    const float labelY = arcD + 12.0f * s;
    drawTracked (g, label, fonts.semi (11.0f * s), mono ? piano::grey : piano::textMid,
                 juce::Rectangle<float> (0.0f, labelY, b.getWidth(), 14.0f * s),
                 juce::Justification::centred, 0.12f);

    g.setFont (fonts.mono (11.0f * s));
    g.setColour (col);
    g.drawText (juce::String (juce::roundToInt (level * 100.0f)) + "%",
                juce::Rectangle<float> (0.0f, labelY + 16.0f * s, b.getWidth(), 14.0f * s),
                juce::Justification::centred, false);
}

void MicKnob::mouseDown (const juce::MouseEvent&)
{
    dragStartValue = slider.getValue();
}

void MicKnob::mouseDrag (const juce::MouseEvent& e)
{
    const double delta = -e.getDistanceFromDragStartY() * 0.005;   // up = increase
    slider.setValue (juce::jlimit (0.0, 1.0, dragStartValue + delta), juce::sendNotificationSync);
}

// ===========================================================================
// On-screen keyboard
// ===========================================================================
int PianoKeyboard::whitePitch (int whiteIndex)
{
    static const int semis[7] = { 0, 2, 4, 5, 7, 9, 11 };
    return 36 + 12 * (whiteIndex / 7) + semis[whiteIndex % 7];   // 36 == C2
}

int PianoKeyboard::noteAt (juce::Point<float> pos) const
{
    const float ww = (float) getWidth() / (float) kNumWhite;
    const float bw = ww * 0.62f;
    const float bh = (float) getHeight() * 0.61f;

    if (pos.y < bh)
        for (int i = 0; i < kNumWhite - 1; ++i)
            if (i % 7 == 0 || i % 7 == 1 || i % 7 == 3 || i % 7 == 4 || i % 7 == 5)
            {
                const float bx = (float) (i + 1) * ww - bw * 0.5f;
                if (pos.x >= bx && pos.x < bx + bw)
                    return whitePitch (i) + 1;
            }

    const int wi = juce::jlimit (0, kNumWhite - 1, (int) (pos.x / ww));
    return whitePitch (wi);
}

void PianoKeyboard::playNote (int note)
{
    currentNote = note;
    processor.keyboardState.noteOn (1, note, 0.8f);
}

void PianoKeyboard::stopNote()
{
    if (currentNote >= 0)
        processor.keyboardState.noteOff (1, currentNote, 0.0f);
    currentNote = -1;
}

void PianoKeyboard::mouseDown (const juce::MouseEvent& e)
{
    stopNote();
    playNote (noteAt (e.position));
    repaint();
}

void PianoKeyboard::mouseDrag (const juce::MouseEvent& e)
{
    const int n = noteAt (e.position);
    if (n != currentNote)
    {
        if (currentNote >= 0) processor.keyboardState.noteOff (1, currentNote, 0.0f);
        playNote (n);
        repaint();
    }
}

void PianoKeyboard::mouseUp (const juce::MouseEvent&)   { stopNote(); repaint(); }
void PianoKeyboard::mouseExit (const juce::MouseEvent&) { stopNote(); repaint(); }

void PianoKeyboard::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const float ww = b.getWidth() / (float) kNumWhite;
    const float h = b.getHeight();
    const float s = h / 96.0f;

    // White keys.
    for (int i = 0; i < kNumWhite; ++i)
    {
        const int pitch = whitePitch (i);
        const float lvl = processor.getNoteLevel (pitch);
        const bool pressed = (currentNote == pitch);
        auto rect = juce::Rectangle<float> (i * ww, 0.0f, ww - 1.0f, h);

        juce::Colour fill = piano::whiteKey;
        if (pressed)        fill = piano::whitePress;
        else if (lvl > 0.0f) fill = piano::mix2 (piano::whiteKey, piano::whitePress, juce::jmin (1.0f, lvl * 1.6f));

        auto drawn = pressed ? rect.translated (0.0f, 2.0f * s) : rect;
        g.setColour (fill);
        g.fillRoundedRectangle (drawn.getX(), drawn.getY(), drawn.getWidth(), drawn.getHeight(),
                                4.0f * s);

        // Bottom inset shadow.
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.fillRect (drawn.getX(), drawn.getBottom() - 8.0f * s, drawn.getWidth(), 8.0f * s);

        // Right border.
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (rect.getRight() - 1.0f, 0.0f, 1.0f, h);

        const float glow = juce::jmax (pressed ? 0.8f : 0.0f, lvl);
        if (glow > 0.04f)
        {
            g.setColour (piano::cyan.withAlpha (juce::jmin (0.5f, glow * 0.5f)));
            g.fillRoundedRectangle (drawn.reduced (1.0f), 4.0f * s);
        }
    }

    // Black keys (sharps) on top.
    const float bw = ww * 0.62f;
    const float bh = h * 0.61f;
    for (int i = 0; i < kNumWhite - 1; ++i)
        if (i % 7 == 0 || i % 7 == 1 || i % 7 == 3 || i % 7 == 4 || i % 7 == 5)
        {
            const int pitch = whitePitch (i) + 1;
            const float lvl = processor.getNoteLevel (pitch);
            const bool pressed = (currentNote == pitch);
            const float bx = (float) (i + 1) * ww - bw * 0.5f;
            auto rect = juce::Rectangle<float> (bx, 0.0f, bw, bh);

            juce::Colour fill = piano::blackKey;
            if (pressed)         fill = piano::blackPress;
            else if (lvl > 0.0f) fill = piano::mix2 (piano::blackKey, piano::blackPress, juce::jmin (1.0f, lvl * 1.6f));

            auto drawn = pressed ? rect.translated (0.0f, 2.0f * s) : rect;
            g.setColour (fill);
            g.fillRoundedRectangle (drawn.getX(), drawn.getY(), drawn.getWidth(), drawn.getHeight(), 3.0f * s);

            const float glow = juce::jmax (pressed ? 0.8f : 0.0f, lvl);
            if (glow > 0.04f)
            {
                g.setColour (piano::cyan.withAlpha (juce::jmin (0.6f, glow * 0.6f)));
                g.fillRoundedRectangle (drawn, 3.0f * s);
            }
        }
}

// ===========================================================================
// Editor
// ===========================================================================
namespace
{
    const char* kShortNames[4] = { "Concert", "Felt", "Pop", "Cinematic" };
    const char* kFullNames[4]  = { "Concert Grand", "Felt Intimate", "Pop Upright", "Cinematic" };
    const char* kSliderLabels[5] = { "REVERB", "TONE", "DYNAMICS", "PEDAL NOISE", "KEY NOISE" };
    const char* kSliderParams[5] = { "reverb", "tone", "dynamics", "pedalNoise", "keyNoise" };
    const char* kMicLabels[3] = { "CLOSE", "MAIN", "ROOM" };
    const char* kMicParams[3] = { "micClose", "micMain", "micRoom" };
}

ZandersPianoAudioProcessorEditor::ZandersPianoAudioProcessorEditor (ZandersPianoAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), processorRef (p)
{
    presetParam = processorRef.apvts.getRawParameterValue ("preset");
    perspParam  = processorRef.apvts.getRawParameterValue ("perspective");
    monoParam   = processorRef.apvts.getRawParameterValue ("mono");
    toneParam   = processorRef.apvts.getRawParameterValue ("tone");

    for (int i = 0; i < 4; ++i)
    {
        auto* chip = new PresetChip (fonts, kShortNames[i]);
        chip->onClick = [this, i] { presetClicked (i); };
        addAndMakeVisible (chip);
        presetChips.add (chip);
    }

    const juce::Colour micCols[3] = { piano::cyan, piano::violet, piano::pink };
    for (int i = 0; i < 3; ++i)
    {
        auto* knob = new MicKnob (fonts, micCols[i], kMicLabels[i]);
        addAndMakeVisible (knob);
        micKnobs.add (knob);
        micAttachments[(size_t) i] = std::make_unique<APVTS::SliderAttachment> (
            processorRef.apvts, kMicParams[i], knob->getSlider());
    }

    setupSlider (0, kSliderParams[0], piano::cyan, piano::violet);
    setupSlider (1, kSliderParams[1], piano::cyan, piano::violet);
    setupSlider (2, kSliderParams[2], piano::cyan, piano::violet);
    setupSlider (3, kSliderParams[3], piano::pink, piano::amber);
    setupSlider (4, kSliderParams[4], piano::pink, piano::amber);

    addAndMakeVisible (sustainButton);
    sustainAttachment = std::make_unique<APVTS::ButtonAttachment> (processorRef.apvts, "sustain", sustainButton);

    addAndMakeVisible (monoButton);
    monoAttachment = std::make_unique<APVTS::ButtonAttachment> (processorRef.apvts, "mono", monoButton);

    addAndMakeVisible (viewButton);
    viewButton.onClick = [this]
    {
        const bool toAudience = ! (perspParam->load() >= 0.5f);
        if (auto* pp = processorRef.apvts.getParameter ("perspective"))
            pp->setValueNotifyingHost (toAudience ? 1.0f : 0.0f);
    };

    addAndMakeVisible (keyboard);

    grandButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    grandButton.setColour (juce::TextButton::buttonOnColourId, juce::Colours::transparentBlack);
    grandButton.setTooltip ("Sound source: click to use the built-in synth or load a sample folder");
    grandButton.onClick = [this] { showSampleMenu(); };
    addAndMakeVisible (grandButton);

    setResizable (true, true);
    setResizeLimits ((int) (designWidth * 0.6f), (int) (designHeight * 0.6f),
                     (int) (designWidth * 1.6f), (int) (designHeight * 1.6f));
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) designWidth / (double) designHeight);

    setSize ((int) designWidth, (int) designHeight);
    startTimerHz (30);
}

ZandersPianoAudioProcessorEditor::~ZandersPianoAudioProcessorEditor()
{
    for (auto& s : sliders)
        s.setLookAndFeel (nullptr);
}

void ZandersPianoAudioProcessorEditor::setupSlider (int index, const char* paramID,
                                                    juce::Colour from, juce::Colour to)
{
    auto& sl = sliders[(size_t) index];
    sl.setSliderStyle (juce::Slider::LinearHorizontal);
    sl.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sl.setRange (0.0, 1.0, 0.001);
    sl.setLookAndFeel (&lnf);
    sl.getProperties().set (ZandersPianoLookAndFeel::gradStartId, (juce::int64) from.getARGB());
    sl.getProperties().set (ZandersPianoLookAndFeel::gradEndId,   (juce::int64) to.getARGB());
    addAndMakeVisible (sl);
    sliderAttachments[(size_t) index] = std::make_unique<APVTS::SliderAttachment> (
        processorRef.apvts, paramID, sl);
}

ZandersPianoAudioProcessorEditor::Layout
ZandersPianoAudioProcessorEditor::computeLayout (float widthPx) const
{
    Layout L;
    const float s = widthPx / designWidth;
    L.s = s;
    auto R = [s] (float x, float y, float w, float h)
    {
        return juce::Rectangle<float> (x * s, y * s, w * s, h * s);
    };

    const float padX = 24.0f, contentW = 852.0f;
    const float lx = padX;
    const float gap = 26.0f;
    const float leftW  = contentW * (1.25f / 2.25f);
    const float rightW = contentW * (1.0f  / 2.25f);
    const float rx = padX + leftW + gap;
    const float thirdW = leftW / 3.0f;

    L.panel = juce::Rectangle<float> (0, 0, widthPx, designHeight * s);
    L.header = R (padX, 26, contentW, 24);

    const float mainTop = 70.0f;

    // Left column.
    L.micHeader = R (lx, mainTop, leftW, 16);
    for (int i = 0; i < 3; ++i)
        L.micKnob[i] = R (lx + (float) i * thirdW, 104, thirdW, 143);
    L.monoBox     = R (lx, 261, 110, 15);
    L.stereoLabel = R (lx, 286, leftW, 12);
    L.stereoTrack = R (lx, 306, leftW, 10);
    L.stereoLR    = R (lx, 321, leftW, 8);
    L.outputLabel = R (lx, 345, leftW, 12);
    L.outputTrack = R (lx, 365, leftW, 6);

    // Right column.
    L.sustain      = R (rx, mainTop, rightW, 48);
    L.voicingLabel = R (rx, 136, rightW, 12);
    L.voicingBars  = R (rx, 157, rightW, 60);
    L.gridDivider  = R (rx, 235, rightW, 1);

    const float colGap = 22.0f;
    const float colW = (rightW - colGap) * 0.5f;
    const float gridTop = 253.0f, rowStride = 12.0f + 8.0f + 18.0f + 14.0f;
    for (int k = 0; k < 5; ++k)
    {
        const int row = k / 2, col = k % 2;
        const float cellX = rx + (float) col * (colW + colGap);
        const float cellY = gridTop + (float) row * rowStride;
        L.sliderLabel[k] = R (cellX, cellY, colW, 12);
        L.sliderTrack[k] = R (cellX, cellY + 20.0f, colW, 18);
    }

    // Keyboard.
    L.kbDivider = R (padX, 395, contentW, 1);
    L.kbCaption = R (padX, 417, contentW, 12);
    L.keyboard  = R (padX, 439, contentW, 96);

    return L;
}

void ZandersPianoAudioProcessorEditor::resized()
{
    layout = computeLayout ((float) getWidth());

    sustainButton.setBounds (layout.sustain.toNearestInt());
    monoButton.setBounds (layout.monoBox.toNearestInt());
    keyboard.setBounds (layout.keyboard.toNearestInt());

    for (int i = 0; i < 3; ++i)
        micKnobs[i]->setBounds (layout.micKnob[i].toNearestInt());
    for (int k = 0; k < 5; ++k)
        sliders[(size_t) k].setBounds (layout.sliderTrack[k].toNearestInt());

    positionTextComponents (layout);
    rebuildBackground();
}

void ZandersPianoAudioProcessorEditor::positionTextComponents (const Layout& L)
{
    const float s = L.s;

    // GRAND pill: just right of the wordmark.
    auto wf = fonts.semi (17.0f * s);
    const float wordEnd = L.panel.getX() + 24.0f * s + textWidth (wf, "Zanders") + textWidth (wf, "Piano");
    const float gw = textWidth (fonts.semi (10.0f * s), "GRAND") + 22.0f * s;
    const float gh = 20.0f * s;
    grandPillBounds = { wordEnd + 12.0f * s, L.header.getCentreY() - gh * 0.5f, gw, gh };
    grandButton.setBounds (grandPillBounds.toNearestInt());

    // Preset chips, laid out right-to-left.
    const float chipH = 24.0f * s;
    float right = L.panel.getRight() - 24.0f * s;
    for (int i = 3; i >= 0; --i)
    {
        const float w = textWidth (fonts.semi (10.0f * s), presetChips[i]->getText()) + 26.0f * s;
        presetChips[i]->setBounds (juce::Rectangle<float> (right - w, L.header.getY(), w, chipH).toNearestInt());
        right -= w + 6.0f * s;
    }

    // VIEW pill, right-aligned in the mic header.
    auto vf = fonts.mono (9.0f * s);
    const float vw = textWidth (vf, "VIEW") + textWidth (vf, "AUDIENCE") + 14.0f * s + 24.0f * s;
    const float vh = 22.0f * s;
    viewButton.setBounds (juce::Rectangle<float> (L.micHeader.getRight() - vw,
                                                  L.micHeader.getCentreY() - vh * 0.5f, vw, vh).toNearestInt());
}

void ZandersPianoAudioProcessorEditor::rebuildBackground()
{
    const int w = juce::jmax (1, getWidth());
    const int h = juce::jmax (1, getHeight());
    background = juce::Image (juce::Image::ARGB, w, h, true);
    juce::Graphics g (background);

    const float s = layout.s;
    auto card = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    const float radius = 16.0f * s;

    juce::ColourGradient grad (piano::panelTop, (float) w * 0.5f, -0.2f * (float) h,
                               piano::panelBot, (float) w * 0.5f, (float) h * 0.7f, true);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (card, radius);

    g.setColour (piano::whiteAlpha (0.06f));
    g.drawRoundedRectangle (card.reduced (0.5f), radius, juce::jmax (1.0f, s));
}

void ZandersPianoAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (background, 0, 0);

    const float s = layout.s;

    // Dividers.
    g.setColour (piano::whiteAlpha (0.06f));
    g.fillRect (layout.gridDivider);
    g.fillRect (layout.kbDivider);

    drawHeader (g, layout);

    // MIC BLEND header text + STEREO read-out.
    drawTracked (g, "MIC BLEND", fonts.semi (11.0f * s), piano::textMid,
                 layout.micHeader, juce::Justification::centredLeft, 0.16f);
    {
        const float mbW = textWidth (fonts.semi (11.0f * s).withExtraKerningFactor (0.16f), "MIC BLEND");
        const float close = (float) micKnobs[0]->getSlider().getValue();
        const float main  = (float) micKnobs[1]->getSlider().getValue();
        const float room  = (float) micKnobs[2]->getSlider().getValue();
        const juce::String val = shownMono ? juce::String ("MONO")
                                           : juce::String (juce::roundToInt (PianoEngine::stereoWidth (close, main, room) * 100.0f)) + "%";
        auto area = layout.micHeader.withTrimmedLeft (mbW + 12.0f * s);
        g.setFont (fonts.mono (9.0f * s));
        g.setColour (piano::textDim);
        g.drawText ("STEREO ", area, juce::Justification::centredLeft, false);
        const float sw = textWidth (fonts.mono (9.0f * s), "STEREO ");
        g.setColour (piano::textMid);
        g.drawText (val, area.withTrimmedLeft (sw), juce::Justification::centredLeft, false);
    }

    drawStereoMeter (g, layout);
    drawOutputMeter (g, layout);
    drawVoicing (g, layout);
    drawSliderLabels (g, layout);

    drawTracked (g, juce::String ("C2 ") + juce::String::fromUTF8 ("\xe2\x80\x94") + " C5",   // U+2014 em dash
                 fonts.mono (9.0f * s), piano::textDim, layout.kbCaption,
                 juce::Justification::centredLeft, 0.18f);
}

void ZandersPianoAudioProcessorEditor::drawHeader (juce::Graphics& g, const Layout& L)
{
    const float s = L.s;

    // Wordmark.
    auto wf = fonts.semi (17.0f * s);
    g.setFont (wf);
    const float x = L.panel.getX() + 24.0f * s;
    const float aw = textWidth (wf, "Zanders");
    g.setColour (piano::textStrong);
    g.drawText ("Zanders", juce::Rectangle<float> (x, L.header.getY(), aw + 2.0f, L.header.getHeight()),
                juce::Justification::centredLeft, false);
    g.setColour (piano::brand);
    g.drawText ("Piano", juce::Rectangle<float> (x + aw, L.header.getY(), textWidth (wf, "Piano") + 2.0f, L.header.getHeight()),
                juce::Justification::centredLeft, false);

    // GRAND pill.
    g.setColour (piano::brand.withAlpha (0.12f));
    g.fillRoundedRectangle (grandPillBounds, juce::jmin (20.0f * s, grandPillBounds.getHeight() * 0.5f));
    drawTracked (g, "GRAND", fonts.semi (10.0f * s), piano::brand, grandPillBounds, juce::Justification::centred, 0.14f);

    // PRESET label + active preset name, to the left of the chips.
    const float leftChipX = (float) presetChips[0]->getX();
    const int idx = juce::jlimit (0, 3, shownPreset < 0 ? 0 : shownPreset);
    const float nameW = 92.0f * s;
    auto nameArea = juce::Rectangle<float> (leftChipX - 6.0f * s - nameW, L.header.getY(), nameW, L.header.getHeight());
    drawTracked (g, kFullNames[idx], fonts.semi (11.0f * s), piano::textMid, nameArea, juce::Justification::centredRight, 0.0f);

    auto labelArea = juce::Rectangle<float> (nameArea.getX() - 10.0f * s - 60.0f * s, L.header.getY(), 60.0f * s, L.header.getHeight());
    drawTracked (g, "PRESET", fonts.mono (9.0f * s), piano::textDim, labelArea, juce::Justification::centredRight, 0.18f);
}

void ZandersPianoAudioProcessorEditor::drawStereoMeter (juce::Graphics& g, const Layout& L)
{
    const float s = L.s;
    const float close = (float) micKnobs[0]->getSlider().getValue();
    const float main  = (float) micKnobs[1]->getSlider().getValue();
    const float room  = (float) micKnobs[2]->getSlider().getValue();
    const float stereoW = PianoEngine::stereoWidth (close, main, room);

    drawTracked (g, "STEREO IMAGE", fonts.sans (10.0f * s), piano::textDim, L.stereoLabel, juce::Justification::centredLeft, 0.10f);
    {
        const juce::String val = shownMono ? juce::String ("MONO")
                                           : juce::String (juce::roundToInt (stereoW * 100.0f)) + "%";
        g.setFont (fonts.mono (10.0f * s));
        g.setColour (piano::textMid);
        g.drawText (val, L.stereoLabel, juce::Justification::centredRight, false);
    }

    auto track = L.stereoTrack;
    g.setColour (piano::whiteAlpha (shownMono ? 0.04f : 0.07f));
    g.fillRoundedRectangle (track, track.getHeight() * 0.5f);

    if (shownMono)
    {
        auto band = juce::Rectangle<float> (track.getWidth() * 0.016f, track.getHeight()).withCentre (track.getCentre());
        g.setColour (piano::textDim.withAlpha (0.55f));
        g.fillRoundedRectangle (band, band.getHeight() * 0.5f);
    }
    else
    {
        const float halfPct = (8.0f + stereoW * 38.0f) / 100.0f;
        const float bandW = track.getWidth() * halfPct * 2.0f;
        auto band = juce::Rectangle<float> (bandW, track.getHeight()).withCentre (track.getCentre());
        g.setColour (piano::brand.withAlpha (0.45f));
        g.fillRoundedRectangle (band.expanded (2.0f * s), band.getHeight() * 0.5f + 2.0f * s);
        g.setGradientFill (juce::ColourGradient (piano::cyan, band.getX(), band.getCentreY(),
                                                 piano::pink, band.getRight(), band.getCentreY(), false));
        g.fillRoundedRectangle (band, band.getHeight() * 0.5f);
    }

    // Centre tick.
    g.setColour (piano::whiteAlpha (0.25f));
    g.fillRect (track.getCentreX() - 0.5f, track.getY(), 1.0f, track.getHeight());

    // L / R labels (swapped in Audience view).
    const bool aud = viewButton.isAudience();
    g.setFont (fonts.mono (8.0f * s));
    g.setColour (piano::textFaint);
    g.drawText (aud ? "R" : "L", L.stereoLR, juce::Justification::centredLeft, false);
    g.drawText (aud ? "L" : "R", L.stereoLR, juce::Justification::centredRight, false);
}

void ZandersPianoAudioProcessorEditor::drawOutputMeter (juce::Graphics& g, const Layout& L)
{
    const float s = L.s;
    const float db = processorRef.getOutputLevelDb();
    const float level = juce::jlimit (0.0f, 1.0f, (db + 42.0f) / 42.0f);

    drawTracked (g, "OUTPUT", fonts.sans (10.0f * s), piano::textDim, L.outputLabel, juce::Justification::centredLeft, 0.10f);
    g.setFont (fonts.mono (10.0f * s));
    g.setColour (piano::textMid);
    g.drawText (juce::String (db, 1) + " dB", L.outputLabel, juce::Justification::centredRight, false);

    auto track = L.outputTrack;
    g.setColour (piano::whiteAlpha (0.10f));
    g.fillRoundedRectangle (track, track.getHeight() * 0.5f);

    if (level > 0.001f)
    {
        auto fill = track.withWidth (track.getWidth() * level);
        g.setGradientFill (hSpectrum (track));
        g.fillRoundedRectangle (fill, track.getHeight() * 0.5f);
    }
}

void ZandersPianoAudioProcessorEditor::drawVoicing (juce::Graphics& g, const Layout& L)
{
    const float s = L.s;

    drawTracked (g, "VOICING", fonts.sans (10.0f * s), piano::textDim, L.voicingLabel, juce::Justification::centredLeft, 0.10f);
    {
        const float tone = toneParam->load();
        const juce::String word = tone < 0.34f ? "WARM" : (tone > 0.66f ? "BRIGHT" : "NEUTRAL");
        g.setFont (fonts.semi (10.0f * s));
        g.setColour (piano::amber);
        g.drawText (word, L.voicingLabel, juce::Justification::centredRight, false);
    }

    auto area = L.voicingBars;
    const int N = PianoEngine::kNumBins;
    const float gap = 2.0f * s;
    const float barW = (area.getWidth() - (float) (N - 1) * gap) / (float) N;
    for (int i = 0; i < N; ++i)
    {
        const float hv = juce::jlimit (0.0f, 1.0f, spectrumBins[i]);
        const float bh = juce::jmax (1.0f, hv * area.getHeight());
        const float bx = area.getX() + (float) i * (barW + gap);
        auto bar = juce::Rectangle<float> (bx, area.getBottom() - bh, barW, bh);
        g.setColour (piano::spectrum ((float) i / (float) (N - 1)).withAlpha (0.55f + 0.45f * hv));
        g.fillRoundedRectangle (bar, juce::jmin (2.0f * s, barW * 0.5f));
    }
}

void ZandersPianoAudioProcessorEditor::drawSliderLabels (juce::Graphics& g, const Layout& L)
{
    const float s = L.s;
    for (int k = 0; k < 5; ++k)
    {
        drawTracked (g, kSliderLabels[k], fonts.sans (10.0f * s), piano::textDim,
                     L.sliderLabel[k], juce::Justification::centredLeft, 0.08f);
        g.setFont (fonts.mono (10.0f * s));
        g.setColour (piano::textMid);
        g.drawText (juce::String (juce::roundToInt ((float) sliders[(size_t) k].getValue() * 100.0f)) + "%",
                    L.sliderLabel[k], juce::Justification::centredRight, false);
    }
}

void ZandersPianoAudioProcessorEditor::presetClicked (int index)
{
    if (auto* pp = processorRef.apvts.getParameter ("preset"))
        pp->setValueNotifyingHost (index / 3.0f);   // 4 choices -> normalised index/3
}

void ZandersPianoAudioProcessorEditor::syncFromParams()
{
    const int pre = juce::jlimit (0, 3, (int) presetParam->load());
    if (pre != shownPreset)
    {
        shownPreset = pre;
        for (int i = 0; i < 4; ++i)
            presetChips[i]->setActiveState (i == pre);
        repaint (layout.header.toNearestInt());
    }

    const bool mono = monoParam->load() >= 0.5f;
    if (mono != shownMono)
    {
        shownMono = mono;
        for (int i = 0; i < 3; ++i)
            micKnobs[i]->setMono (mono);
        repaint (layout.micHeader.getUnion (layout.stereoLR).toNearestInt());
    }

    viewButton.setAudience (perspParam->load() >= 0.5f);
}

void ZandersPianoAudioProcessorEditor::timerCallback()
{
    processorRef.copySpectrum (spectrumBins, PianoEngine::kNumBins);
    sustainButton.setPedalActive (processorRef.isSustainActive());
    syncFromParams();

    repaint (layout.voicingBars.toNearestInt());
    repaint (layout.outputLabel.getUnion (layout.outputTrack).toNearestInt());
    repaint (layout.stereoLabel.getUnion (layout.stereoLR).toNearestInt());
    repaint (layout.micHeader.toNearestInt());
    keyboard.repaint();
}

void ZandersPianoAudioProcessorEditor::showSampleMenu()
{
    juce::PopupMenu m;
    const bool synth = processorRef.getSampleSourceName() == "Synthesized";
    const bool busy  = processorRef.isLoadingSamples();

    if (busy)
        m.addItem (99, "Loading samples…", false, false);

    m.addItem (1, "Synthesized (built-in)", ! busy, synth);
    m.addItem (2, "Load sample folder…", ! busy);

    m.addSeparator();
    if (auto* sc = processorRef.apvts.getParameter ("studioChain"))
        m.addItem (20, "Studio chain (EQ + compressor)", true, sc->getValue() >= 0.5f);

    if (! synth)
    {
        m.addSeparator();
        m.addItem (3, processorRef.getSampleSourceName() + " — " + processorRef.getSampleSourceDetail(),
                   false, false);

        // Velocity layers traded against memory: a full multi-layer grand piano
        // is about a gigabyte of RAM, which not every session can spare.
        const auto budget = processorRef.getLayerBudget();
        juce::PopupMenu layers;
        layers.addItem (10, "All layers — best expression",  ! busy, budget == SampleLibrary::LayerBudget::Full);
        layers.addItem (11, "8 layers — half the memory",    ! busy, budget == SampleLibrary::LayerBudget::Half);
        layers.addItem (12, "4 layers — lightest",           ! busy, budget == SampleLibrary::LayerBudget::Light);
        m.addSubMenu ("Velocity layers", layers, ! busy);
    }

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&grandButton),
                     [this] (int r)
                     {
                         switch (r)
                         {
                             case 1:  processorRef.useSynth(); break;
                             case 2:  chooseSampleFolder(); break;
                             case 10: processorRef.setLayerBudget (SampleLibrary::LayerBudget::Full); break;
                             case 11: processorRef.setLayerBudget (SampleLibrary::LayerBudget::Half); break;
                             case 12: processorRef.setLayerBudget (SampleLibrary::LayerBudget::Light); break;
                             case 20:
                                 if (auto* sc = processorRef.apvts.getParameter ("studioChain"))
                                 {
                                     const bool on = sc->getValue() >= 0.5f;
                                     sc->setValueNotifyingHost (on ? 0.0f : 1.0f);
                                 }
                                 break;
                             default: break;
                         }
                     });
}

void ZandersPianoAudioProcessorEditor::chooseSampleFolder()
{
    chooser = std::make_unique<juce::FileChooser> (
        "Select a folder of piano samples (named by note, e.g. C4.wav or A0v12.flac)",
        SampleLibrary::supportFolder().getChildFile ("Samples"),
        juce::String());

    const auto flags = juce::FileBrowserComponent::openMode
                     | juce::FileBrowserComponent::canSelectDirectories;

    chooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        const auto folder = fc.getResult();
        if (folder.isDirectory())
            processorRef.loadSampleFolderAsync (folder);
    });
}
