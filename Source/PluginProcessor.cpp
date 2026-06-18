#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace ParamID
{
    static constexpr const char* reverb     = "reverb";
    static constexpr const char* tone       = "tone";
    static constexpr const char* dynamics   = "dynamics";
    static constexpr const char* pedalNoise = "pedalNoise";
    static constexpr const char* keyNoise   = "keyNoise";
    static constexpr const char* micClose   = "micClose";
    static constexpr const char* micMain    = "micMain";
    static constexpr const char* micRoom    = "micRoom";
    static constexpr const char* sustain     = "sustain";
    static constexpr const char* mono        = "mono";
    static constexpr const char* perspective = "perspective";
    static constexpr const char* preset      = "preset";
}

// Preset rows: reverb, tone, dynamics, pedalNoise, keyNoise, micClose, micMain, micRoom.
static constexpr float kPresets[ZandersPianoAudioProcessor::kNumPresets][8] =
{
    { 0.55f, 0.60f, 0.70f, 0.35f, 0.25f, 0.35f, 0.85f, 0.45f },   // Concert Grand
    { 0.40f, 0.30f, 0.50f, 0.20f, 0.15f, 0.70f, 0.50f, 0.20f },   // Felt Intimate
    { 0.30f, 0.72f, 0.55f, 0.30f, 0.40f, 0.80f, 0.55f, 0.15f },   // Pop Upright
    { 0.82f, 0.50f, 0.82f, 0.50f, 0.30f, 0.25f, 0.60f, 0.90f }    // Cinematic
};

ZandersPianoAudioProcessor::ZandersPianoAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    reverbParam   = apvts.getRawParameterValue (ParamID::reverb);
    toneParam     = apvts.getRawParameterValue (ParamID::tone);
    dynamicsParam = apvts.getRawParameterValue (ParamID::dynamics);
    pedalParam    = apvts.getRawParameterValue (ParamID::pedalNoise);
    keyParam      = apvts.getRawParameterValue (ParamID::keyNoise);
    micCloseParam = apvts.getRawParameterValue (ParamID::micClose);
    micMainParam  = apvts.getRawParameterValue (ParamID::micMain);
    micRoomParam  = apvts.getRawParameterValue (ParamID::micRoom);
    sustainParam  = apvts.getRawParameterValue (ParamID::sustain);
    monoParam     = apvts.getRawParameterValue (ParamID::mono);
    perspParam    = apvts.getRawParameterValue (ParamID::perspective);

    apvts.addParameterListener (ParamID::preset, this);
    sampleSourceName = "Synthesized";
}

ZandersPianoAudioProcessor::~ZandersPianoAudioProcessor()
{
    apvts.removeParameterListener (ParamID::preset, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout
ZandersPianoAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto unit = NormalisableRange<float> (0.0f, 1.0f, 0.001f);
    auto addFloat = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, unit, def));
    };

    // Defaults = Concert Grand.
    addFloat (ParamID::reverb,     "Reverb",      kPresets[0][0]);
    addFloat (ParamID::tone,       "Tone",        kPresets[0][1]);
    addFloat (ParamID::dynamics,   "Dynamics",    kPresets[0][2]);
    addFloat (ParamID::pedalNoise, "Pedal Noise", kPresets[0][3]);
    addFloat (ParamID::keyNoise,   "Key Noise",   kPresets[0][4]);
    addFloat (ParamID::micClose,   "Mic Close",   kPresets[0][5]);
    addFloat (ParamID::micMain,    "Mic Main",    kPresets[0][6]);
    addFloat (ParamID::micRoom,    "Mic Room",    kPresets[0][7]);

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::sustain, 1 }, "Sustain", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::mono, 1 }, "Mono", false));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamID::perspective, 1 }, "Perspective", StringArray { "Player", "Audience" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamID::preset, 1 }, "Preset",
        StringArray { "Concert Grand", "Felt Intimate", "Pop Upright", "Cinematic" }, 0));

    return layout;
}

void ZandersPianoAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, getTotalNumOutputChannels(), samplesPerBlock);
    keyboardState.reset();
    setLatencySamples (0);
}

bool ZandersPianoAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ZandersPianoAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                               juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    // Merge on-screen-keyboard notes with incoming host MIDI, then route events.
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())            engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff())      engine.noteOff (m.getNoteNumber());
        else if (m.isController() && m.getControllerNumber() == 64)
            ccSustain = m.getControllerValue() >= 64;
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            engine.allNotesOff();
    }

    PianoEngine::Params p;
    p.reverb     = reverbParam->load();
    p.tone       = toneParam->load();
    p.dynamics   = dynamicsParam->load();
    p.pedalNoise = pedalParam->load();
    p.keyNoise   = keyParam->load();
    p.micClose   = micCloseParam->load();
    p.micMain    = micMainParam->load();
    p.micRoom    = micRoomParam->load();
    p.mono       = monoParam->load() >= 0.5f;
    p.perspective = perspParam->load() >= 0.5f ? PianoEngine::Perspective::Audience
                                               : PianoEngine::Perspective::Player;
    engine.setParams (p);

    const bool eff = (sustainParam->load() >= 0.5f) || ccSustain;
    if (eff != lastEffSustain)
    {
        engine.setSustain (eff);
        lastEffSustain = eff;
    }

    engine.process (buffer);
}

// ---------------------------------------------------------------------------
// Presets: applied off the audio thread (parameterChanged may fire on the audio
// thread when the host automates `preset`, so we defer the param writes).
// ---------------------------------------------------------------------------
void ZandersPianoAudioProcessor::parameterChanged (const juce::String& id, float newValue)
{
    if (id == ParamID::preset && ! restoringState.load())
    {
        pendingPreset.store ((int) newValue);
        triggerAsyncUpdate();
    }
}

void ZandersPianoAudioProcessor::handleAsyncUpdate()
{
    if (restoringState.load())
        return;
    const int p = pendingPreset.exchange (-1);
    if (p >= 0 && p < kNumPresets)
        applyPreset (p);
}

void ZandersPianoAudioProcessor::applyPreset (int index)
{
    const char* ids[8] = { ParamID::reverb, ParamID::tone, ParamID::dynamics, ParamID::pedalNoise,
                           ParamID::keyNoise, ParamID::micClose, ParamID::micMain, ParamID::micRoom };
    for (int i = 0; i < 8; ++i)
        if (auto* param = apvts.getParameter (ids[i]))
            param->setValueNotifyingHost (kPresets[index][i]);   // 0..1 range -> normalised == value
}

// ---------------------------------------------------------------------------
// Sample library (user-supplied). Synth is the default source.
// ---------------------------------------------------------------------------
void ZandersPianoAudioProcessor::loadSampleFolder (const juce::File& folder)
{
    auto lib = SampleLibrary::loadFromFolder (folder);
    if (lib != nullptr && ! lib->isEmpty())
    {
        std::shared_ptr<SampleLibrary> shared (std::move (lib));
        loadedLibraries.push_back (shared);     // kept alive for the session
        sampleSourceName = shared->getName();
        sampleFolderPath = folder.getFullPathName();
        engine.setSampleSource (shared.get());
    }
}

void ZandersPianoAudioProcessor::useSynth()
{
    engine.setSampleSource (nullptr);
    sampleSourceName = "Synthesized";
    sampleFolderPath = {};
}

juce::String ZandersPianoAudioProcessor::getSampleSourceName() const
{
    return sampleSourceName.isEmpty() ? juce::String ("Synthesized") : sampleSourceName;
}

void ZandersPianoAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("sampleFolder", sampleFolderPath, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ZandersPianoAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);

            // replaceState() notifies parameterChanged() for every changed param,
            // including `preset` — which would otherwise re-apply the canned preset
            // row and clobber the user's restored per-knob tweaks. Suppress that.
            restoringState.store (true);
            apvts.replaceState (tree);
            pendingPreset.store (-1);
            cancelPendingUpdate();
            restoringState.store (false);

            const juce::String folder = tree.getProperty ("sampleFolder", juce::String());
            if (folder.isNotEmpty())
            {
                // Decode off the message/audio thread.
                juce::File f (folder);
                juce::Thread::launch ([this, f] { if (f.isDirectory()) loadSampleFolder (f); });
            }
        }
    }
}

juce::AudioProcessorEditor* ZandersPianoAudioProcessor::createEditor()
{
    return new ZandersPianoAudioProcessorEditor (*this);
}

// ===========================================================================
// SampleLibrary::loadFromFolder — defined here (needs juce_audio_formats).
// ===========================================================================
namespace
{
    // Parses a root MIDI note from a sample file name: a bare MIDI number, or a
    // note name like "C4", "A#3", "Gb2" (C4 == MIDI 60). Returns -1 if unparsable.
    int parseRootNote (const juce::String& nameNoExt)
    {
        const juce::String s = nameNoExt.trim();

        if (s.containsOnly ("0123456789") && s.isNotEmpty())
        {
            const int n = s.getIntValue();
            if (n >= 0 && n <= 127) return n;
        }

        static const int semis[] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
        for (int i = 0; i < s.length(); ++i)
        {
            const juce_wchar c = s[i];
            const juce_wchar up = juce::CharacterFunctions::toUpperCase (c);
            if (up >= 'A' && up <= 'G')
            {
                int semitone = semis[up - 'A'];
                int j = i + 1;
                if (j < s.length() && (s[j] == '#' || s[j] == 's')) { semitone += 1; ++j; }
                else if (j < s.length() && (s[j] == 'b'))           { semitone -= 1; ++j; }

                if (j < s.length() && (s[j] == '-' || (s[j] >= '0' && s[j] <= '9')))
                {
                    int sign = 1, k = j;
                    if (s[k] == '-') { sign = -1; ++k; }
                    if (k < s.length() && s[k] >= '0' && s[k] <= '9')
                    {
                        const int octave = sign * (s[k] - '0');
                        const int midi = (octave + 1) * 12 + semitone;
                        if (midi >= 0 && midi <= 127) return midi;
                    }
                }
            }
        }
        return -1;
    }
}

std::unique_ptr<SampleLibrary> SampleLibrary::loadFromFolder (const juce::File& folder)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    std::vector<SampleLibrary::Note> notes;
    double srcSr = 44100.0;

    auto files = folder.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff");
    for (const auto& file : files)
    {
        const int root = parseRootNote (file.getFileNameWithoutExtension());
        if (root < 0) continue;

        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0) continue;

        const int len = (int) juce::jmin ((juce::int64) (60 * 44100 * 2), reader->lengthInSamples);
        const int ch  = (int) juce::jmin (2u, reader->numChannels);

        SampleLibrary::Note note;
        note.rootNote = root;
        note.audio.setSize (ch, len);
        reader->read (&note.audio, 0, len, 0, true, ch > 1);
        srcSr = reader->sampleRate > 0 ? reader->sampleRate : srcSr;

        notes.push_back (std::move (note));
    }

    return std::make_unique<SampleLibrary> (std::move (notes), srcSr, folder.getFileName());
}

// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ZandersPianoAudioProcessor();
}
