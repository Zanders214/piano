#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "PluginProcessor.h"
#include "PianoLookAndFeel.h"
#include "Zanders/ZandersThemeSwitch.h"
#include "Zanders/ZandersPresetWindow.h"

/**
    A black push key with a painted legend and an amber lamp (the design
    system's PushKey). A real toggling juce::Button, so a ButtonAttachment keeps
    it in step with its parameter both ways. The lamp is lit while the key is
    on; setHeld() lights it as well without changing the key (the sustain pedal
    held down over MIDI). Designed 18 px tall, in bounds 20 px tall so its
    shadow has room; draws at whatever size it is given.
*/
class LampKey : public juce::Button
{
public:
    explicit LampKey (const juce::String& legend) : juce::Button (legend)
    {
        setButtonText (legend);
        setClickingTogglesState (true);
    }

    void setHeld (bool shouldBeHeld)
    {
        if (shouldBeHeld != held)
        {
            held = shouldBeHeld;
            repaint();
        }
    }

    bool isLit() const { return getToggleState() || held; }

    void paintButton (juce::Graphics&, bool shouldDrawHighlighted, bool shouldDrawDown) override;

private:
    bool held = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LampKey)
};

/**
    The three-octave keybed (C2 to B4) set into the plate, under a row of amber
    lamps, one per key. The keys are physical parts, so they never glow: a key
    that is held (by the mouse or over MIDI) is drawn pressed in, and the lamp
    above a key shows how loudly its note is sounding right now, fading as the
    note rings out. The mouse plays notes through the processor's
    MidiKeyboardState. Designed 92 px tall: 8 for the lamps, 6 clear, 78 of keys.
*/
class PianoKeyboard : public juce::Component
{
public:
    explicit PianoKeyboard (ZandersPianoAudioProcessor& p) : processor (p) {}

    /** Reads which keys are held and how loud each note is; repaints only when
        that changed. From the editor's timer. */
    void refresh();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp   (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr int kNumWhite  = 21;
    static constexpr int kFirstNote = 36;               // C2
    static constexpr int kNumNotes  = 12 * (kNumWhite / 7);

private:
    static int  whitePitch (int whiteIndex);
    static bool hasSharp (int whiteIndex);

    float unit() const                       { return (float) getHeight() / 92.0f; }
    juce::Rectangle<float> lampRow() const;
    juce::Rectangle<float> keybed() const;   // the window cut into the plate
    juce::Rectangle<float> keysArea() const; // the keys inside it
    float lampX (int note) const;
    int   noteAt (juce::Point<float> pos) const;

    void playNote (int note);
    void stopNote();

    ZandersPianoAudioProcessor& processor;
    int currentNote = -1;
    std::array<juce::uint8, (size_t) kNumNotes> lampLevel {};   // 0 to 255
    std::array<bool, (size_t) kNumNotes>        keyDown {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoKeyboard)
};

/**
    Zanders Piano in the Zanders rack look (Zanders Plugins Designs): a brushed
    faceplate with the preset window, the theme switch and the sound-source key
    in its header; three mic knobs over an LED strip that names them; the
    SUSTAIN, MONO and AUDIENCE keys; the output's spectrum, stereo image and
    level as LED meters; five faders under an engraved divider; and the keybed.
    Light, dark or Auto, shared with every Zanders plug-in. A 30 Hz timer reads
    the engine's thread-safe telemetry to drive the meters and the key lamps.
*/
class ZandersPianoAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         private juce::Timer,
                                         private Zanders::ThemeManager::Listener
{
public:
    explicit ZandersPianoAudioProcessorEditor (ZandersPianoAudioProcessor&);
    ~ZandersPianoAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // The face at 1x. It scales from 1x to 2x as one picture.
    static constexpr float designWidth  = 800.0f;
    static constexpr float designHeight = 490.0f;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    static constexpr int kNumMics   = 3;
    static constexpr int kNumFaders = 5;

    // Every part's rectangle, in pixels.
    struct Layout
    {
        float s = 1.0f;
        juce::Rectangle<float> content;      // the face inside its space-26 padding
        juce::Rectangle<float> header;
        juce::Rectangle<float> presetWindow, themeSwitch, sourceKey;
        juce::Rectangle<float> micLabel;
        std::array<juce::Rectangle<float>, kNumMics> micKnob;
        juce::Rectangle<float> strip;
        std::array<juce::Rectangle<float>, 3> key;
        juce::Rectangle<float> voicingLabel, voicing, voicingAxis;
        juce::Rectangle<float> stereoLabel, stereo, stereoAxis;
        juce::Rectangle<float> outputLabel, output;
        float dividerY = 0.0f;
        std::array<juce::Rectangle<float>, kNumFaders> faderLabel, faderTrack;
        juce::Rectangle<float> keyboard;
    };

    Layout computeLayout (float widthPx) const;

    void timerCallback() override;
    void themeChanged() override;

    // Paint helpers: they only read member state and draw.
    void drawHeader      (juce::Graphics&, const Zanders::Theme&) const;
    void drawMicStrip    (juce::Graphics&, const Zanders::Theme&) const;
    void drawVoicing     (juce::Graphics&, const Zanders::Theme&) const;
    void drawStereoImage (juce::Graphics&, const Zanders::Theme&) const;
    void drawOutput      (juce::Graphics&, const Zanders::Theme&) const;
    void drawFaderLabels (juce::Graphics&, const Zanders::Theme&) const;

    void repaintArea (juce::Rectangle<float> area);
    void refreshSourceKey();
    void showSourceMenu();
    void chooseSampleFolder();

    ZandersPianoAudioProcessor& processorRef;

    PianoLookAndFeel          lnf;
    Zanders::Draw::PlateCache plate;
    juce::TooltipWindow       tooltips { this, 700 };
    Layout                    layout;

    Zanders::ThemeSwitch  themeSwitch;
    Zanders::PresetWindow presetWindow { processorRef.getPresets(), designWidth };
    juce::TextButton      sourceKey;   // SAMPLED / SYNTH, with a status lamp: opens the sound-source menu
    std::unique_ptr<juce::FileChooser> chooser;

    std::array<juce::Slider, kNumMics>   micKnobs;
    std::array<juce::Slider, kNumFaders> faders;
    LampKey sustainKey  { "SUSTAIN" };
    LampKey monoKey     { "MONO" };
    LampKey audienceKey { "AUDIENCE" };
    PianoKeyboard keyboard { processorRef };

    std::array<std::unique_ptr<APVTS::SliderAttachment>, kNumMics>   micAttachments;
    std::array<std::unique_ptr<APVTS::SliderAttachment>, kNumFaders> faderAttachments;
    std::unique_ptr<APVTS::ButtonAttachment> sustainAttachment, monoAttachment, audienceAttachment;

    std::atomic<float>* toneParam = nullptr;

    // What the meters last showed, so the timer repaints only what changed.
    std::array<float, PianoEngine::kNumBins> spectrumBins {};
    bool  shownLoading  = false;
    juce::uint32 shownSourceRevision = 0;
    float shownOutputDb = -100.0f;
    int   shownVoice    = -1;
    bool  shownMono     = false;
    bool  shownAudience = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZandersPianoAudioProcessorEditor)
};
