/*
    Unit tests for PianoEngine.

    Headless and framework-free (plain asserts), so they run identically on
    Windows, macOS, and Linux CI without a display. Only juce_audio_basics +
    juce_dsp are needed; no GUI / audio-device modules.

    Exit code 0 = all passed, non-zero = failure (picked up by CTest).
*/

#include "PianoEngine.h"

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

    std::printf ("======================\n%s\n",
                 failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
