/*
    Tests for the plug-in as the host sees it: the real ZandersPianoAudioProcessor,
    its presets (in a temporary folder, never the user's own) and its editor,
    rendered offscreen.

    Same plain check() + int main() shape as the engine tests, so it plugs into
    CTest without a framework. On Linux CTest runs it under xvfb-run.

    Run with `--snapshots <folder>` to also write PNGs of the face in both
    themes, at 1x and 2x and with the presets panel open. That switches the
    shared Zanders theme while it runs and puts it back afterwards.
*/

#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <string>

namespace
{
int failures = 0;

void check (bool condition, const std::string& what)
{
    std::printf ("  [%s] %s\n", condition ? "pass" : "FAIL", what.c_str());
    if (! condition)
        ++failures;
}

bool approx (float a, float b, float tolerance = 2.0e-3f) { return std::abs (a - b) <= tolerance; }

float param (ZandersPianoAudioProcessor& p, const juce::String& id)
{
    return p.apvts.getRawParameterValue (id)->load();
}

void setParam (ZandersPianoAudioProcessor& p, const juce::String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

void pump (int times = 1)
{
    for (int i = 0; i < times; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
}

template <typename T>
T* findChild (juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* found = dynamic_cast<T*> (child))
            return found;
        if (auto* deeper = findChild<T> (*child))
            return deeper;
    }
    return nullptr;
}

constexpr double sampleRate = 48000.0;
constexpr int    blockSize  = 512;

/** Runs the audio callback for about `seconds`, so held notes sound and the meters have something to show. */
void render (ZandersPianoAudioProcessor& p, double seconds)
{
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    for (int block = 0; block < (int) (seconds * sampleRate / blockSize); ++block)
    {
        buffer.clear();
        midi.clear();
        p.processBlock (buffer, midi);
    }
}

/** A folder holding one short sampled note (C4.wav), enough to count as a sample library. */
juce::File makeSampleFolder (const juce::File& root)
{
    const auto folder = root.getChildFile ("Tiny Piano");
    folder.createDirectory();

    juce::AudioBuffer<float> note (1, 4800);
    for (int i = 0; i < note.getNumSamples(); ++i)
        note.setSample (0, i, 0.5f * std::sin (juce::MathConstants<float>::twoPi * 261.63f * (float) i / (float) sampleRate));

    auto stream = std::make_unique<juce::FileOutputStream> (folder.getChildFile ("C4.wav"));
    if (stream->openedOk())
        if (std::unique_ptr<juce::AudioFormatWriter> writer { juce::WavAudioFormat().createWriterFor (stream.get(), sampleRate, 1, 16, {}, 0) })
        {
            stream.release();   // the writer owns it now
            writer->writeFromAudioSampleBuffer (note, 0, note.getNumSamples());
        }
    return folder;
}

/** The legend on the header's sound-source key. */
juce::String sourceKeyLegend (juce::Component& editor)
{
    for (auto* child : editor.getChildren())
        if (const auto* key = dynamic_cast<juce::TextButton*> (child))
            return key->getButtonText();
    return {};
}

/** Whether a picture has something drawn in it: more than a few colours. */
bool hasPicture (const juce::Image& image)
{
    std::set<juce::uint32> colours;
    for (int y = 0; y < image.getHeight(); y += 7)
        for (int x = 0; x < image.getWidth(); x += 7)
            colours.insert (image.getPixelAt (x, y).getARGB());
    return colours.size() > 40;
}

bool matches (ZandersPianoAudioProcessor& p, const Zanders::PresetManager::Factory& factory)
{
    bool same = true;
    for (const auto& [id, value] : factory.values)
        same = same && approx (param (p, id), value);
    return same;
}

//==============================================================================
void testPresets (ZandersPianoAudioProcessor& p)
{
    std::printf ("Presets:\n");
    auto& presets = p.getPresets();
    const auto& factory = presets.getConfig().factory;
    check (factory.size() == 4, "the piano comes with its four pianos as presets");

    bool allKnown = true;
    for (const auto& f : factory)
        for (const auto& [id, value] : f.values)
        {
            const auto* prm = p.apvts.getParameter (id);
            allKnown = allKnown && prm != nullptr && presets.isSoundParameter (id) && value >= 0.0f && value <= 1.0f;
        }
    check (allKnown, "each sets only parameters that a preset holds, inside their ranges");

    check (presets.installFactoryPresets() == (int) factory.size() && presets.getPresets().size() == (int) factory.size(),
           "they're written into the presets folder");

    for (const auto& f : factory)
    {
        setParam (p, "reverb", 0.123f);
        setParam (p, "mono", 1.0f);
        setParam (p, "sustain", 1.0f);
        const bool loaded = presets.load (presets.fileFor (f.name)).isEmpty() && presets.getCurrentName() == f.name;
        check (loaded && matches (p, f), "\"" + f.name.toStdString() + "\" loads as written");
        check (param (p, "mono") < 0.5f && param (p, "sustain") >= 0.5f,
               "  defaulting what it doesn't mention and leaving the sustain pedal as it was");
    }
    setParam (p, "sustain", 0.0f);

    setParam (p, "tone", 0.9f);
    setParam (p, "perspective", 1.0f);
    check (presets.save ("My Piano").isEmpty() && presets.getCurrentName() == "My Piano"
             && presets.fileFor ("My Piano").getFileExtension() == ".zanderspiano",
           "the sound saves under its name, as a .zanderspiano file");

    presets.loadInit();
    check (presets.getCurrentName().isEmpty() && matches (p, factory.front()) && param (p, "perspective") < 0.5f,
           "Init brings back the default sound (the Concert Grand), with no preset named");

    check (presets.load (presets.fileFor ("My Piano")).isEmpty() && approx (param (p, "tone"), 0.9f)
             && param (p, "perspective") >= 0.5f,
           "and the saved one loads back, with its listening perspective");
    check (presets.remove ("My Piano").isEmpty() && presets.getCurrentName().isEmpty(), "a preset can be deleted");
    setParam (p, "perspective", 0.0f);
}

void testHostPresetParameter (ZandersPianoAudioProcessor& p)
{
    std::printf ("The host's Preset parameter:\n");
    const auto& factory = p.getPresets().getConfig().factory;

    p.getPresets().loadInit();
    setParam (p, "preset", 3.0f);
    pump (3);   // the parameter is applied on the message thread
    check (matches (p, factory[3]), "choosing a piano there sets its sound");
    check (p.getPresets().getCurrentName() == factory[3].name, "and names it as the preset in use");
}

void testSourceKey (ZandersPianoAudioProcessor& p, const juce::File& root)
{
    std::printf ("Sound-source key:\n");
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    pump (2);
    check (sourceKeyLegend (*editor) == "SYNTH", "it reads SYNTH on the built-in voice");

    // Loaded here in one go, so the editor's timer never sees a load in
    // progress: as when another instance already holds the library.
    const auto revision = p.getSampleSourceRevision();
    p.loadSampleFolder (makeSampleFolder (root));
    check (p.getSampleSourceName() == "Tiny Piano" && p.getSampleSourceRevision() != revision,
           "a folder of samples loads, and counts as a change of source");
    pump (3);
    check (sourceKeyLegend (*editor) == "SAMPLED", "the key follows a load that finished between two timer ticks");

    p.useSynth();
    pump (3);
    check (sourceKeyLegend (*editor) == "SYNTH", "and going back to the built-in voice");
}

/** A processor's saved state, as the host would store it. */
std::unique_ptr<juce::XmlElement> savedState (ZandersPianoAudioProcessor& p)
{
    juce::MemoryBlock data;
    p.getStateInformation (data);
    return juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize());
}

void restoreState (ZandersPianoAudioProcessor& p, const juce::XmlElement& xml)
{
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary (xml, data);
    p.setStateInformation (data.getData(), (int) data.getSize());
}

/** Whether a saved state leaves the choice of sound source open: it doesn't
    record the built-in voice, and never an empty folder. Where a sample library
    is installed, the start-up load may already have finished, and that folder
    is then recorded; that is not a choice of the synth either. */
bool leavesSourceOpen (const juce::XmlElement& state)
{
    return ! state.hasAttribute ("soundSource")
        && (! state.hasAttribute ("sampleFolder") || state.getStringAttribute ("sampleFolder").isNotEmpty());
}

void testSavedSoundSource (const juce::File& root)
{
    std::printf ("The sound source in a saved state:\n");
    const auto folder = makeSampleFolder (root);

    {
        ZandersPianoAudioProcessor fresh;
        const auto state = savedState (fresh);
        check (state != nullptr && leavesSourceOpen (*state),
               "a new instance, with nothing chosen yet, records no choice of the built-in voice");
    }

    std::unique_ptr<juce::XmlElement> synthState, folderState;
    {
        ZandersPianoAudioProcessor p;
        p.useSynth();
        synthState = savedState (p);
        check (synthState->getStringAttribute ("soundSource") == "synth" && ! synthState->hasAttribute ("sampleFolder"),
               "choosing the built-in voice is recorded as that");

        p.loadSampleFolderAsync (folder);
        folderState = savedState (p);   // straight away: it may still be decoding
        check (folderState->getStringAttribute ("sampleFolder") == folder.getFullPathName() && ! folderState->hasAttribute ("soundSource"),
               "choosing a folder is recorded from the moment it is asked for");
    }

    {
        ZandersPianoAudioProcessor p;
        restoreState (p, *folderState);
        // The loader works through its queue in order, and where a library is
        // installed its start-up decode (seconds) is ahead of this folder.
        for (int i = 0; i < 1500 && p.getSampleSourceName() != "Tiny Piano"; ++i)
            juce::Thread::sleep (20);
        check (p.getSampleSourceName() == "Tiny Piano", "a state with a folder loads it");

        restoreState (p, *synthState);
        check (p.getSampleSourceName() == "Synthesized" && savedState (p)->getStringAttribute ("soundSource") == "synth",
               "a state with the built-in voice goes back to it, and stays that way when saved again");
    }

    {
        // What older versions wrote before anything had loaded: an empty folder.
        // It is not a choice, so it must not pin the plug-in to the built-in voice.
        ZandersPianoAudioProcessor p;
        auto old = std::make_unique<juce::XmlElement> (*synthState);
        old->removeAttribute ("soundSource");
        old->setAttribute ("sampleFolder", "");
        restoreState (p, *old);
        const auto state = savedState (p);
        check (leavesSourceOpen (*state),
               "an old state's empty folder leaves the choice open, so the installed library can load");
    }
}

void testEditor (ZandersPianoAudioProcessor& p, const juce::File& snapshots)
{
    std::printf ("Editor:\n");
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    check (editor != nullptr, "the piano has an editor");
    if (editor == nullptr)
        return;

    const auto w = (int) ZandersPianoAudioProcessorEditor::designWidth;
    const auto h = (int) ZandersPianoAudioProcessorEditor::designHeight;
    check (editor->getWidth() == w && editor->getHeight() == h, "it opens at 1x");

    auto* window = findChild<Zanders::PresetWindow> (*editor);
    check (window != nullptr && findChild<Zanders::ThemeSwitch> (*editor) != nullptr && findChild<PianoKeyboard> (*editor) != nullptr,
           "with the preset window, the theme switch and the keybed");
    if (window == nullptr)
        return;

    pump (2);
    check (hasPicture (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f)), "the face draws");

    editor->setSize (2 * w, 2 * h);
    pump (2);
    check (hasPicture (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f)), "and scales to 2x");
    editor->setSize (w, h);

    // The preset window follows the preset in use, however it was loaded.
    const auto& factory = p.getPresets().getConfig().factory;
    p.getPresets().load (p.getPresets().fileFor (factory[1].name));
    pump (3);
    check (window->getLabel() == factory[1].name.toUpperCase(), "the preset window shows the preset in use");
    window->step (1);
    pump (3);
    check (p.getPresets().getCurrentName() == factory[2].name && matches (p, factory[2]),
           "its arrow loads the next one in the library");

    // A held key sounds: its lamp and the meters light.
    p.setPlayConfigDetails (0, 2, sampleRate, blockSize);
    p.prepareToPlay (sampleRate, blockSize);
    p.keyboardState.noteOn (1, 60, 0.8f);
    render (p, 0.3);
    pump (3);
    check (p.getNoteLevel (60) > 0.02f && p.getOutputLevelDb() > -60.0f, "a held key sounds and shows on the meters");
    check (hasPicture (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f)), "and the face draws with it held");
    p.keyboardState.noteOff (1, 60, 0.0f);
    render (p, 0.1);

    auto& panel = window->openPanel();
    pump (2);
    check (window->getPanel() == &panel && panel.getNumRows() == (int) factory.size() + 1,
           "the name opens the presets panel: Init, then the four pianos");
    check (hasPicture (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f)), "which draws over the face");
    window->closePanel();

    if (snapshots == juce::File())
        return;

    // Pictures of the face, for looking at.
    snapshots.createDirectory();
    auto& themes = Zanders::ThemeManager::get();
    const auto modeBefore = themes.getMode();
    auto save = [&] (const juce::String& name, float scale)
    {
        pump (3);
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        const auto file = snapshots.getChildFile (name + ".png");
        file.deleteFile();
        if (juce::FileOutputStream out (file); out.openedOk())
            juce::PNGImageFormat().writeImageToStream (image, out);
    };

    p.keyboardState.noteOn (1, 48, 0.8f);
    p.keyboardState.noteOn (1, 55, 0.8f);
    p.keyboardState.noteOn (1, 63, 0.8f);
    render (p, 0.4);
    for (const auto& [mode, name] : { std::pair { Zanders::ThemeMode::light, "light" }, std::pair { Zanders::ThemeMode::dark, "dark" } })
    {
        themes.setMode (mode);
        save (juce::String (name) + "-1x", 1.0f);
        save (juce::String (name), 2.0f);
        window->openPanel();
        save (juce::String (name) + "-presets", 2.0f);
        window->closePanel();
    }
    p.keyboardState.allNotesOff (1);
    themes.setMode (modeBefore);
}
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;

    juce::File snapshots;
    if (argc == 3 && juce::String (argv[1]) == "--snapshots")
        snapshots = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[2]));

    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("zanderspiano-editor-tests");
    root.deleteRecursively();

    {
        ZandersPianoAudioProcessor p;
        p.useSynth();   // the built-in voice: no need to wait for an installed sample library
        p.getPresets().setFolder (root.getChildFile ("Presets"));

        testPresets (p);
        testHostPresetParameter (p);
        testSourceKey (p, root);
        testEditor (p, snapshots);
    }

    testSavedSoundSource (root);

    root.deleteRecursively();
    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
