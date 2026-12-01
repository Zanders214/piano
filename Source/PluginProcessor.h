#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PianoEngine.h"
#include "SampleLibrary.h"
#include "Zanders/ZandersPresetManager.h"
#include <memory>
#include <vector>

/**
    ZandersPianoAudioProcessor

    Host wrapper around PianoEngine. Owns the parameter tree (APVTS), routes MIDI
    (host + on-screen keyboard) and parameters into the engine each block, and
    manages the optional user sample library. The DSP lives in PianoEngine.h.

    Presets (Zanders::PresetManager) are .zanderspiano files holding the sound:
    the mic blend, the five faders, Mono, Perspective and the studio chain. They
    leave out Sustain, which is the performance rather than the sound. The four
    pianos the plug-in comes with are its factory presets.
*/
class ZandersPianoAudioProcessor : public juce::AudioProcessor,
                                   private juce::AudioProcessorValueTreeState::Listener,
                                   private juce::AsyncUpdater
{
public:
    ZandersPianoAudioProcessor();
    ~ZandersPianoAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    // No processBlock can run between releaseResources() and the next
    // prepareToPlay, so anything still retired can be freed unconditionally.
    void releaseResources() override { reclaimRetiredLibraries (true); }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Parameter tree, public so the editor can attach to it.
    juce::AudioProcessorValueTreeState apvts;

    // Shared keyboard state: the on-screen keyboard pushes notes here; processBlock
    // merges them with incoming host MIDI. Thread-safe (JUCE handles the locking).
    juce::MidiKeyboardState keyboardState;

    // ---- Live engine telemetry for the editor (read-only, thread-safe) -------
    float getOutputLevelDb() const noexcept     { return engine.getOutputLevelDb(); }
    float getNoteLevel (int midi) const noexcept { return engine.getNoteLevel (midi); }
    void  copySpectrum (float* d, int n) const noexcept { engine.copySpectrum (d, n); }
    bool  isSustainActive() const noexcept      { return engine.getSustainHeld(); }

    // ---- Sample library (user-supplied; synth is the default) ----------------
    /** Decodes a folder of WAV/AIFF/FLAC samples and switches the voices to play
        them. Decode is synchronous and can take tens of seconds for a full
        multi-layer piano — call from a background thread (the editor does). */
    void loadSampleFolder (const juce::File& folder);

    /** Queues a user-chosen folder for decoding on the loader thread. */
    void loadSampleFolderAsync (const juce::File& folder);
    void useSynth();
    juce::String getSampleSourceName() const;

    /** Goes up each time the sound source changes (a library loaded, or back
        to the synth), so the editor can tell that one did without having to
        catch the moment a load was running. */
    juce::uint32 getSampleSourceRevision() const noexcept { return sourceRevision.load(); }

    /** How many velocity layers a sampled library keeps in memory. Changing it
        reloads the current folder (on a background thread). */
    SampleLibrary::LayerBudget getLayerBudget() const noexcept { return layerBudget; }
    void setLayerBudget (SampleLibrary::LayerBudget b);

    /** True while a sample folder is being decoded. */
    bool isLoadingSamples() const noexcept { return loadingSamples.load(); }

    /** One-line description of the loaded library for the UI (layers, RAM). */
    juce::String getSampleSourceDetail() const;

    /** The presets: the factory ones, the user's, and the one in use. */
    Zanders::PresetManager& getPresets() noexcept { return presets; }

    /** What the piano's presets are: the file type, what they leave out, the factory set. */
    static Zanders::PresetManager::Config presetConfig();

    static constexpr int kNumPresets = 4;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void parameterChanged (const juce::String& id, float newValue) override;
    void handleAsyncUpdate() override;
    void applyPreset (int index);

    PianoEngine engine;
    Zanders::PresetManager presets { apvts, presetConfig() };

    std::atomic<float>* reverbParam   = nullptr;
    std::atomic<float>* toneParam     = nullptr;
    std::atomic<float>* dynamicsParam = nullptr;
    std::atomic<float>* pedalParam    = nullptr;
    std::atomic<float>* keyParam      = nullptr;
    std::atomic<float>* micCloseParam = nullptr;
    std::atomic<float>* micMainParam  = nullptr;
    std::atomic<float>* micRoomParam  = nullptr;
    std::atomic<float>* sustainParam  = nullptr;
    std::atomic<float>* monoParam     = nullptr;
    std::atomic<float>* studioParam   = nullptr;
    std::atomic<float>* perspParam    = nullptr;

    bool ccSustain = false;
    bool lastEffSustain = false;

    std::atomic<int>  pendingPreset { -1 };
    std::atomic<bool> restoringState { false };   // suppresses preset re-apply during state recall

    // The library the engine is currently reading, plus the one it read before.
    // A full piano is ~1 GB, so these cannot simply accumulate for the session:
    // after a swap the previous library is held only until the audio thread is
    // certain to have picked up the new pointer, then released (see swapLibrary).
    std::shared_ptr<SampleLibrary> currentLibrary;
    juce::CriticalSection librarySwapLock;
    std::atomic<bool> loadingSamples { false };

    void swapLibrary (std::shared_ptr<SampleLibrary> next);

    /** Records that this folder is the sound source the user (or a restored
        session) picked, before it has been decoded. */
    void chooseFolder (const juce::File& folder);
    void autoLoadDefaultLibrary();

    /** Decodes `folder` and publishes it, unless a newer request has superseded
        this one meanwhile — a full library takes seconds, and a restored session
        or a user choice that lands during that window must win. */
    void performLoad (const juce::File& folder, juce::uint64 requestId, bool isAutoLoad);
    juce::uint64 nextRequestId() noexcept { return latestRequest.fetch_add (1) + 1; }

    /** Hands a replaced library to the reclaim list, then frees whatever the
        audio thread has demonstrably finished with. `force` skips the handshake
        and is only valid when no audio callback can be running (releaseResources,
        destruction). */
    void retireLibrary (std::shared_ptr<SampleLibrary> previous);
    void reclaimRetiredLibraries (bool force = false);

    std::vector<std::shared_ptr<SampleLibrary>> retiredLibraries;
    std::atomic<juce::uint64> latestRequest { 0 };

    // Sample decoding runs here, never on the message or audio thread. The pool
    // is drained in the destructor so a job can never touch a dead processor.
    juce::ThreadPool loaderPool { 1 };

    // Set once the source is chosen deliberately — by the user, or by a restored
    // session. Stops the startup auto-load from overriding that choice if it
    // finishes later.
    std::atomic<bool> sourceChosenExplicitly { false };

    // What that choice was, for the saved state: the built-in voice, or a folder
    // (requestedFolderPath, from the moment it is asked for, as decoding it
    // takes seconds). Neither means nothing was chosen, and the state then
    // says nothing, so the installed library still loads when it is restored.
    std::atomic<bool> synthChosen { false };

    SampleLibrary::LayerBudget layerBudget = SampleLibrary::LayerBudget::Full;
    // What the source is, for the UI and the saved state. Written by the loader
    // thread when a decode ends and read by the message thread, so always under
    // sourceInfoLock.
    juce::CriticalSection sourceInfoLock;
    juce::String sampleSourceName;
    juce::String sampleSourceDetail;
    juce::String sampleFolderPath;          // persisted in plugin state
    juce::String requestedFolderPath;       // chosen, perhaps still decoding
    std::atomic<juce::uint32> sourceRevision { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZandersPianoAudioProcessor)
};
