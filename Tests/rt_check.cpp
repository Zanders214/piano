// RealtimeSanitizer driver for the audio-thread DSP.
//
// Runs processBlock callbacks through PianoEngine::process (marked
// [[clang::nonblocking]] via PIANO_RT_NONBLOCKING). Under clang's
// -fsanitize=realtime, any malloc / lock / syscall reached from that annotated
// path aborts with a diagnostic and fails the build. Built only when
// PIANO_RT_SANITIZE=ON (needs clang >= 20); see .github/workflows/quality.yml.
//
// The run covers both voice types and the switches between them: ~2 s on the
// synth, ~2 s on a sample library, then back to the synth with notes still
// sounding, so the retire-and-fade path runs too.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "GeneratedLibrary.h"
#include <cstdio>

namespace
{
    constexpr double kRate  = 48000.0;
    constexpr int    kBlock = 512;
    constexpr int    kChord[] = { 48, 55, 60, 64, 67, 72, 76, 84 };

    // Plays `blocks` blocks: a chord struck every 40 blocks and released 20
    // blocks later, the sustain pedal (CC64) going down and up on the way, so
    // note-on, release, damping, the pedal and voice stealing all run.
    void play (ZandersPianoAudioProcessor& proc, int blocks, int& clock)
    {
        juce::AudioBuffer<float> buffer (2, kBlock);
        juce::MidiBuffer midi;

        for (int b = 0; b < blocks; ++b, ++clock)
        {
            midi.clear();
            const int phase = clock % 40;
            if (phase == 0)
                for (int i = 0; i < (int) std::size (kChord); ++i)
                    midi.addEvent (juce::MidiMessage::noteOn (1, kChord[i], (juce::uint8) (40 + 10 * i)), i);
            if (phase == 20)
                for (int n : kChord)
                    midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);
            if (clock % 160 == 10)
                midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);
            if (clock % 160 == 90)
                midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 0);

            proc.processBlock (buffer, midi);        // -> engine.process(), the annotated DSP
        }
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    ZandersPianoAudioProcessor proc;
    proc.prepareToPlay (kRate, kBlock);

    const int twoSeconds = (int) (kRate / kBlock) * 2;
    int clock = 0;

    // Synth voices.
    proc.useSynth();
    play (proc, twoSeconds, clock);

    // Sampled voices. Loading decodes on this thread, off the annotated path.
    const auto library = GeneratedLibrary::create ("ZandersPianoRtCheck");
    proc.loadSampleFolder (library);
    if (proc.getSampleSourceName() == "Synthesized")
    {
        std::printf ("FAIL: the generated sample library did not load\n");
        return 1;
    }
    play (proc, twoSeconds, clock);

    // Back to the synth with notes sounding: the sampled voices retire and fade.
    proc.useSynth();
    play (proc, twoSeconds / 2, clock);

    proc.releaseResources();
    library.deleteRecursively();

    std::printf ("PASS: %d processBlock calls, no RT-safety violations\n", clock);
    return 0;
}
