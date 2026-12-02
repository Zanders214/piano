/*
    Unit tests for PianoEngine.

    Headless and framework-free (plain asserts), so they run identically on
    Windows, macOS, and Linux CI without a display. Only juce_audio_basics +
    juce_dsp are needed; no GUI / audio-device modules.

    Exit code 0 = all passed, non-zero = failure (picked up by CTest).
*/

#include "PianoEngine.h"
#include "SampleLibrary.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <thread>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
int failures = 0;

void check (bool condition, const std::string& what)
{
    if (condition) std::printf ("  [pass] %s\n", what.c_str());
    else         { std::printf ("  [FAIL] %s\n", what.c_str()); ++failures; }
}

constexpr int kBlock = 512;

// Renders `numSamples` of audio in <=kBlock chunks (the engine is prepared for
// kBlock-sized blocks), returning the stereo output.
juce::AudioBuffer<float> render (PianoEngine& e, double sr, double seconds, int numCh = 2)
{
    const int total = juce::jmax (0, (int) (sr * seconds));
    juce::AudioBuffer<float> buf (numCh, juce::jmax (1, total));
    buf.clear();

    int pos = 0;
    while (pos < total)
    {
        const int n = juce::jmin (kBlock, total - pos);
        juce::AudioBuffer<float> sub (buf.getArrayOfWritePointers(), numCh, pos, n);
        e.process (sub);
        pos += n;
    }
    return buf;
}

double regionRms (const juce::AudioBuffer<float>& buf, int start, int len)
{
    const int ch = buf.getNumChannels();
    double sumSq = 0.0;
    int count = 0;
    for (int c = 0; c < ch; ++c)
    {
        const float* d = buf.getReadPointer (c);
        for (int i = start; i < start + len && i < buf.getNumSamples(); ++i)
        {
            sumSq += (double) d[i] * d[i];
            ++count;
        }
    }
    return count > 0 ? std::sqrt (sumSq / count) : 0.0;
}

double tailRms (const juce::AudioBuffer<float>& buf, double fraction)
{
    const int n = buf.getNumSamples();
    const int len = juce::jmax (1, (int) (n * fraction));
    return regionRms (buf, n - len, len);
}

PianoEngine::Params defaults() { return PianoEngine::Params{}; }

// ---- Test 1: a note produces audible output. ------------------------------
void testNoteProducesOutput()
{
    std::printf ("Note produces output:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());
    e.noteOn (60, 0.9f);
    auto buf = render (e, sr, 0.15);

    bool finite = true;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < buf.getNumSamples(); ++i)
            finite &= std::isfinite (buf.getSample (c, i));

    const double rms = regionRms (buf, 0, buf.getNumSamples());
    check (finite, "output is finite");
    check (rms > 1.0e-3, "note-on yields non-trivial RMS (" + std::to_string (rms) + ")");
}

// ---- Test 2: released note with no sustain damps quickly. -----------------
void testReleaseDampsFast()
{
    std::printf ("Release damps fast (no sustain):\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());

    e.noteOn (60, 0.9f);
    auto onset = render (e, sr, 0.05);
    e.noteOff (60);
    auto tail = render (e, sr, 1.0);

    const double onsetRms = regionRms (onset, 0, onset.getNumSamples());
    const double endRms   = tailRms (tail, 0.1);
    check (endRms < onsetRms * 0.1,
           "damped tail << onset (" + std::to_string (endRms) + " vs " + std::to_string (onsetRms) + ")");
    check (e.activeVoiceCount() == 0, "voice culled after fast damp");
}

// ---- Test 3: sustain keeps a released note ringing. -----------------------
void testSustainHoldsTail()
{
    std::printf ("Sustain holds the tail:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());

    e.noteOn (60, 0.9f);
    e.setSustain (true);
    render (e, sr, 0.05);
    e.noteOff (60);
    auto ring = render (e, sr, 1.0);

    const double endRms = tailRms (ring, 0.1);
    check (endRms > 0.01, "sustained note still audible after 1 s (" + std::to_string (endRms) + ")");
    check (e.activeVoiceCount() >= 1, "voice still active with pedal down");
}

// ---- Test 4: lifting the pedal damps a ringing note. ----------------------
void testSustainReleaseDamps()
{
    std::printf ("Lifting the pedal damps:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());

    e.noteOn (60, 0.9f);
    e.setSustain (true);
    render (e, sr, 0.05);
    e.noteOff (60);
    auto ringing = render (e, sr, 0.2);
    const double ringingRms = tailRms (ringing, 0.3);

    e.setSustain (false);
    auto damped = render (e, sr, 0.6);
    const double dampedRms = tailRms (damped, 0.2);

    check (dampedRms < ringingRms * 0.3,
           "pedal-up damps the ring (" + std::to_string (dampedRms) + " < " + std::to_string (ringingRms) + ")");
}

// ---- Test 5: MONO collapses to a single channel. --------------------------
void testMonoSums()
{
    std::printf ("Mono sums L == R:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock);
    auto p = defaults(); p.mono = true; e.setParams (p);

    e.noteOn (84, 1.0f);   // a high note pans right, so L != R unless summed
    auto buf = render (e, sr, 0.25);

    // Check the last 50 ms (after the mono ramp has settled).
    const int n = buf.getNumSamples();
    const int start = juce::jmax (0, n - (int) (sr * 0.05));
    float maxDiff = 0.0f;
    for (int i = start; i < n; ++i)
        maxDiff = juce::jmax (maxDiff, std::abs (buf.getSample (0, i) - buf.getSample (1, i)));

    check (maxDiff < 1.0e-5f, "L == R when mono (maxDiff " + std::to_string (maxDiff) + ")");
}

// ---- Test 6: Audience perspective swaps L/R. ------------------------------
void testPerspectiveSwap()
{
    std::printf ("Perspective swaps L/R:\n");
    constexpr double sr = 44100.0;

    PianoEngine player; player.prepare (sr, 2, kBlock);
    auto pp = defaults(); pp.perspective = PianoEngine::Perspective::Player; player.setParams (pp);
    player.noteOn (84, 1.0f);
    auto a = render (player, sr, 0.1);

    PianoEngine audience; audience.prepare (sr, 2, kBlock);
    auto ap = defaults(); ap.perspective = PianoEngine::Perspective::Audience; audience.setParams (ap);
    audience.noteOn (84, 1.0f);
    auto b = render (audience, sr, 0.1);

    float maxDiff = 0.0f;
    for (int i = 0; i < a.getNumSamples(); ++i)
    {
        maxDiff = juce::jmax (maxDiff, std::abs (a.getSample (0, i) - b.getSample (1, i)));
        maxDiff = juce::jmax (maxDiff, std::abs (a.getSample (1, i) - b.getSample (0, i)));
    }
    check (maxDiff < 1.0e-5f, "audience L/R == player R/L (maxDiff " + std::to_string (maxDiff) + ")");
}

// ---- Test 7: polyphony cap + bounded/finite under a big chord. ------------
void testPolyphonyBounded()
{
    std::printf ("Polyphony cap, finite & bounded:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());

    for (int n = 24; n < 24 + PianoEngine::kMaxVoices + 8; ++n)
        e.noteOn (n, 1.0f);

    auto buf = render (e, sr, 0.3);

    bool finite = true, bounded = true;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const float v = buf.getSample (c, i);
            finite  &= std::isfinite (v);
            bounded &= (std::abs (v) <= 1.5f);
        }

    check (e.activeVoiceCount() <= PianoEngine::kMaxVoices,
           "active voices <= cap (" + std::to_string (e.activeVoiceCount()) + ")");
    check (finite,  "no NaN/Inf under a dense chord");
    check (bounded, "output magnitude stays within 1.5");
}

// ---- Test 8: a sudden parameter change does not click (slew-limited). -----
void testParameterSmoothing()
{
    std::printf ("Parameter smoothing (no clicks):\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock);
    auto p = defaults(); e.setParams (p);

    e.noteOn (60, 0.8f);
    render (e, sr, 0.1);

    // Jump to a very different mix/tone/reverb in one go (a preset load).
    p.reverb = 0.95f; p.tone = 0.05f; p.micClose = 0.0f; p.micMain = 0.1f; p.micRoom = 1.0f;
    e.setParams (p);
    auto buf = render (e, sr, 0.5);

    float maxStep = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        const float* d = buf.getReadPointer (c);
        for (int i = 1; i < buf.getNumSamples(); ++i)
            maxStep = juce::jmax (maxStep, std::abs (d[i] - d[i - 1]));
    }
    check (maxStep < 0.4f, "no large sample-to-sample jump after a preset change (max " + std::to_string (maxStep) + ")");
}

// ---- Test 9: the dynamics knob deepens the velocity->level curve. ---------
void testDynamicsDepth()
{
    std::printf ("Dynamics curve depth:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock);

    auto peakFor = [&] (float dyn, float vel)
    {
        e.reset();
        auto p = defaults(); p.dynamics = dyn; e.setParams (p);
        e.noteOn (60, vel);
        render (e, sr, 0.02);
        return e.getNoteLevel (60);
    };

    const float lowRatio  = peakFor (0.0f, 1.0f) / juce::jmax (1.0e-6f, peakFor (0.0f, 0.5f));
    const float highRatio = peakFor (1.0f, 1.0f) / juce::jmax (1.0e-6f, peakFor (1.0f, 0.5f));
    check (highRatio > lowRatio * 1.3f,
           "high dynamics is steeper (" + std::to_string (highRatio) + " > " + std::to_string (lowRatio) + ")");
}

// ---- Test 10: the output-level meter reads a sane range. ------------------
void testOutputLevelPublish()
{
    std::printf ("Output level publish:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());

    e.noteOn (60, 1.0f);
    render (e, sr, 0.1);
    const float playing = e.getOutputLevelDb();
    check (playing > -42.0f && playing <= 0.0f,
           "level within [-42, 0] while playing (" + std::to_string (playing) + ")");
}

// ---- Test 11: the FFT spectrum reflects the played pitch. -----------------
void testSpectrumPublish()
{
    std::printf ("Spectrum publish (A4):\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());

    e.noteOn (69, 1.0f);   // A4 = 440 Hz
    render (e, sr, 0.3);

    float bins[PianoEngine::kNumBins] = { };
    e.copySpectrum (bins, PianoEngine::kNumBins);

    // Log-spaced bin index containing 440 Hz (matches the engine's binning).
    const double fLo = 30.0, fHi = 12000.0;
    const int fundBin = juce::jlimit (0, PianoEngine::kNumBins - 1,
                                      (int) (PianoEngine::kNumBins * std::log (440.0 / fLo) / std::log (fHi / fLo)));
    const int farBin = PianoEngine::kNumBins - 2;   // ~10 kHz, should be near silent

    check (bins[fundBin] > 0.05f, "fundamental bin has energy (" + std::to_string (bins[fundBin]) + ")");
    check (bins[fundBin] > bins[farBin],
           "fundamental louder than a distant bin (" + std::to_string (bins[fundBin])
               + " > " + std::to_string (bins[farBin]) + ")");
}

// ---- Test 12: finite & bounded across a full play/pedal/release cycle. ----
void testFullCycleBounded()
{
    std::printf ("Full cycle finite & bounded:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());

    bool finite = true, bounded = true;
    auto scan = [&] (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float v = b.getSample (c, i);
                finite  &= std::isfinite (v);
                bounded &= (std::abs (v) <= 1.5f);
            }
    };

    for (int n : { 48, 52, 55, 60 }) e.noteOn (n, 0.9f);
    scan (render (e, sr, 0.3));
    e.setSustain (true);
    for (int n : { 48, 52, 55, 60 }) e.noteOff (n);
    scan (render (e, sr, 0.5));
    e.setSustain (false);
    scan (render (e, sr, 0.5));
    e.allNotesOff();
    scan (render (e, sr, 0.5));

    check (finite,  "no NaN/Inf across the cycle");
    check (bounded, "output stays within 1.5 across the cycle");
}
} // namespace

// ---- Sample library: name parsing, velocity layers, layer budget. ---------
// Uses a synthetic folder so this runs anywhere, with no library installed.
namespace
{
void writeTestWav (const juce::File& f, int numFrames, int numCh, float amp, float freq, double srate)
{
    f.deleteFile();
    juce::WavAudioFormat fmt;
    std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.release(), srate, (unsigned) numCh, 16, {}, 0));
    if (w == nullptr) return;

    juce::AudioBuffer<float> buf (numCh, numFrames);
    for (int c = 0; c < numCh; ++c)
        for (int i = 0; i < numFrames; ++i)
            buf.setSample (c, i, amp * std::sin (juce::MathConstants<float>::twoPi * freq * (float) i / (float) srate)
                                     * (c == 1 ? 0.5f : 1.0f));   // channels differ -> stereo is detectable
    w->writeFromAudioSampleBuffer (buf, 0, numFrames);
}
}

void testSampleLibraryLayers()
{
    std::printf ("Sample library (velocity layers):\n");

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("ZandersPianoTestSamples");
    dir.deleteRecursively();
    dir.createDirectory();

    constexpr double srate = 48000.0;
    // Two root notes, four velocity layers each, loud layers brighter.
    for (int layer : { 1, 5, 9, 13 })
    {
        const float amp = 0.1f + 0.2f * (float) layer / 13.0f;
        writeTestWav (dir.getChildFile ("C4v" + juce::String (layer) + ".wav"), 4000, 2, amp, 261.6f * (float) layer, srate);
        writeTestWav (dir.getChildFile ("A0v" + juce::String (layer) + ".wav"), 4000, 2, amp, 27.5f * (float) layer, srate);
    }
    // Files that are NOT notes: a lenient name scan would read these as A0/C4.
    writeTestWav (dir.getChildFile ("harmLA0.wav"), 1000, 1, 0.2f, 100.0f, srate);
    writeTestWav (dir.getChildFile ("rel12.wav"),   1000, 1, 0.2f, 100.0f, srate);

    auto full = SampleLibrary::loadFromFolder (dir, 16);
    check (full != nullptr && full->numRegions() == 8,
           "layered folder yields 8 regions, excluding harm/rel ("
               + std::to_string (full != nullptr ? full->numRegions() : -1) + ")");
    check (full != nullptr && full->numRootNotes() == 2, "two root notes found");
    check (full != nullptr && full->numLayers() == 4, "four velocity layers found");
    check (full != nullptr && full->numChannels (full->regionFor (60, 0.5f)) == 2, "stereo preserved");

    if (full != nullptr)
    {
        // Velocity must select distinct recordings, ascending with velocity.
        const int soft = full->regionFor (60, 0.05f);
        const int hard = full->regionFor (60, 0.95f);
        check (soft != hard, "soft and hard velocities pick different regions");
        check (full->rootNoteOf (soft) == 60 && full->rootNoteOf (hard) == 60,
               "both map to the C4 recordings");

        auto rms = [&] (int region)
        {
            double ss = 0.0; const int n = full->lengthSamples (region);
            for (int i = 0; i < n; ++i) { const double x = full->read (region, (double) i, 0); ss += x * x; }
            return n > 0 ? std::sqrt (ss / n) : 0.0;
        };
        check (rms (hard) > rms (soft), "the harder layer is louder");
        check (full->rootNoteOf (full->regionFor (21, 0.5f)) == 21, "A0 maps to the A0 recording");
        check (full->rootNoteOf (full->regionFor (59, 0.5f)) == 60, "B3 falls back to the nearest root (C4)");
    }

    // Layer budget: fewer layers, still spanning softest to loudest.
    auto light = SampleLibrary::loadFromFolder (dir, 2);
    check (light != nullptr && light->numLayers() == 2,
           "budget of 2 keeps 2 layers (" + std::to_string (light != nullptr ? light->numLayers() : -1) + ")");
    check (light != nullptr && light->numRegions() == 4, "budget of 2 keeps 4 regions");

    // An unlayered folder still loads, one recording per note.
    auto plain = juce::File::getSpecialLocation (juce::File::tempDirectory)
                     .getChildFile ("ZandersPianoTestPlain");
    plain.deleteRecursively();
    plain.createDirectory();
    writeTestWav (plain.getChildFile ("C4.wav"), 2000, 1, 0.3f, 261.6f, srate);
    writeTestWav (plain.getChildFile ("60.wav"), 2000, 1, 0.3f, 261.6f, srate);
    auto flat = SampleLibrary::loadFromFolder (plain, 16);
    check (flat != nullptr && flat->numRegions() == 2, "unlayered folder still loads");

    dir.deleteRecursively();
    plain.deleteRecursively();
}

// ---- Which installed library a fresh instance loads. ----------------------
// The user's Samples folder is searched before the installer's system-wide one.
// An empty user folder (a cancelled copy, a library moved away) used to win
// anyway, leaving the piano on the synth with 480 samples installed.
void testDefaultLibrarySearch()
{
    std::printf ("Default library search:\n");

    auto root = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getChildFile ("ZandersPianoTestSearch");
    root.deleteRecursively();
    const auto user   = root.getChildFile ("user/Samples");
    const auto system = root.getChildFile ("system/Samples");

    const auto systemLib = system.getChildFile ("Salamander");
    systemLib.createDirectory();
    writeTestWav (systemLib.getChildFile ("C4v1.wav"), 100, 1, 0.1f, 261.6f, 48000.0);

    check (SampleLibrary::findLibrary ({ user, system }) == systemLib,
           "no user folder: the system library is found");

    user.getChildFile ("Salamander").createDirectory();
    check (SampleLibrary::findLibrary ({ user, system }) == systemLib,
           "an empty user Salamander folder doesn't hide the system library");

    const auto userOther = user.getChildFile ("MyPiano");
    userOther.createDirectory();
    writeTestWav (userOther.getChildFile ("C4.wav"), 100, 1, 0.1f, 261.6f, 48000.0);
    check (SampleLibrary::findLibrary ({ user, system }) == userOther,
           "a user library with audio wins over the system one");

    writeTestWav (user.getChildFile ("Salamander/C4v1.wav"), 100, 1, 0.1f, 261.6f, 48000.0);
    check (SampleLibrary::findLibrary ({ user, system }) == user.getChildFile ("Salamander"),
           "a populated user Salamander folder is preferred");

    check (! SampleLibrary::findLibrary ({ root.getChildFile ("none") }).exists(),
           "nothing installed: no library");

    root.deleteRecursively();
}

// ---- Swapping the sample source under sounding voices. -------------------
// Selecting the synth publishes a null source, and switching libraries makes
// every voice's region index meaningless. Both used to be read straight from
// the audio thread; the first was a null dereference.
void testSampleSourceSwapSafety()
{
    std::printf ("Sample source swap is safe mid-note:\n");
    constexpr double sr = 48000.0;

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("ZandersPianoSwapTest");
    dir.deleteRecursively();
    dir.createDirectory();
    // Long samples, so a note is still sounding when the source is pulled away.
    for (int layer : { 1, 8 })
        writeTestWav (dir.getChildFile ("C4v" + juce::String (layer) + ".wav"),
                      (int) sr * 3, 2, 0.25f, 261.6f, sr);

    auto libA = SampleLibrary::loadFromFolder (dir, 16);
    auto libB = SampleLibrary::loadFromFolder (dir, 4);
    check (libA != nullptr && libB != nullptr && ! libA->isEmpty(), "two libraries loaded");

    auto renderBlocks = [&] (PianoEngine& e, int blocks)
    {
        juce::AudioBuffer<float> buf (2, kBlock);
        bool finite = true;
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            e.process (buf);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < kBlock; ++i)
                    finite &= std::isfinite (buf.getSample (c, i));
        }
        return finite;
    };

    // 1) Sampled note sounding, then the synth is selected (null source).
    {
        PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());
        e.setSampleSource (libA.get());
        e.noteOn (60, 0.8f);
        check (renderBlocks (e, 20), "sampled note renders finite audio");
        check (e.activeVoiceCount() == 1, "note is still sounding before the swap");

        e.setSampleSource (nullptr);                 // what useSynth() publishes
        check (renderBlocks (e, 40), "no crash and finite output after the source is removed");
        check (e.activeVoiceCount() == 0, "the sampled voice retired itself");
    }

    // 2) Switching straight from one library to another.
    {
        PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());
        e.setSampleSource (libA.get());
        e.noteOn (60, 0.9f);
        renderBlocks (e, 20);

        e.setSampleSource (libB.get());
        check (renderBlocks (e, 40), "no crash switching between libraries mid-note");
        check (! e.retiredSourceInUse(), "no voice still reads the replaced library");

        // A note started after the swap plays normally on the new library.
        e.noteOn (64, 0.9f);
        check (renderBlocks (e, 10), "a note started after the swap renders finite audio");
        check (e.activeVoiceCount() >= 1, "new note sounds on the new library");
    }

    // 3) Installing a library must NOT retire notes just started on it.
    {
        PianoEngine e; e.prepare (sr, 2, kBlock); e.setParams (defaults());
        e.setSampleSource (libA.get());
        e.noteOn (60, 0.8f);
        renderBlocks (e, 30);
        check (e.activeVoiceCount() == 1, "note survives the first block after install");
    }

    dir.deleteRecursively();
}

// ---- Concurrent requests for one library decode it once. -----------------
void testConcurrentLoadCoalescing()
{
    std::printf ("Concurrent loads share one decode:\n");
    constexpr double srate = 48000.0;

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("ZandersPianoConcurrentTest");
    dir.deleteRecursively();
    dir.createDirectory();
    for (int layer : { 1, 8 })
        writeTestWav (dir.getChildFile ("C4v" + juce::String (layer) + ".wav"), 24000, 2, 0.3f, 261.6f, srate);

    const auto before = SampleLibrary::totalConstructed().load();

    constexpr int kThreads = 6;
    std::vector<std::shared_ptr<SampleLibrary>> results ((size_t) kThreads);
    std::vector<std::thread> threads;
    for (int i = 0; i < kThreads; ++i)
        threads.emplace_back ([&results, &dir, i] { results[(size_t) i] = SampleLibrary::loadShared (dir, 16); });
    for (auto& t : threads) t.join();

    const auto decoded = SampleLibrary::totalConstructed().load() - before;

    bool allSame = true, allValid = true;
    for (const auto& r : results)
    {
        allValid &= (r != nullptr && ! r->isEmpty());
        allSame  &= (r == results.front());
    }

    check (allValid, "every thread got a usable library");
    check (allSame, "every thread got the same object");
    check (decoded == 1, "the library was decoded exactly once for "
                             + std::to_string (kThreads) + " concurrent requests (was "
                             + std::to_string ((unsigned long long) decoded) + ")");

    // A different budget is a different library and still decodes on its own.
    const auto before2 = SampleLibrary::totalConstructed().load();
    auto light = SampleLibrary::loadShared (dir, 1);
    check (light != nullptr && light != results.front(), "a different budget is a distinct library");
    check (SampleLibrary::totalConstructed().load() - before2 == 1, "and decodes independently");

    results.clear();
    light.reset();
    dir.deleteRecursively();
}

// ---- The studio chain starts clean when it is switched back on. ------------
// While it is bypassed its filters and compressor are not run, so they still
// hold whatever was sounding when it was switched off. Switched back on over
// silence, it must stay silent rather than play that old state out.
void testStudioChainReenabledClean()
{
    std::printf ("Studio chain re-enabled after a bypass:\n");
    constexpr double sr = 44100.0;
    PianoEngine e; e.prepare (sr, 2, kBlock);
    auto p = defaults();
    p.studioChain = true;
    e.setParams (p);

    e.noteOn (48, 1.0f);
    render (e, sr, 0.3);            // the chain is working on a loud note

    p.studioChain = false;
    e.setParams (p);
    render (e, sr, 0.1);            // bypassed mid-note
    e.noteOff (48);
    const auto silence = render (e, sr, 12.0);   // the note and its reverb die away
    const double quiet = tailRms (silence, 0.02);

    p.studioChain = true;
    e.setParams (p);
    const auto back = render (e, sr, 0.1);
    const double after = regionRms (back, 0, back.getNumSamples());

    check (quiet < 1.0e-5, "the piano has gone silent while bypassed (" + std::to_string (quiet) + ")");
    check (after < 1.0e-4, "switching the chain back on adds no sound of its own (" + std::to_string (after) + ")");
}

int main()
{
    std::printf ("PianoEngine unit tests\n======================\n");

    testNoteProducesOutput();
    testReleaseDampsFast();
    testSustainHoldsTail();
    testSustainReleaseDamps();
    testMonoSums();
    testPerspectiveSwap();
    testPolyphonyBounded();
    testParameterSmoothing();
    testDynamicsDepth();
    testOutputLevelPublish();
    testSpectrumPublish();
    testFullCycleBounded();
    testSampleLibraryLayers();
    testDefaultLibrarySearch();
    testSampleSourceSwapSafety();
    testConcurrentLoadCoalescing();
    testStudioChainReenabledClean();

    std::printf ("======================\n%s\n",
                 failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
