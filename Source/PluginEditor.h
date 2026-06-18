#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PianoLookAndFeel.h"

// ===========================================================================
// Custom widgets (native paint(), reusing the tape-stop idioms).
// ===========================================================================

/** Full-width SUSTAIN button: idle "SUSTAIN" / engaged "PEDAL DOWN". A real
    toggle (ButtonAttachment -> `sustain`); can also show "engaged" when the
    pedal is driven by MIDI CC64 via setPedalActive(). */
class SustainButton : public juce::Button
{
public:
    explicit SustainButton (PianoFonts& f) : juce::Button ("Sustain"), fonts (f)
    {
        setClickingTogglesState (true);
    }

    void setPedalActive (bool b) { if (b != pedalActive) { pedalActive = b; repaint(); } }
    bool isEngaged() const { return getToggleState() || pedalActive; }

    void paintButton (juce::Graphics&, bool, bool shouldDrawDown) override;

private:
    PianoFonts& fonts;
    bool pedalActive = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SustainButton)
};

/** 15x15 check box + "MONO" label. Toggle (ButtonAttachment -> `mono`). */
class MonoCheckbox : public juce::Button
{
public:
    explicit MonoCheckbox (PianoFonts& f) : juce::Button ("Mono"), fonts (f)
    {
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics&, bool, bool) override;

private:
    PianoFonts& fonts;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonoCheckbox)
};

/** "VIEW PLAYER/AUDIENCE" pill. Display state is set by the editor from the
    perspective parameter; clicking flips it (handled by the editor's onClick). */
class ViewPill : public juce::Button
{
public:
    explicit ViewPill (PianoFonts& f) : juce::Button ("View"), fonts (f) {}

    void setAudience (bool b) { if (b != audience) { audience = b; repaint(); } }
    bool isAudience() const { return audience; }

    void paintButton (juce::Graphics&, bool, bool) override;

private:
    PianoFonts& fonts;
    bool audience = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ViewPill)
};

/** A preset chip. Active/inactive styling; click handled by the editor. */
class PresetChip : public juce::Button
{
public:
    PresetChip (PianoFonts& f, juce::String labelText)
        : juce::Button (labelText), fonts (f), text (std::move (labelText)) {}

    void setActiveState (bool b) { if (b != active) { active = b; repaint(); } }
    const juce::String& getText() const { return text; }

    void paintButton (juce::Graphics&, bool, bool) override;

private:
    PianoFonts& fonts;
    juce::String text;
    bool active = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetChip)
};

/** A mic knob: a 270 deg arc gauge driven by a hidden Slider (so a
    SliderAttachment keeps it bound to micClose/Main/Room). Vertical drag sets
    the level; greys out when MONO is on. */
class MicKnob : public juce::Component
{
public:
    MicKnob (PianoFonts& f, juce::Colour accentColour, juce::String labelText);

    juce::Slider& getSlider() { return slider; }
    void setMono (bool b) { if (b != mono) { mono = b; repaint(); } }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    PianoFonts& fonts;
    juce::Colour accent;
    juce::String label;
    juce::Slider slider;     // hidden value holder (range 0..1), attached to a param
    bool  mono = false;
    double dragStartValue = 0.0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MicKnob)
};

/** The 3-octave on-screen keyboard (21 white keys + sharps). Mouse plays notes
    through the processor's MidiKeyboardState; keys glow from each note's live
    voice level (a decaying trail), repainted by the editor's timer. */
class PianoKeyboard : public juce::Component
{
public:
    explicit PianoKeyboard (ZandersPianoAudioProcessor& p) : processor (p) {}

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp   (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    static constexpr int kNumWhite = 21;
    static int whitePitch (int whiteIndex);
    int noteAt (juce::Point<float> pos) const;

    void playNote (int note);
    void stopNote();

    ZandersPianoAudioProcessor& processor;
    int currentNote = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoKeyboard)
};

// ===========================================================================
// Editor
// ===========================================================================
class ZandersPianoAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit ZandersPianoAudioProcessorEditor (ZandersPianoAudioProcessor&);
    ~ZandersPianoAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // The design's 1.0 scale (the dark card, incl. its 24/26 padding).
    static constexpr float designWidth  = 900.0f;
    static constexpr float designHeight = 561.0f;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    struct Layout
    {
        float s = 1.0f;
        juce::Rectangle<float> panel, header;
        juce::Rectangle<float> micHeader, viewPill;
        juce::Rectangle<float> micKnob[3];
        juce::Rectangle<float> monoBox;
        juce::Rectangle<float> stereoLabel, stereoTrack, stereoLR;
        juce::Rectangle<float> outputLabel, outputTrack;
        juce::Rectangle<float> sustain;
        juce::Rectangle<float> voicingLabel, voicingBars, gridDivider;
        juce::Rectangle<float> sliderLabel[5], sliderTrack[5];
        juce::Rectangle<float> kbDivider, kbCaption, keyboard;
    };

    Layout computeLayout (float widthPx) const;
    void timerCallback() override;
    void rebuildBackground();

    void drawHeader     (juce::Graphics&, const Layout&);
    void drawStereoMeter (juce::Graphics&, const Layout&);
    void drawOutputMeter (juce::Graphics&, const Layout&);
    void drawVoicing    (juce::Graphics&, const Layout&);
    void drawSliderLabels (juce::Graphics&, const Layout&);

    void positionTextComponents (const Layout&);
    void setupSlider (int index, const char* paramID, juce::Colour from, juce::Colour to);

    void presetClicked (int index);
    void syncFromParams();

    void showSampleMenu();
    void chooseSampleFolder();

    ZandersPianoAudioProcessor& processorRef;

    PianoFonts fonts;
    ZandersPianoLookAndFeel lnf;

    SustainButton sustainButton { fonts };
    MonoCheckbox  monoButton    { fonts };
    ViewPill      viewButton    { fonts };
    PianoKeyboard keyboard       { processorRef };

    // Invisible hit target over the painted "GRAND" pill -> sample-source menu.
    juce::TextButton grandButton;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<float> grandPillBounds;

    juce::OwnedArray<PresetChip> presetChips;
    juce::OwnedArray<MicKnob>    micKnobs;
    std::array<juce::Slider, 5>  sliders;

    std::unique_ptr<APVTS::ButtonAttachment> sustainAttachment, monoAttachment;
    std::array<std::unique_ptr<APVTS::SliderAttachment>, 5> sliderAttachments;
    std::array<std::unique_ptr<APVTS::SliderAttachment>, 3> micAttachments;

    std::atomic<float>* presetParam = nullptr;
    std::atomic<float>* perspParam  = nullptr;
    std::atomic<float>* monoParam   = nullptr;
    std::atomic<float>* toneParam   = nullptr;

    int   shownPreset = -1;
    bool  shownMono = false;
    float spectrumBins[PianoEngine::kNumBins] = { };

    juce::Image background;

    Layout layout;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZandersPianoAudioProcessorEditor)
};
