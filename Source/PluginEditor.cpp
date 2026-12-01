#include "PluginEditor.h"
#include <array>
#include <cmath>

namespace
{
    namespace Draw  = Zanders::Draw;
    namespace Fonts = Zanders::Fonts;

    constexpr std::array<const char*, 3> micParams {{ "micClose", "micMain", "micRoom" }};
    constexpr std::array<const char*, 3> micNames  {{ "CLOSE", "MAIN", "ROOM" }};
    constexpr std::array<const char*, 3> micTips   {{
        "Close mics: right over the hammers. Dry, direct and narrow.",
        "Main mics: the piano as a whole. The body of the sound.",
        "Room mics: the hall around the piano. Wide and reverberant." }};

    constexpr std::array<const char*, 5> faderParams {{ "reverb", "tone", "dynamics", "pedalNoise", "keyNoise" }};
    constexpr std::array<const char*, 5> faderNames  {{ "REVERB", "TONE", "DYNAMICS", "PEDAL NOISE", "KEY NOISE" }};
    constexpr std::array<const char*, 5> faderTips   {{
        "Reverb: how much room is around the piano.",
        "Tone: from warm to bright.",
        "Dynamics: how much louder a hard key strike is than a soft one.",
        "Pedal noise: the level of the sustain pedal's mechanism.",
        "Key noise: the level of the keys' release noise." }};

    juce::String percent (double value)
    {
        return juce::String (juce::roundToInt (value * 100.0)) + "%";
    }

    /** A signal LED's brightness for how strongly its signal is working
        (Zanders LEDStrip): 0 when off, else 0.2 + 1.6 x intensity, capped at 1. */
    float ledLevel (bool on, float intensity)
    {
        return on ? juce::jmin (1.0f, 0.2f + 1.6f * juce::jlimit (0.0f, 1.0f, intensity)) : 0.0f;
    }

    /** A meter segment's colour by where it is on the scale: green, then amber,
        then red; dim when unlit, so the scale always shows. */
    juce::Colour meterColour (float u, bool on, const Zanders::Theme& t)
    {
        if (u < 0.6f)  return on ? t.meterLow : t.meterLowOff;
        if (u < 0.85f) return on ? t.meterMid : t.meterMidOff;
        return on ? t.meterHigh : t.meterHighOff;
    }

    /** A label row: the name engraved on the left (legend-section), its value
        on the right (readout). */
    void drawLabelRow (juce::Graphics& g, juce::Rectangle<float> row, const juce::String& name,
                       const juce::String& value, const Zanders::Theme& t, float s)
    {
        g.setFont (Fonts::legend (11.0f * s, true, 0.16f));
        Draw::engravedText (g, name, row, juce::Justification::centredLeft, t.ink, t, s);
        if (value.isNotEmpty())
        {
            g.setFont (Fonts::readout (10.0f * s));
            Draw::engravedText (g, value, row, juce::Justification::centredRight, t.inkMuted, t, s);
        }
    }

    /** A horizontal LED meter: one row of segments in a meter window. `lit`
        says whether the segment centred at u (0 to 1 along the row) is on,
        `colour` gives its colour. */
    template <typename Lit, typename Colour>
    void drawLedRow (juce::Graphics& g, juce::Rectangle<float> window, const Zanders::Theme& t, float s,
                     Lit&& lit, Colour&& colour)
    {
        Draw::recess (g, window, 3.0f * s, t.meterWindow, t, s, { true, false });

        const auto  inner = window.reduced (4.0f * s, 3.0f * s);
        const float seg   = 4.0f * s;
        const float gap   = 2.0f * s;
        int count = (int) ((inner.getWidth() + gap) / (seg + gap));
        if (count % 2 == 0)
            --count;   // an odd count, so one segment sits on the centre
        if (count < 1)
            return;
        const float left = inner.getCentreX() - ((float) count * (seg + gap) - gap) * 0.5f;

        for (int i = 0; i < count; ++i)
        {
            const float u  = ((float) i + 0.5f) / (float) count;
            const bool  on = lit (u);
            const auto  c  = colour (u, on);
            const auto  r  = juce::Rectangle<float> (left + (float) i * (seg + gap), inner.getY(), seg, inner.getHeight());
            if (on)
            {
                g.setColour (c.withAlpha (0.22f));
                g.fillRect (r.expanded (1.0f * s));
            }
            g.setColour (c);
            g.fillRect (r);
        }
    }

    /** Where a frequency sits along the spectrum meter, 0 to 1 (its columns are log-spaced). */
    float spectrumPosition (double hz)
    {
        return (float) (std::log (hz / PianoEngine::kSpectrumLoHz)
                        / std::log (PianoEngine::kSpectrumHiHz / PianoEngine::kSpectrumLoHz));
    }
}

// ===========================================================================
// Push key
// ===========================================================================
void LampKey::paintButton (juce::Graphics& g, bool shouldDrawHighlighted, bool shouldDrawDown)
{
    const auto& t = Zanders::theme();
    const auto  b = getLocalBounds().toFloat();
    const float s = b.getHeight() / 20.0f;   // an 18 px key plus room for its shadow
    const auto  key = juce::Rectangle<float> (b.getX() + 0.5f * s, b.getY() + 0.5f * s, b.getWidth() - s, 18.0f * s);

    Draw::key (g, key, shouldDrawDown, t, s);
    if (shouldDrawHighlighted && ! shouldDrawDown)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRoundedRectangle (key, 3.0f * s);
    }

    // The lamp, then the legend (legend-key), centred together on the key.
    const auto  font  = Fonts::legend (11.0f * s, false, 0.14f);
    const auto  text  = getButtonText();
    const float tw    = Fonts::width (font, text);
    const float lampW = 8.0f * s;
    const float gap   = 6.0f * s;
    const float left  = key.getCentreX() - (lampW + gap + tw) * 0.5f;

    Draw::keyLamp (g, { left, key.getCentreY() - 1.5f * s, lampW, 3.0f * s }, isLit(), t, s);

    g.setFont (font);
    g.setColour (isEnabled() ? t.keyLegend : t.keyLegend.withMultipliedAlpha (0.45f));
    g.drawText (text, juce::Rectangle<float> (left + lampW + gap, key.getY(), tw + 2.0f * s, key.getHeight()),
                juce::Justification::centredLeft, false);
}

// ===========================================================================
// Keybed
// ===========================================================================
int PianoKeyboard::whitePitch (int whiteIndex)
{
    static constexpr std::array<int, 7> semis {{ 0, 2, 4, 5, 7, 9, 11 }};
    return kFirstNote + 12 * (whiteIndex / 7) + semis[(size_t) (whiteIndex % 7)];
}

bool PianoKeyboard::hasSharp (int whiteIndex)
{
    const int inOctave = whiteIndex % 7;
    return inOctave != 2 && inOctave != 6;   // no black key after E or B
}

juce::Rectangle<float> PianoKeyboard::lampRow() const
{
    return getLocalBounds().toFloat().withHeight (8.0f * unit());
}

juce::Rectangle<float> PianoKeyboard::keybed() const
{
    const float s = unit();
    return getLocalBounds().toFloat().withTrimmedTop (14.0f * s).withTrimmedBottom (juce::jmax (1.0f, s));
}

juce::Rectangle<float> PianoKeyboard::keysArea() const
{
    return keybed().reduced (2.0f * unit());
}

float PianoKeyboard::lampX (int note) const
{
    // A white key's lamp is over its middle, a black key's over the joint it sits on.
    static constexpr std::array<int, 12>  whiteBelow {{ 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 }};
    static constexpr std::array<bool, 12> isSharp    {{ false, true, false, true, false, false, true, false, true, false, true, false }};
    const auto  area   = keysArea();
    const float ww     = area.getWidth() / (float) kNumWhite;
    const int   octave = note / 12;
    const auto  inOct  = (size_t) (note % 12);
    const float white  = (float) (octave * 7 + whiteBelow[inOct]);
    return area.getX() + (isSharp[inOct] ? white + 1.0f : white + 0.5f) * ww;
}

int PianoKeyboard::noteAt (juce::Point<float> pos) const
{
    const auto area = keysArea();
    if (! area.contains (pos))
        return -1;

    const float ww = area.getWidth() / (float) kNumWhite;
    const float bw = ww * 0.6f;
    const float bh = area.getHeight() * 0.62f;
    const float x  = pos.x - area.getX();

    if (pos.y - area.getY() < bh)
        for (int i = 0; i < kNumWhite - 1; ++i)
            if (hasSharp (i) && std::abs (x - (float) (i + 1) * ww) < bw * 0.5f)
                return whitePitch (i) + 1;

    return whitePitch (juce::jlimit (0, kNumWhite - 1, (int) (x / ww)));
}

void PianoKeyboard::playNote (int note)
{
    currentNote = note;
    if (note >= 0)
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
    refresh();
}

void PianoKeyboard::mouseDrag (const juce::MouseEvent& e)
{
    if (const int note = noteAt (e.position); note != currentNote)
    {
        stopNote();
        playNote (note);
        refresh();
    }
}

void PianoKeyboard::mouseUp (const juce::MouseEvent&)
{
    stopNote();
    refresh();
}

void PianoKeyboard::mouseExit (const juce::MouseEvent&)
{
    stopNote();
    refresh();
}

void PianoKeyboard::refresh()
{
    bool changed = false;
    for (int i = 0; i < kNumNotes; ++i)
    {
        const int  note = kFirstNote + i;
        const bool down = note == currentNote || processor.keyboardState.isNoteOnForChannels (0xffff, note);
        const float sounding = processor.getNoteLevel (note);
        // A piano note falls away fast, so its lamp gets more gain than a strip LED does.
        const float lamp = juce::jmax (sounding > 0.02f ? juce::jmin (1.0f, 0.3f + 2.4f * sounding) : 0.0f,
                                       note == currentNote ? 1.0f : 0.0f);
        const auto  level = (juce::uint8) juce::roundToInt (lamp * 255.0f);

        changed = changed || down != keyDown[(size_t) i] || level != lampLevel[(size_t) i];
        keyDown[(size_t) i]   = down;
        lampLevel[(size_t) i] = level;
    }
    if (changed)
        repaint();
}

void PianoKeyboard::paint (juce::Graphics& g)
{
    const auto& t = Zanders::theme();
    const float s = unit();

    // One lamp per key: lit by how loudly its note is sounding.
    const auto lamps = lampRow();
    for (int i = 0; i < kNumNotes; ++i)
        Draw::led (g, { lampX (i), lamps.getCentreY() }, 6.0f * s, t.ledAmber,
                   (float) lampLevel[(size_t) i] / 255.0f, t, s);

    // The keybed: a window cut into the plate, the keys inside it.
    const auto bed = keybed();
    Draw::recess (g, bed, 2.0f * s, t.window, t, s);

    const auto  area = keysArea();
    const float ww   = area.getWidth() / (float) kNumWhite;
    const float gap  = juce::jmax (1.0f, s);
    const auto  ivory = t.keyLegend;

    for (int i = 0; i < kNumWhite; ++i)
    {
        const bool down = keyDown[(size_t) (whitePitch (i) - kFirstNote)];
        const auto key  = juce::Rectangle<float> (area.getX() + (float) i * ww, area.getY(), ww - gap, area.getHeight());

        // The top of the key, then its front edge: shorter when the key is down.
        const float lip = (down ? 3.0f : 7.0f) * s / key.getHeight();
        juce::ColourGradient face = juce::ColourGradient::vertical (ivory.darker (down ? 0.22f : 0.0f), key.getY(),
                                                                    ivory.darker (down ? 0.5f : 0.35f), key.getBottom());
        face.addColour (1.0 - (double) lip - 0.002, ivory.darker (down ? 0.3f : 0.1f));
        face.addColour (1.0 - (double) lip, ivory.darker (down ? 0.5f : 0.35f));
        g.setGradientFill (face);
        g.fillRoundedRectangle (key, 2.0f * s);
    }

    const float bw = ww * 0.6f;
    const float bh = area.getHeight() * 0.62f;
    for (int i = 0; i < kNumWhite - 1; ++i)
    {
        if (! hasSharp (i))
            continue;

        const bool down = keyDown[(size_t) (whitePitch (i) + 1 - kFirstNote)];
        const auto key  = juce::Rectangle<float> (area.getX() + (float) (i + 1) * ww - bw * 0.5f, area.getY(), bw, bh);

        g.setColour (juce::Colours::black.withAlpha (down ? 0.2f : 0.35f));
        g.fillRoundedRectangle (key.translated (0.0f, (down ? 1.0f : 2.5f) * s).expanded (0.5f * s, 0.0f), 2.0f * s);

        g.setGradientFill (juce::ColourGradient::vertical (down ? t.keyBottom : t.keyTop, key.getY(),
                                                           down ? t.keyTop : t.keyBottom, key.getBottom()));
        g.fillRoundedRectangle (key, 2.0f * s);
        if (! down)
        {
            g.setColour (juce::Colours::white.withAlpha (t.keyShine));
            g.fillRect (key.reduced (2.0f * s, 0.0f).withY (key.getBottom() - 6.0f * s).withHeight (juce::jmax (1.0f, s)));
        }
        g.setColour (t.keyEdge);
        g.drawRoundedRectangle (key.reduced (0.5f * gap), 2.0f * s, gap);
    }

    // The window's edge shades the tops of the keys.
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (0.55f), area.getY(),
                                                       juce::Colours::transparentBlack, area.getY() + 5.0f * s));
    g.fillRect (area.withHeight (5.0f * s));
}

// ===========================================================================
// Editor
// ===========================================================================
ZandersPianoAudioProcessorEditor::ZandersPianoAudioProcessorEditor (ZandersPianoAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), processorRef (p)
{
    // Another Zanders plug-in may have changed the theme since this one last looked.
    Zanders::ThemeManager::get().reloadSavedMode();
    Zanders::ThemeManager::get().addListener (this);
    setLookAndFeel (&lnf);

    toneParam = processorRef.apvts.getRawParameterValue ("tone");

    addAndMakeVisible (themeSwitch);
    addAndMakeVisible (presetWindow);

    Zanders::LookAndFeel::setLamp (sourceKey, Zanders::LookAndFeel::Lamp::status);
    sourceKey.onClick = [this] { showSourceMenu(); };
    addAndMakeVisible (sourceKey);
    refreshSourceKey();

    for (size_t i = 0; i < micKnobs.size(); ++i)
    {
        auto& knob = micKnobs[i];
        knob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        knob.setMouseDragSensitivity (220);
        knob.setTooltip (micTips[i]);
        knob.onValueChange = [this]
        {
            repaintArea (layout.strip);
            repaintArea (layout.stereoLabel.getUnion (layout.stereo));
        };
        addAndMakeVisible (knob);
        micAttachments[i] = std::make_unique<APVTS::SliderAttachment> (processorRef.apvts, micParams[i], knob);
    }

    for (size_t i = 0; i < faders.size(); ++i)
    {
        auto& fader = faders[i];
        fader.setSliderStyle (juce::Slider::LinearHorizontal);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setTooltip (faderTips[i]);
        fader.onValueChange = [this, i] { repaintArea (layout.faderLabel[i]); };
        addAndMakeVisible (fader);
        faderAttachments[i] = std::make_unique<APVTS::SliderAttachment> (processorRef.apvts, faderParams[i], fader);
    }

    sustainKey.setTooltip ("Sustain pedal: notes ring on after their keys are released. Also follows a MIDI pedal (CC 64).");
    monoKey.setTooltip ("Mono: sums the output to one channel.");
    audienceKey.setTooltip ("Audience view: hear the piano from in front of it, left and right swapped. Off is the player's seat.");
    for (auto* key : { &sustainKey, &monoKey, &audienceKey })
        addAndMakeVisible (*key);
    sustainAttachment  = std::make_unique<APVTS::ButtonAttachment> (processorRef.apvts, "sustain", sustainKey);
    monoAttachment     = std::make_unique<APVTS::ButtonAttachment> (processorRef.apvts, "mono", monoKey);
    // Perspective is a two-way choice: the key down is its second option, Audience.
    audienceAttachment = std::make_unique<APVTS::ButtonAttachment> (processorRef.apvts, "perspective", audienceKey);

    addAndMakeVisible (keyboard);

    setResizable (true, false);   // the host's window resizes it: a corner grip would sit on a screw
    setResizeLimits ((int) designWidth, (int) designHeight,
                     (int) (designWidth * 2.0f), (int) (designHeight * 2.0f));
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) designWidth / (double) designHeight);

    setSize ((int) designWidth, (int) designHeight);
    startTimerHz (30);
}

ZandersPianoAudioProcessorEditor::~ZandersPianoAudioProcessorEditor()
{
    stopTimer();
    if (auto* manager = Zanders::ThemeManager::getInstanceWithoutCreating())
        manager->removeListener (this);
    setLookAndFeel (nullptr);
}

void ZandersPianoAudioProcessorEditor::themeChanged()
{
    sendLookAndFeelChange();
    repaint();
}

void ZandersPianoAudioProcessorEditor::repaintArea (juce::Rectangle<float> area)
{
    repaint (area.expanded (4.0f * layout.s).getSmallestIntegerContainer());
}

void ZandersPianoAudioProcessorEditor::timerCallback()
{
    presetWindow.refresh();   // a preset may have come in from the host or another editor
    sustainKey.setHeld (processorRef.isSustainActive());
    // By its revision as well as the loading flag: a library another instance
    // already holds loads in less time than one timer tick.
    if (processorRef.isLoadingSamples() != shownLoading
          || processorRef.getSampleSourceRevision() != shownSourceRevision)
        refreshSourceKey();
    keyboard.refresh();

    const auto& L = layout;

    std::array<float, PianoEngine::kNumBins> bins {};
    processorRef.copySpectrum (bins.data(), PianoEngine::kNumBins);
    if (bins != spectrumBins)
    {
        spectrumBins = bins;
        repaintArea (L.voicing);
    }

    const float tone = toneParam->load();
    if (const int voice = tone < 0.34f ? 0 : (tone > 0.66f ? 2 : 1); voice != shownVoice)
    {
        shownVoice = voice;
        repaintArea (L.voicingLabel);
    }

    const float db = std::round (juce::jmax (-60.0f, processorRef.getOutputLevelDb()) * 10.0f) / 10.0f;
    if (! juce::approximatelyEqual (db, shownOutputDb))
    {
        shownOutputDb = db;
        repaintArea (L.outputLabel.getUnion (L.output));
    }

    if (const bool mono = monoKey.getToggleState(), audience = audienceKey.getToggleState();
        mono != shownMono || audience != shownAudience)
    {
        shownMono     = mono;
        shownAudience = audience;
        repaintArea (L.stereoLabel.getUnion (L.stereoAxis));
    }
}

// --- Layout ----------------------------------------------------------------
ZandersPianoAudioProcessorEditor::Layout
ZandersPianoAudioProcessorEditor::computeLayout (float widthPx) const
{
    Layout L;
    const float s = widthPx / designWidth;
    L.s = s;
    auto S = [s] (float v) { return v * s; };

    const float x0 = S (26.0f);              // space-26 padding on every side
    const float cw = widthPx - 2.0f * x0;    // 748 at 1x
    float y = S (26.0f);
    L.content = { x0, y, cw, S (designHeight) - 2.0f * S (26.0f) };

    // Header (20): wordmark, the preset window filling the gap (18 tall), the
    // theme switch, then the sound-source key, space-8 apart.
    L.header      = { x0, y, cw, S (20.0f) };
    L.sourceKey   = { x0 + cw - S (78.0f), y, S (78.0f), S (20.0f) };
    L.themeSwitch = { L.sourceKey.getX() - S (8.0f) - S (41.0f), y + S (2.0f), S (41.0f), S (16.0f) };
    {
        const float wordmarkW = Fonts::width (Fonts::legend (S (17.0f), true, 0.04f), "ZANDERS Piano");
        const float left      = x0 + wordmarkW + S (10.0f);
        L.presetWindow = { left, y + S (1.0f), L.themeSwitch.getX() - S (8.0f) - left, S (18.0f) };
    }
    y += S (20.0f) + S (14.0f);

    // Two columns, space-22 apart: the mics on the left, the meters on the right.
    const float leftW  = S (366.0f);
    const float rightX = x0 + leftW + S (22.0f);
    const float rightW = cw - leftW - S (22.0f);
    const float top    = y;

    // Left: MIC BLEND, three knobs (112), space-16, the LED strip that names
    // them (40), space-8, three push keys (18, plus room for their shadow).
    L.micLabel = { x0, y, leftW, S (14.0f) };
    y += S (14.0f) + S (6.0f);
    const float cellW = leftW / (float) kNumMics;
    for (size_t i = 0; i < L.micKnob.size(); ++i)
        L.micKnob[i] = juce::Rectangle<float> (S (112.0f), S (112.0f))
                           .withCentre ({ x0 + cellW * ((float) i + 0.5f), y + S (56.0f) });
    y += S (112.0f) + S (16.0f);
    L.strip = { x0, y, leftW, S (40.0f) };
    y += S (40.0f) + S (8.0f);
    const float keyW = (leftW - 2.0f * S (8.0f)) / 3.0f;
    for (size_t i = 0; i < L.key.size(); ++i)
        L.key[i] = { x0 + (float) i * (keyW + S (8.0f)), y, keyW, S (20.0f) };
    y += S (18.0f);

    // Right: the spectrum, the stereo image and the output level, each a
    // label row over its LED meter.
    {
        float ry = top;
        L.voicingLabel = { rightX, ry, rightW, S (14.0f) };
        ry += S (14.0f) + S (6.0f);
        L.voicing     = { rightX, ry, rightW, S (76.0f) };
        L.voicingAxis = { rightX, L.voicing.getBottom() + S (4.0f), rightW, S (12.0f) };
        ry = L.voicingAxis.getBottom() + S (12.0f);

        L.stereoLabel = { rightX, ry, rightW, S (14.0f) };
        ry += S (14.0f) + S (6.0f);
        L.stereo     = { rightX, ry, rightW, S (12.0f) };
        L.stereoAxis = { rightX, L.stereo.getBottom() + S (3.0f), rightW, S (10.0f) };
        ry = L.stereoAxis.getBottom() + S (11.0f);

        L.outputLabel = { rightX, ry, rightW, S (14.0f) };
        ry += S (14.0f) + S (6.0f);
        L.output = { rightX, ry, rightW, S (12.0f) };
    }

    // space-20, an engraved divider, then five faders side by side, space-22 apart.
    y += S (20.0f);
    L.dividerY = y;
    y += S (2.0f) + S (16.0f);
    const float colW = (cw - (float) (kNumFaders - 1) * S (22.0f)) / (float) kNumFaders;
    for (size_t i = 0; i < L.faderLabel.size(); ++i)
    {
        const float x = x0 + (float) i * (colW + S (22.0f));
        L.faderLabel[i] = { x, y, colW, S (14.0f) };
        L.faderTrack[i] = { x, y + S (20.0f), colW, S (20.0f) };
    }
    y += S (40.0f) + S (20.0f);

    // The key lamps and the keybed (92).
    L.keyboard = { x0, y, cw, S (92.0f) };

    return L;
}

void ZandersPianoAudioProcessorEditor::resized()
{
    layout = computeLayout ((float) getWidth());
    lnf.setUiScale (layout.s);

    themeSwitch.setBounds  (layout.themeSwitch.toNearestInt());
    presetWindow.setBounds (layout.presetWindow.toNearestInt());
    sourceKey.setBounds    (layout.sourceKey.toNearestInt());

    for (size_t i = 0; i < micKnobs.size(); ++i)
        micKnobs[i].setBounds (layout.micKnob[i].toNearestInt());
    for (size_t i = 0; i < faders.size(); ++i)
        faders[i].setBounds (layout.faderTrack[i].toNearestInt());

    sustainKey.setBounds  (layout.key[0].toNearestInt());
    monoKey.setBounds     (layout.key[1].toNearestInt());
    audienceKey.setBounds (layout.key[2].toNearestInt());
    keyboard.setBounds    (layout.keyboard.toNearestInt());
}

// --- Paint -----------------------------------------------------------------
void ZandersPianoAudioProcessorEditor::drawHeader (juce::Graphics& g, const Zanders::Theme& t) const
{
    // Wordmark: ZANDERS in ink-strong, then the plug-in's name in brand-red.
    const auto& L = layout;
    const auto font = Fonts::legend (17.0f * L.s, true, 0.04f);
    g.setFont (font);
    const juce::String house = "ZANDERS ";
    Draw::engravedText (g, house, L.header, juce::Justification::centredLeft, t.inkStrong, t, L.s);
    Draw::engravedText (g, "Piano", L.header.withTrimmedLeft (Fonts::width (font, house)),
                        juce::Justification::centredLeft, t.brandRed, t, L.s);
}

void ZandersPianoAudioProcessorEditor::drawMicStrip (juce::Graphics& g, const Zanders::Theme& t) const
{
    // One cell under each knob: its signal LED (one colour per mic, kept
    // everywhere), its name and its level.
    const auto& L = layout;
    const float s = L.s;
    const auto& r = L.strip;

    Draw::engravedLineH (g, r.getX(), r.getRight(), r.getY(), t, s);
    Draw::engravedLineH (g, r.getX(), r.getRight(), r.getBottom() - 2.0f * Draw::hairline (s), t, s);

    const std::array<juce::Colour, kNumMics> colours {{ t.ledGreen, t.ledBlue, t.ledRed }};
    const float cellW = r.getWidth() / (float) kNumMics;

    for (size_t i = 0; i < micKnobs.size(); ++i)
    {
        const auto level = (float) micKnobs[i].getValue();
        const auto cell  = juce::Rectangle<float> (r.getX() + cellW * (float) i, r.getY(), cellW, r.getHeight());
        if (i > 0)
            Draw::engravedLineV (g, cell.getX(), r.getY() + 2.0f * s, r.getBottom() - 2.0f * s, t, s);

        // The LED, its name and its value, centred together under the knob.
        const auto  nameFont = Fonts::legend (12.0f * s, true, 0.08f);
        const float textW    = juce::jmax (Fonts::width (nameFont, micNames[i]), 26.0f * s);
        const float groupW   = 10.0f * s + 8.0f * s + textW;
        const float ledX     = cell.getCentreX() - groupW * 0.5f + 5.0f * s;
        Draw::led (g, { ledX, cell.getCentreY() }, 10.0f * s, colours[i], ledLevel (level > 0.005f, level), t, s);

        const float textX = ledX + 5.0f * s + 8.0f * s;
        const auto  text  = juce::Rectangle<float> (textX, cell.getCentreY() - 12.5f * s, textW + 4.0f * s, 25.0f * s);
        g.setFont (nameFont);
        Draw::engravedText (g, micNames[i], text.withHeight (12.0f * s), juce::Justification::centredLeft, t.ink, t, s);
        g.setFont (Fonts::readout (9.0f * s));
        Draw::engravedText (g, percent (level), text.withTrimmedTop (13.0f * s), juce::Justification::centredLeft, t.inkMuted, t, s);
    }
}

void ZandersPianoAudioProcessorEditor::drawVoicing (juce::Graphics& g, const Zanders::Theme& t) const
{
    // The output's spectrum, 30 Hz to 12 kHz: a column of LED segments per
    // band, lit from the bottom up to its level.
    const auto& L = layout;
    const float s = L.s;

    static constexpr std::array<const char*, 3> voices {{ "WARM", "NEUTRAL", "BRIGHT" }};
    drawLabelRow (g, L.voicingLabel, "VOICING", voices[(size_t) juce::jlimit (0, 2, shownVoice)], t, s);

    Draw::recess (g, L.voicing, 4.0f * s, t.meterWindow, t, s, { true, false });

    const auto inner = L.voicing.withTrimmedLeft (8.0f * s).withTrimmedRight (8.0f * s)
                                .withTrimmedTop (7.0f * s).withTrimmedBottom (6.0f * s);
    constexpr int N = PianoEngine::kNumBins;
    const float gap   = 2.0f * s;
    const float colW  = (inner.getWidth() - gap * (float) (N - 1)) / (float) N;
    const float seg   = 3.0f * s;
    const float step  = 5.0f * s;
    const int   count = juce::jmax (1, (int) ((inner.getHeight() + gap) / step));

    for (int i = 0; i < N; ++i)
    {
        const float x   = inner.getX() + (float) i * (colW + gap);
        const int   lit = juce::roundToInt (juce::jlimit (0.0f, 1.0f, spectrumBins[(size_t) i]) * (float) count);

        for (int k = 0; k < count; ++k)
        {
            const bool on = k < lit;
            const auto c  = meterColour (((float) k + 0.5f) / (float) count, on, t);
            const auto r  = juce::Rectangle<float> (x, inner.getBottom() - (float) k * step - seg, colW, seg);
            if (on)
            {
                g.setColour (c.withAlpha (0.22f));
                g.fillRect (r.expanded (1.0f * s));
            }
            g.setColour (c);
            g.fillRect (r);
        }
    }

    // The frequency axis: the ends flush with the meter, the rest where they fall.
    struct Tick { double hz; const char* text; };
    static constexpr std::array<Tick, 6> ticks {{ { PianoEngine::kSpectrumLoHz, "30" }, { 100.0, "100" }, { 300.0, "300" },
                                                 { 1000.0, "1k" }, { 3000.0, "3k" }, { PianoEngine::kSpectrumHiHz, "12k" } }};
    g.setFont (Fonts::readout (9.0f * s));
    for (size_t i = 0; i < ticks.size(); ++i)
    {
        const float cx = inner.getX() + inner.getWidth() * spectrumPosition (ticks[i].hz);
        auto area = juce::Rectangle<float> (cx - 15.0f * s, L.voicingAxis.getY(), 30.0f * s, L.voicingAxis.getHeight());
        auto just = juce::Justification (juce::Justification::centred);
        if (i == 0)
        {
            area = area.withX (L.voicingAxis.getX());
            just = juce::Justification::centredLeft;
        }
        else if (i == ticks.size() - 1)
        {
            area = area.withRightX (L.voicingAxis.getRight());
            just = juce::Justification::centredRight;
        }
        Draw::engravedText (g, ticks[i].text, area, just, t.inkMuted, t, s);
    }
}

void ZandersPianoAudioProcessorEditor::drawStereoImage (juce::Graphics& g, const Zanders::Theme& t) const
{
    // How wide the mic blend is: segments lit outward from the centre. In
    // mono only the centre segment is lit.
    const auto& L = layout;
    const float s = L.s;
    const float width = PianoEngine::stereoWidth ((float) micKnobs[0].getValue(), (float) micKnobs[1].getValue(),
                                                  (float) micKnobs[2].getValue());

    drawLabelRow (g, L.stereoLabel, "STEREO IMAGE", shownMono ? juce::String ("MONO") : percent (width), t, s);

    const float half = shownMono ? 0.005f : (8.0f + width * 38.0f) / 100.0f;
    drawLedRow (g, L.stereo, t, s,
                [half] (float u) { return std::abs (u - 0.5f) <= half; },
                [&t] (float, bool on) { return on ? t.meterLow : t.meterLowOff; });

    // Left and right, swapped when the piano is heard from the audience.
    g.setFont (Fonts::readout (9.0f * s));
    Draw::engravedText (g, shownAudience ? "R" : "L", L.stereoAxis, juce::Justification::centredLeft, t.inkMuted, t, s);
    Draw::engravedText (g, shownAudience ? "L" : "R", L.stereoAxis, juce::Justification::centredRight, t.inkMuted, t, s);
}

void ZandersPianoAudioProcessorEditor::drawOutput (juce::Graphics& g, const Zanders::Theme& t) const
{
    // The output level, -42 dB to 0 dB: green, then amber, then red.
    const auto& L = layout;
    const float level = juce::jlimit (0.0f, 1.0f, (shownOutputDb + 42.0f) / 42.0f);

    drawLabelRow (g, L.outputLabel, "OUTPUT", juce::String (shownOutputDb, 1) + " dB", t, L.s);
    drawLedRow (g, L.output, t, L.s,
                [level] (float u) { return u <= level; },
                [&t] (float u, bool on) { return meterColour (u, on, t); });
}

void ZandersPianoAudioProcessorEditor::drawFaderLabels (juce::Graphics& g, const Zanders::Theme& t) const
{
    for (size_t i = 0; i < faders.size(); ++i)
        drawLabelRow (g, layout.faderLabel[i], faderNames[i], percent (faders[i].getValue()), t, layout.s);
}

void ZandersPianoAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto& t = Zanders::theme();
    const auto& L = layout;

    // The plate's rounded corners show its edge colour, not the host behind.
    g.fillAll (t.plateEdge);
    plate.draw (g, getLocalBounds(), t, L.s);

    drawHeader (g, t);
    drawLabelRow (g, L.micLabel, "MIC BLEND", {}, t, L.s);
    drawMicStrip (g, t);
    drawVoicing (g, t);
    drawStereoImage (g, t);
    drawOutput (g, t);
    Draw::engravedLineH (g, L.content.getX(), L.content.getRight(), L.dividerY, t, L.s);
    drawFaderLabels (g, t);
}

// --- Sound source ------------------------------------------------------------
void ZandersPianoAudioProcessorEditor::refreshSourceKey()
{
    // The revision first: a change that lands while this runs is then seen as
    // new on the next tick, instead of being missed.
    shownSourceRevision = processorRef.getSampleSourceRevision();
    shownLoading        = processorRef.isLoadingSamples();

    const auto name = processorRef.getSampleSourceName();
    const bool sourceIsSynth = name == "Synthesized";
    sourceKey.setTooltip (sourceIsSynth
                              ? juce::String ("Sound source: the built-in synthesized piano. Click to load a folder of piano samples.")
                              : "Sound source: " + name + " (" + processorRef.getSampleSourceDetail() + "). Click to change it.");

    juce::String legend = sourceIsSynth ? "SYNTH" : "SAMPLED";
    if (shownLoading)
        legend = "LOADING";
    if (legend != sourceKey.getButtonText())
        sourceKey.setButtonText (legend);
}

void ZandersPianoAudioProcessorEditor::showSourceMenu()
{
    juce::PopupMenu m;
    const bool synth = processorRef.getSampleSourceName() == "Synthesized";
    const bool busy  = processorRef.isLoadingSamples();

    if (busy)
        m.addItem (99, juce::String::fromUTF8 ("Loading samples\xe2\x80\xa6"), false, false);

    m.addItem (1, "Synthesized (built-in)", ! busy, synth);
    m.addItem (2, juce::String::fromUTF8 ("Load sample folder\xe2\x80\xa6"), ! busy);

    m.addSeparator();
    if (const auto* sc = processorRef.apvts.getParameter ("studioChain"))
        m.addItem (20, "Studio chain (EQ + compressor)", true, sc->getValue() >= 0.5f);

    if (! synth)
    {
        m.addSeparator();
        m.addItem (3, processorRef.getSampleSourceName() + juce::String::fromUTF8 (" \xe2\x80\x94 ")
                          + processorRef.getSampleSourceDetail(),
                   false, false);

        // Velocity layers traded against memory: a full multi-layer grand piano
        // is about a gigabyte of RAM, which not every session can spare.
        const auto budget = processorRef.getLayerBudget();
        juce::PopupMenu layers;
        layers.addItem (10, juce::String::fromUTF8 ("All layers \xe2\x80\x94 best expression"), ! busy, budget == SampleLibrary::LayerBudget::Full);
        layers.addItem (11, juce::String::fromUTF8 ("8 layers \xe2\x80\x94 half the memory"),   ! busy, budget == SampleLibrary::LayerBudget::Half);
        layers.addItem (12, juce::String::fromUTF8 ("4 layers \xe2\x80\x94 lightest"),          ! busy, budget == SampleLibrary::LayerBudget::Light);
        m.addSubMenu ("Velocity layers", layers, ! busy);
    }

    // JUCE draws a pop-up menu in the app's default look unless told whose to use.
    m.setLookAndFeel (&lnf);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sourceKey),
                     [safe = juce::Component::SafePointer<ZandersPianoAudioProcessorEditor> (this)] (int result)
                     {
                         if (safe == nullptr)
                             return;
                         auto& processor = safe->processorRef;
                         switch (result)
                         {
                             case 1:  processor.useSynth(); safe->refreshSourceKey(); break;
                             case 2:  safe->chooseSampleFolder(); break;
                             case 10: processor.setLayerBudget (SampleLibrary::LayerBudget::Full); break;
                             case 11: processor.setLayerBudget (SampleLibrary::LayerBudget::Half); break;
                             case 12: processor.setLayerBudget (SampleLibrary::LayerBudget::Light); break;
                             case 20:
                                 if (auto* sc = processor.apvts.getParameter ("studioChain"))
                                     sc->setValueNotifyingHost (sc->getValue() >= 0.5f ? 0.0f : 1.0f);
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
