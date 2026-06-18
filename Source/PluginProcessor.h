#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PianoEngine.h"
#include "SampleLibrary.h"
#include <memory>
#include <vector>

/**
    ZandersPianoAudioProcessor

    Host wrapper around PianoEngine. Owns the parameter tree (APVTS), routes MIDI
    (host + on-screen keyboard) and parameters into the engine each block, and
    manages the optional user sample library. The DSP lives in PianoEngine.h.
*/
class ZandersPianoAudioProcessor : public juce::AudioProcessor,
                                   private juce::AudioProcessorValueTreeState::Listener,
                                   private juce::AsyncUpdater
{
public:
    ZandersPianoAudioProcessor();
    ~ZandersPianoAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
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
    /** Decodes a folder of WAV/AIFF samples and switches the voices to play them.
        Decode is synchronous — call from a background thread (the editor does). */
    void loadSampleFolder (const juce::File& folder);
    void useSynth();
    juce::String getSampleSourceName() const;

    static constexpr int kNumPresets = 4;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void parameterChanged (const juce::String& id, float newValue) override;
    void handleAsyncUpdate() override;
    void applyPreset (int index);

    PianoEngine engine;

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
    std::atomic<float>* perspParam    = nullptr;

    bool ccSustain = false;
    bool lastEffSustain = false;

    std::atomic<int>  pendingPreset { -1 };
    std::atomic<bool> restoringState { false };   // suppresses preset re-apply during state recall

    // Loaded sample libraries are kept alive for the session so the audio thread
    // never reads a freed one after a swap.
    std::vector<std::shared_ptr<SampleLibrary>> loadedLibraries;
    juce::String sampleSourceName;
    juce::String sampleFolderPath;          // persisted in plugin state

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZandersPianoAudioProcessor)
};
