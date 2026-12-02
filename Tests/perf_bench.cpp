// nanobench micro-benchmark of the real audio callback.
//
// Times processBlock at 48k/512 and emits a github-action-benchmark
// "customSmallerIsBetter" JSON consumed by .github/workflows/perf.yml, which
// tracks the trend and fails a change that slows the audio path. Built only
// when PIANO_BUILD_BENCH=ON.
//
// Both tiers hold the sustain pedal and strike the same eight-note chord every
// 64 blocks, so the voice load stays steady across nanobench's many epochs
// (left alone, the treble notes die away within a second and the bench would
// end up timing silence):
//   processBlock            - synthesized voices, the default sound source.
//   processBlock (sampled)  - a generated layered sample library.
#define ANKERL_NANOBENCH_IMPLEMENT
#include <nanobench.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "GeneratedLibrary.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0;
    const int    bs = 512;

    ZandersPianoAudioProcessor proc;
    proc.prepareToPlay (sr, bs);
    juce::AudioBuffer<float> buffer (2, bs);

    static constexpr int chord[] = { 48, 55, 60, 64, 67, 72, 76, 84 };

    juce::MidiBuffer strike, none;
    for (int i = 0; i < (int) std::size (chord); ++i)
        strike.addEvent (juce::MidiMessage::noteOn (1, chord[i], (juce::uint8) 100), i);

    juce::MidiBuffer pedalDown;
    pedalDown.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);

    // The buffers are passed straight in, not copied, so the timed region is
    // processBlock alone. (processBlock only adds on-screen-keyboard events to
    // the buffer it is given, and nothing presses that keyboard here.)
    int counter = 0;
    auto timedBlock = [&]
    {
        proc.processBlock (buffer, (counter++ % 64 == 0) ? strike : none);
        ankerl::nanobench::doNotOptimizeAway (buffer.getReadPointer (0)[0]);
    };

    auto settle = [&]
    {
        proc.processBlock (buffer, pedalDown);
        counter = 0;
        for (int i = 0; i < 64; ++i)
            timedBlock();                       // every voice sounding before the clock starts
    };

    ankerl::nanobench::Bench bench;
    bench.title ("DSP @48k/512").unit ("block").warmup (100).minEpochIterations (2000);

    // --- Tier 1: synthesized voices --------------------------------------------
    proc.useSynth();
    settle();
    bench.run ("processBlock", timedBlock);

    // --- Tier 2: sampled voices -------------------------------------------------
    const auto library = GeneratedLibrary::create ("ZandersPianoPerfBench");
    proc.loadSampleFolder (library);
    if (proc.getSampleSourceName() == "Synthesized")
    {
        std::printf ("FAIL: the generated sample library did not load\n");
        return 1;
    }
    settle();
    bench.run ("processBlock (sampled)", timedBlock);

    proc.releaseResources();
    library.deleteRecursively();

    // GOTCHA: the Measure enum is nested in Result, not the namespace.
    using ankerl::nanobench::Result;
    const auto& results   = bench.results();
    const double ns       = results[0].median (Result::Measure::elapsed) * 1.0e9;   // synth (headline)
    const double nsSample = results[1].median (Result::Measure::elapsed) * 1.0e9;
    const double budgetNs = (double) bs / sr * 1.0e9;     // 10.67 ms @48k/512
    const double loadPct  = ns / budgetNs * 100.0;

    // github-action-benchmark "customSmallerIsBetter" schema. Keep the names
    // stable: they are the trend series on gh-pages.
    juce::String json;
    json << "[\n"
         << "  { \"name\": \"processBlock\",           \"unit\": \"ns/block\", \"value\": " << juce::String (ns, 3)       << " },\n"
         << "  { \"name\": \"DSP load @48k/512\",      \"unit\": \"%\",        \"value\": " << juce::String (loadPct, 3)  << " },\n"
         << "  { \"name\": \"processBlock (sampled)\", \"unit\": \"ns/block\", \"value\": " << juce::String (nsSample, 3) << " }\n"
         << "]\n";
    const juce::String out = (argc > 1) ? juce::String (argv[1]) : juce::String ("bench_result.json");
    juce::File::getCurrentWorkingDirectory().getChildFile (out).replaceWithText (json);

    std::printf ("processBlock: synth=%.0f ns (%.1f%% RT load) | sampled=%.0f ns\n",
                 ns, loadPct, nsSample);
    return 0;
}
