#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "SampleLibrary.h"
#include <array>
#include <cmath>

/**
    PianoVoice — one polyphonic voice.

    A single class covers both sound sources so the envelope/sustain/cull logic
    is shared verbatim:

      * Synthesized (default): 8 inharmonic sine partials, generated with a
        recursive complex-phasor oscillator (no per-sample std::sin), plus a
        short velocity-scaled hammer-noise transient at onset.
      * Sampled: if a SampleSource covers the note, the voice reads pitch-shifted
        PCM from it instead. The amplitude envelope still multiplies the output.

    Amplitude envelope (the design's piano model, per-sample exp decay):
        key held               -> k = 0.45 / s
        released, sustain on   -> k = 0.70 / s   (rings out)
        released, sustain off  -> k = 7.50 / s   (damps fast)
    A short linear attack avoids onset clicks; the voice frees itself (becomes
    Idle) once amplitude falls below kCullLevel.

    Header-only and GUI-free so the engine stays headless-testable.
*/
class PianoVoice
{
public:
    static constexpr int   kNumPartials = 8;
    static constexpr float kCullLevel   = 0.012f;

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        state = State::Idle;
        note = -1;
        amp = 0.0f;
        keyDown = false;
        ageSamples = 0;
        usingSample = false;
        rng = 0x9e3779b9u;
    }

    bool  isActive()    const noexcept { return state != State::Idle; }
    bool  isReleasing() const noexcept { return state != State::Idle && ! keyDown; }
    int   currentNote() const noexcept { return note; }
    float currentAmp()  const noexcept { return amp; }
    int   age()         const noexcept { return ageSamples; }

    /** Begin a note. `velocity01` 0..1; `dynamicsDepth` shapes velocity->level;
        `brightOnset` (from tone) tilts partial brightness; `src` (or nullptr)
        selects sampled vs synth playback. */
    void start (int midiNote, float velocity01, float dynamicsDepth,
                float brightOnset, bool sustainNow, const SampleSource* src) noexcept
    {
        note       = midiNote;
        keyDown    = true;
        sustainHeld = sustainNow;
        ageSamples = 0;
        amp        = 0.0f;
        state      = State::Attack;

        const float v   = juce::jlimit (0.0f, 1.0f, velocity01);
        const float lin = v, curved = v * v;
        peak = (lin + dynamicsDepth * (curved - lin)) * 0.7f;   // dynamics curve depth
        attackInc = peak / juce::jmax (1.0f, (float) (kAttackSeconds * sr));

        // Equal-power pan from pitch: low notes left, high notes right.
        const float panPos = juce::jlimit (-0.35f, 0.35f, (float) (midiNote - 60) * 0.012f);
        const float angle  = (panPos + 1.0f) * (juce::MathConstants<float>::pi * 0.25f);
        panL = std::cos (angle);
        panR = std::sin (angle);

        // Hammer transient (a few ms of noise) scaled by velocity.
        hammerSamplesLeft = (int) (kHammerSeconds * sr);
        hammerLevel = 0.15f * v;

        const double f0 = midiToHz (midiNote);

        usingSample = (src != nullptr && src->hasNote (midiNote));
        if (usingSample)
        {
            sampleRoot   = src->rootNoteFor (midiNote);
            samplePos    = 0.0;
            const double rootHz = midiToHz (sampleRoot);
            sampleRatio  = (f0 / rootHz) * (src->sourceSampleRate() / sr);
        }
        else
        {
            // Inharmonic partial series: f_n = f0 * n * sqrt(1 + B n^2).
            const double B = 0.0004;
            double ampSum = 0.0;
            for (int n = 0; n < kNumPartials; ++n)
            {
                const double k = (double) (n + 1);
                const double fn = f0 * k * std::sqrt (1.0 + B * k * k);
                if (fn >= 0.45 * sr)        // above Nyquist guard -> silent partial
                {
                    partialAmp[(size_t) n] = 0.0f;
                    cosStep[(size_t) n] = 1.0f; sinStep[(size_t) n] = 0.0f;
                }
                else
                {
                    const double w = juce::MathConstants<double>::twoPi * fn / sr;
                    cosStep[(size_t) n] = (float) std::cos (w);
                    sinStep[(size_t) n] = (float) std::sin (w);

                    float a = (float) (1.0 / std::pow (k, 1.2));        // spectral rolloff
                    a *= 1.0f + (brightOnset - 1.0f) * (float) n / (float) (kNumPartials - 1); // tone tilt
                    partialAmp[(size_t) n] = juce::jmax (0.0f, a);
                    ampSum += partialAmp[(size_t) n];
                }
                cosPh[(size_t) n] = 1.0f;   // phase starts at 0 -> output (sin) starts at 0: no click
                sinPh[(size_t) n] = 0.0f;
            }
            const float norm = ampSum > 0.0f ? 1.0f / (float) ampSum : 1.0f;
            for (auto& a : partialAmp) a *= norm;     // sum of partial amps == 1 -> bounded output
        }
    }

    void release() noexcept { keyDown = false; }
    void setSustain (bool held) noexcept { sustainHeld = held; }

    /** Renders this voice additively into a stereo pair. Returns false once the
        voice has gone Idle (caller may stop summing it). */
    bool renderAdd (float* left, float* right, int numSamples, const SampleSource* src) noexcept
    {
        if (state == State::Idle) return false;

        const float k = keyDown ? 0.45f : (sustainHeld ? 0.70f : 7.5f);
        const float decay = std::exp (-k / (float) sr);

        for (int i = 0; i < numSamples; ++i)
        {
            if (state == State::Attack)
            {
                amp += attackInc;
                if (amp >= peak) { amp = peak; state = State::Sounding; }
            }
            else
            {
                amp *= decay;
                if (amp < kCullLevel) { reset(); return false; }
            }

            float s;
            if (usingSample)
            {
                s = src != nullptr ? src->read (sampleRoot, samplePos, 0) : 0.0f;
                samplePos += sampleRatio;
                if (samplePos >= (double) (src != nullptr ? src->lengthSamples (sampleRoot) - 1 : 0))
                {
                    reset();
                    return false;
                }
            }
            else
            {
                float acc = 0.0f;
                for (int n = 0; n < kNumPartials; ++n)
                {
                    // Recursive rotation: advance the phasor by its per-sample angle.
                    const float c = cosPh[(size_t) n], sn = sinPh[(size_t) n];
                    const float cs = cosStep[(size_t) n], ss = sinStep[(size_t) n];
                    cosPh[(size_t) n] = c * cs - sn * ss;
                    sinPh[(size_t) n] = sn * cs + c * ss;
                    acc += partialAmp[(size_t) n] * sinPh[(size_t) n];
                }
                s = acc;
            }

            // Hammer-noise transient, only over the first few ms.
            if (hammerSamplesLeft > 0)
            {
                const float env = (float) hammerSamplesLeft / (float) juce::jmax (1, (int) (kHammerSeconds * sr));
                s += whiteNoise() * hammerLevel * env * env;
                --hammerSamplesLeft;
            }

            const float out = s * amp;
            left[i]  += out * panL;
            right[i] += out * panR;
            ++ageSamples;
        }

        // Keep the recursive oscillators on the unit circle (drift correction).
        if (! usingSample)
            for (int n = 0; n < kNumPartials; ++n)
            {
                const float m = cosPh[(size_t) n] * cosPh[(size_t) n] + sinPh[(size_t) n] * sinPh[(size_t) n];
                if (m > 0.0f)
                {
                    const float inv = 1.0f / std::sqrt (m);
                    cosPh[(size_t) n] *= inv;
                    sinPh[(size_t) n] *= inv;
                }
            }

        return true;
    }

private:
    enum class State { Idle, Attack, Sounding };

    static double midiToHz (int n) noexcept
    {
        return 440.0 * std::pow (2.0, (double) (n - 69) / 12.0);
    }

    float whiteNoise() noexcept
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;   // xorshift32
        return (float) ((int) rng) / 2147483648.0f;
    }

    static constexpr double kAttackSeconds = 0.004;
    static constexpr double kHammerSeconds = 0.004;

    double sr = 44100.0;
    State  state = State::Idle;
    int    note = -1;
    bool   keyDown = false;
    bool   sustainHeld = false;
    int    ageSamples = 0;

    float  amp = 0.0f, peak = 0.0f, attackInc = 0.0f;
    float  panL = 0.707f, panR = 0.707f;

    int    hammerSamplesLeft = 0;
    float  hammerLevel = 0.0f;
    juce::uint32 rng = 0x9e3779b9u;

    // Synth partials.
    std::array<float, kNumPartials> partialAmp { };
    std::array<float, kNumPartials> cosStep { }, sinStep { };
    std::array<float, kNumPartials> cosPh { }, sinPh { };

    // Sample playback.
    bool   usingSample = false;
    int    sampleRoot = -1;
    double samplePos = 0.0;
    double sampleRatio = 1.0;
};
