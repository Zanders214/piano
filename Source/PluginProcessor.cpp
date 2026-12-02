#include "PluginProcessor.h"

#include <algorithm>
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
    static constexpr const char* studioChain = "studioChain";
}

// Preset rows: reverb, tone, dynamics, pedalNoise, keyNoise, micClose, micMain, micRoom.
static constexpr float kPresets[ZandersPianoAudioProcessor::kNumPresets][8] =
{
    { 0.55f, 0.60f, 0.70f, 0.35f, 0.25f, 0.35f, 0.85f, 0.45f },   // Concert Grand
    { 0.40f, 0.30f, 0.50f, 0.20f, 0.15f, 0.70f, 0.50f, 0.20f },   // Felt Intimate
    { 0.30f, 0.72f, 0.55f, 0.30f, 0.40f, 0.80f, 0.55f, 0.15f },   // Pop Upright
    { 0.82f, 0.50f, 0.82f, 0.50f, 0.30f, 0.25f, 0.60f, 0.90f }    // Cinematic
};

static constexpr const char* kPresetNames[ZandersPianoAudioProcessor::kNumPresets] =
    { "Concert Grand", "Felt Intimate", "Pop Upright", "Cinematic" };

static constexpr const char* kPresetParams[8] =
    { ParamID::reverb, ParamID::tone, ParamID::dynamics, ParamID::pedalNoise,
      ParamID::keyNoise, ParamID::micClose, ParamID::micMain, ParamID::micRoom };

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
    studioParam   = apvts.getRawParameterValue (ParamID::studioChain);
    perspParam    = apvts.getRawParameterValue (ParamID::perspective);

    apvts.addParameterListener (ParamID::preset, this);
    sampleSourceName = "Synthesized";

    // If a library is installed, start on it rather than on the fallback synth.
    // Decoding takes seconds, so it happens on the pool; a restored session or a
    // deliberate user choice cancels it (see sourceChosenExplicitly).
    if (SampleLibrary::defaultFolder().isDirectory())
        loaderPool.addJob ([this] { autoLoadDefaultLibrary(); });
}

ZandersPianoAudioProcessor::~ZandersPianoAudioProcessor()
{
    // Wait for any in-flight decode before the members it touches are destroyed.
    loaderPool.removeAllJobs (true, 30000);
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
    // The rack the user built in Ableton, measured and reproduced in the
    // engine. On by default: it is the sound the plugin is meant to have.
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::studioChain, 1 }, "Studio Chain", true));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamID::perspective, 1 }, "Perspective", StringArray { "Player", "Audience" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamID::preset, 1 }, "Preset",
        StringArray { kPresetNames, kNumPresets }, 0));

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
    p.studioChain = studioParam->load() >= 0.5f;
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
    for (int i = 0; i < 8; ++i)
        if (auto* param = apvts.getParameter (kPresetParams[i]))
            param->setValueNotifyingHost (kPresets[index][i]);   // 0..1 range -> normalised == value

    // So the preset window names the piano the host picked: this property of the
    // state is where Zanders::PresetManager keeps the name of the preset in use.
    apvts.state.setProperty ("presetName", kPresetNames[index], nullptr);
}

// The host's `Preset` parameter picks one of the four pianos; the preset window
// and the presets panel load the same four as files, beside the user's own.
// Sustain is left out of a preset (it is the performance, not the sound), and
// so is the `Preset` parameter itself.
Zanders::PresetManager::Config ZandersPianoAudioProcessor::presetConfig()
{
    Zanders::PresetManager::Config config;
    config.pluginName    = "Piano";
    config.fileExtension = ".zanderspiano";
    config.presetTag     = "ZANDERSPIANO_PRESET";
    config.leftOut       = { ParamID::sustain, ParamID::preset };

    for (int p = 0; p < kNumPresets; ++p)
    {
        Zanders::PresetManager::Factory factory;
        factory.name = kPresetNames[p];
        for (int i = 0; i < 8; ++i)
            factory.values.emplace_back (kPresetParams[i], kPresets[p][i]);
        config.factory.push_back (std::move (factory));
    }
    return config;
}

// ---------------------------------------------------------------------------
// Sample library (user-supplied). Synth is the default source.
// ---------------------------------------------------------------------------
// Publishes `next` to the engine and retires whatever it replaced.
//
// The audio thread holds only a raw pointer, so the old library must outlive any
// block that might still be reading it. A fixed delay does not establish that: a
// block already in flight can outlast any timeout, and an audio thread suspended
// mid-callback never finishes at all. So reclamation waits on what the engine
// actually publishes — blocks completed, and whether any voice still reads a
// replaced source — and defers rather than guessing when it cannot tell.
void ZandersPianoAudioProcessor::swapLibrary (std::shared_ptr<SampleLibrary> next)
{
    std::shared_ptr<SampleLibrary> previous;
    {
        const juce::ScopedLock sl (librarySwapLock);
        previous = currentLibrary;
        currentLibrary = next;
        engine.setSampleSource (next != nullptr ? next.get() : nullptr);
    }

    if (previous != nullptr)
        retireLibrary (std::move (previous));

    reclaimRetiredLibraries();
}

void ZandersPianoAudioProcessor::retireLibrary (std::shared_ptr<SampleLibrary> previous)
{
    const juce::ScopedLock sl (librarySwapLock);
    retiredLibraries.push_back (std::move (previous));
}

void ZandersPianoAudioProcessor::reclaimRetiredLibraries (bool force)
{
    std::vector<std::shared_ptr<SampleLibrary>> freeable;

    {
        const juce::ScopedLock sl (librarySwapLock);
        if (retiredLibraries.empty()) return;

        if (! force)
        {
            // Two completed blocks guarantee one that both began and ended after
            // the swap, so the engine has observed the new pointer and refreshed
            // its "still on an old source" flag; a stale flag from before the
            // swap would read false and free memory still in use.
            const auto start = engine.blocksRendered();
            const auto deadline = juce::Time::getMillisecondCounter() + 2000;

            for (;;)
            {
                if (engine.blocksRendered() >= start + 2 && ! engine.retiredSourceInUse())
                    break;

                if (juce::Time::getMillisecondCounter() >= deadline)
                    return;   // audio thread stopped or still busy: try again next swap

                const juce::ScopedUnlock su (librarySwapLock);
                juce::Thread::sleep (5);
            }
        }

        freeable.swap (retiredLibraries);
    }

    // Released here, outside the lock.
}

void ZandersPianoAudioProcessor::autoLoadDefaultLibrary()
{
    const auto folder = SampleLibrary::defaultFolder();
    if (! folder.isDirectory() || sourceChosenExplicitly.load())
        return;

    performLoad (folder, nextRequestId(), true);
}

void ZandersPianoAudioProcessor::loadSampleFolder (const juce::File& folder)
{
    performLoad (folder, nextRequestId(), false);
}

void ZandersPianoAudioProcessor::performLoad (const juce::File& folder,
                                              juce::uint64 requestId,
                                              bool isAutoLoad)
{
    loadingSamples.store (true);

    auto lib = SampleLibrary::loadShared (folder, SampleLibrary::maxLayersFor (layerBudget));

    // Decoding takes seconds. In that window the host may have restored a saved
    // session, or the user may have picked a different source — either of which
    // must win over a load that was already running. Re-check immediately before
    // publishing, not just on the way in.
    const bool superseded = latestRequest.load() != requestId
                         || (isAutoLoad && sourceChosenExplicitly.load());

    if (! superseded && lib != nullptr && ! lib->isEmpty())
    {
        const auto mb = (double) lib->memoryBytes() / (1024.0 * 1024.0);
        {
            const juce::ScopedLock sl (sourceInfoLock);
            sampleSourceDetail = juce::String (lib->numRootNotes()) + " notes, "
                               + juce::String (lib->numLayers()) + " layers, "
                               + (mb >= 1024.0 ? juce::String (mb / 1024.0, 2) + " GB"
                                               : juce::String (mb, 0) + " MB");
            sampleSourceName = lib->getName();
            sampleFolderPath = folder.getFullPathName();
        }
        swapLibrary (lib);
        sourceRevision.fetch_add (1);
    }

    loadingSamples.store (false);
}

void ZandersPianoAudioProcessor::loadSampleFolderAsync (const juce::File& folder)
{
    chooseFolder (folder);
    const auto id = nextRequestId();
    loaderPool.addJob ([this, folder, id] { performLoad (folder, id, false); });
}

void ZandersPianoAudioProcessor::chooseFolder (const juce::File& folder)
{
    sourceChosenExplicitly.store (true);
    synthChosen.store (false);
    const juce::ScopedLock sl (sourceInfoLock);
    requestedFolderPath = folder.getFullPathName();
}

void ZandersPianoAudioProcessor::setLayerBudget (SampleLibrary::LayerBudget b)
{
    if (b == layerBudget) return;
    layerBudget = b;

    const juce::File folder ([this] { const juce::ScopedLock sl (sourceInfoLock); return sampleFolderPath; }());
    if (folder.isDirectory())
    {
        const auto id = nextRequestId();
        loaderPool.addJob ([this, folder, id] { performLoad (folder, id, false); });
    }
}

juce::String ZandersPianoAudioProcessor::getSampleSourceDetail() const
{
    const juce::ScopedLock sl (sourceInfoLock);
    return sampleSourceDetail;
}

void ZandersPianoAudioProcessor::useSynth()
{
    sourceChosenExplicitly.store (true);
    synthChosen.store (true);
    nextRequestId();          // supersede any decode still running

    {
        const juce::ScopedLock sl (sourceInfoLock);
        sampleSourceName = "Synthesized";
        sampleSourceDetail = {};
        sampleFolderPath = {};
        requestedFolderPath = {};
    }
    swapLibrary (nullptr);
    sourceRevision.fetch_add (1);
}

juce::String ZandersPianoAudioProcessor::getSampleSourceName() const
{
    const juce::ScopedLock sl (sourceInfoLock);
    return sampleSourceName.isEmpty() ? juce::String ("Synthesized") : sampleSourceName;
}

void ZandersPianoAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

    // The sound source, only if one was chosen: a folder (the one loaded, or
    // the one asked for and still decoding), or the built-in voice. A state
    // that says neither leaves the choice open, so restoring it still starts on
    // the installed library. An empty "sampleFolder" used to be written for
    // both "the synth, on purpose" and "nothing loaded yet", and a state saved
    // in the seconds before the library had decoded then pinned the plug-in to
    // the synth for good.
    state.removeProperty ("sampleFolder", nullptr);
    state.removeProperty ("soundSource", nullptr);
    const auto folder = [this]
    {
        const juce::ScopedLock sl (sourceInfoLock);
        return sampleFolderPath.isNotEmpty() ? sampleFolderPath : requestedFolderPath;
    }();
    if (folder.isNotEmpty())
        state.setProperty ("sampleFolder", folder, nullptr);
    else if (synthChosen.load())
        state.setProperty ("soundSource", "synth", nullptr);
    state.setProperty ("layerBudget", (int) layerBudget, nullptr);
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

            layerBudget = (SampleLibrary::LayerBudget) juce::jlimit (
                              0, 2, (int) tree.getProperty ("layerBudget", (int) SampleLibrary::LayerBudget::Full));

            // A restored session that records a choice of sound source overrides
            // the startup auto-load: a folder that is still there, or the built-in
            // voice. One that records none (or a folder that has since gone, or
            // the empty folder older versions wrote before anything had loaded)
            // leaves it open, and the installed library loads as for a new instance.
            const juce::File folder (tree.getProperty ("sampleFolder", juce::String()).toString());
            if (folder.isDirectory())
            {
                chooseFolder (folder);
                // Decode off the message/audio thread.
                const auto id = nextRequestId();
                loaderPool.addJob ([this, folder, id] { performLoad (folder, id, false); });
            }
            else if (tree.getProperty ("soundSource").toString() == "synth")
            {
                useSynth();
            }
        }
    }
}

juce::AudioProcessorEditor* ZandersPianoAudioProcessor::createEditor()
{
    return new ZandersPianoAudioProcessorEditor (*this);
}

// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ZandersPianoAudioProcessor();
}
