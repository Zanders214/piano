#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "PianoVoice.h"
#include "SampleLibrary.h"
#include "StudioChain.h"
#include "RtSafety.h"
#include <atomic>
#include <array>
#include <cmath>

/**
    PianoEngine

    The polyphonic synthesis/sampling core, deliberately free of any host/plugin
    or GUI plumbing so it can be unit-tested headless and reused on its own
    (mirrors TapeStopEngine's design).

    Signal flow per block:
        active voices -> note-panned stereo "dry" bus (+ pedal/key noise)
        -> mic blend  (stereo width + level derived from the 3 mic knobs)
        -> reverb     (shared; size/wet from the reverb knob + room-mic bias)
        -> tone tilt  (high-shelf brightness from the tone knob)
        -> mono sum   (optional)
        -> perspective swap (optional L/R flip)
        -> output     + publish UI telemetry (level, per-note amps, FFT bins)

    Every parameter is smoothed so preset jumps glide instead of clicking. All
    buffers/voices are allocated in prepare(); process() makes no allocations and
    is noexcept. Live UI state is published once per block through std::atomic
    (read lock-free by the editor's 60 Hz timer).
*/
class PianoEngine
{
public:
    enum class Perspective { Player, Audience };

    struct Params
    {
        float reverb = 0.55f, tone = 0.60f, dynamics = 0.70f;
        float pedalNoise = 0.35f, keyNoise = 0.25f;
        float micClose = 0.35f, micMain = 0.85f, micRoom = 0.45f;
        bool  mono = false;
        bool  studioChain = true;      // the measured Ableton rack; on by default
        Perspective perspective = Perspective::Player;
    };

    static constexpr int kMaxVoices = 48;
    static constexpr int kNumBins   = 40;
    // The band the spectrum bins cover, log-spaced (the editor's meter axis reads these).
    static constexpr double kSpectrumLoHz = 30.0;
    static constexpr double kSpectrumHiHz = 12000.0;

    // Per-mic stereo-width weights. Shared with the editor (which shows the
    // derived width) so the two can never drift apart.
    static constexpr float kWClose = 0.18f, kWMain = 0.62f, kWRoom = 1.0f;

    /** The 0..1 stereo width the mic blend produces — also what the UI displays. */
    static float stereoWidth (float c, float m, float r) noexcept
    {
        const float s = c + m + r;
        return s > 1.0e-4f ? (c * kWClose + m * kWMain + r * kWRoom) / s : 0.5f;
    }

    PianoEngine()
    {
        for (int i = 0; i < kFftSize; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (kFftSize - 1));

        for (auto& a : noteLevels) a.store (0.0f, std::memory_order_relaxed);
        for (auto& a : spectrum)   a.store (0.0f, std::memory_order_relaxed);
    }

    void prepare (double sampleRate, int numChannels, int maxBlockSize)
    {
        sr = sampleRate;
        numOut = juce::jmax (1, numChannels);

        // Distinct seed per voice: voices must not draw identical phase/noise
        // sequences, or they re-align and sum coherently.
        {
            juce::uint32 i = 0;
            for (auto& v : voices) v.prepare (sampleRate, 0x9e3779b9u + (i++) * 2654435761u);
        }

        const double ramp = 0.04;   // 40 ms parameter glide
        smReverb.reset (sr, ramp);   smTone.reset (sr, ramp);
        smMicClose.reset (sr, ramp); smMicMain.reset (sr, ramp); smMicRoom.reset (sr, ramp);
        smMono.reset (sr, 0.02);

        smReverb.setCurrentAndTargetValue (0.55f);
        smTone.setCurrentAndTargetValue (0.60f);
        smMicClose.setCurrentAndTargetValue (0.35f);
        smMicMain.setCurrentAndTargetValue (0.85f);
        smMicRoom.setCurrentAndTargetValue (0.45f);
        smMono.setCurrentAndTargetValue (0.0f);

        dryBus.setSize (2, juce::jmax (1, maxBlockSize));
        reverb.setSampleRate (sr);
        reverb.reset();
        toneL.reset(); toneR.reset();
        studio.prepare (sr);

        limiterGain = 1.0f;
        blockMinLimGain = 1.0f;
        minLimiterGain.store (1.0f, std::memory_order_relaxed);
        limAttack  = 1.0f - (float) std::exp (-1.0 / (kLimitAttackSecs  * sr));
        limRelease = 1.0f - (float) std::exp (-1.0 / (kLimitReleaseSecs * sr));

        pedalNoiseTotal = juce::jmax (1, (int) (0.040 * sr));
        keyNoiseTotal   = juce::jmax (1, (int) (0.015 * sr));
        pedalNoiseLeft = keyNoiseLeft = 0;
        pedLpL = pedLpR = keyLpL = keyLpR = 0.0f;

        fifoIndex = 0;
        outLevelDb.store (-100.0f, std::memory_order_relaxed);
        oldSourceInUse.store (false, std::memory_order_release);
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices) v.reset();
        reverb.reset();
        toneL.reset(); toneR.reset();
        studio.reset();
        for (auto& a : noteLevels) a.store (0.0f, std::memory_order_relaxed);
    }

    // ---- control events (audio thread, from processBlock) --------------------
    void noteOn (int midiNote, float velocity01) noexcept
    {
        // A re-struck key stops its own string first: a real hammer hits the
        // string that is already vibrating, it does not add a second copy of
        // the note. (Short ramp, not a hard stop, so it cannot click.)
        for (auto& v : voices)
            if (v.isActive() && v.currentNote() == midiNote)
                v.fadeOutNow (kRetriggerFade);

        auto& v = allocateVoice();
        const float bright = juce::jmap (curTone, 0.0f, 1.0f, 0.6f, 1.4f);
        v.start (midiNote, velocity01, curDynamics, bright, sustainHeld, sampleSource.load (std::memory_order_relaxed));
    }

    void noteOff (int midiNote) noexcept
    {
        for (auto& v : voices)
            if (v.isActive() && v.currentNote() == midiNote)
                v.release();
        triggerKeyNoise();
    }

    void setSustain (bool held) noexcept
    {
        if (held != sustainHeld)
            triggerPedalNoise();
        sustainHeld = held;
        for (auto& v : voices)
            v.setSustain (held);
    }

    void allNotesOff() noexcept
    {
        for (auto& v : voices)
            if (v.isActive())
                v.release();
    }

    void setParams (const Params& p) noexcept
    {
        smReverb.setTargetValue (p.reverb);
        smTone.setTargetValue (p.tone);
        smMicClose.setTargetValue (p.micClose);
        smMicMain.setTargetValue (p.micMain);
        smMicRoom.setTargetValue (p.micRoom);
        smMono.setTargetValue (p.mono ? 1.0f : 0.0f);
        studioChainOn.store (p.studioChain, std::memory_order_relaxed);
        curTone     = p.tone;
        curDynamics = p.dynamics;
        curPedalNoise = p.pedalNoise;
        curKeyNoise = p.keyNoise;
        perspective = p.perspective;
    }

    void setSampleSource (const SampleSource* src) noexcept
    {
        sampleSource.store (src, std::memory_order_release);
    }

    // ---- reclamation handshake (read from the loader thread) ------------------
    // The audio thread holds only a raw sample-source pointer, so a library can
    // only be freed once we know no callback is still reading it. A timeout
    // cannot establish that — a block already in flight can outlast any delay,
    // and a suspended audio thread never finishes at all — so the engine
    // publishes what the loader actually needs to know instead.

    /** Blocks completed since the engine was prepared. */
    juce::uint64 blocksRendered() const noexcept
    {
        return blockCount.load (std::memory_order_acquire);
    }

    /** True if any sounding voice still reads a source other than the current
        one. While this holds, the previous library must stay alive. */
    bool retiredSourceInUse() const noexcept
    {
        return oldSourceInUse.load (std::memory_order_acquire);
    }

    // ---- audio ---------------------------------------------------------------
    /** Renders one block into `buffer` (cleared by the caller).

        Runs on the audio thread, so it must never allocate, lock or syscall.
        PIANO_RT_NONBLOCKING marks it [[clang::nonblocking]] under the RTSan
        build, which enforces exactly that (no-op everywhere else). All buffers
        are allocated up front in prepare(). */
    void process (juce::AudioBuffer<float>& buffer) noexcept PIANO_RT_NONBLOCKING
    {
        const int n = buffer.getNumSamples();
        if (n > dryBus.getNumSamples())
            return;   // block bigger than prepared; should not happen

        float* dryL = dryBus.getWritePointer (0);
        float* dryR = dryBus.getWritePointer (1);
        juce::FloatVectorOperations::clear (dryL, n);
        juce::FloatVectorOperations::clear (dryR, n);

        const auto* src = sampleSource.load (std::memory_order_acquire);

        // 0) Retire any voice still playing a library that is no longer current.
        // A region index only means something to the library it came from, so
        // such a voice must not be re-pointed at the new one. It keeps playing
        // its own (still-alive) source as it fades, so the switch doesn't click.
        // Comparing per voice rather than tracking "the source changed" matters:
        // the latter also fires on the first block after a library is installed,
        // which would retire the notes that had just been started on it.
        for (auto& v : voices)
            if (v.isActive() && v.usesSamples() && v.source() != src)
                v.fadeOutNow (kSourceSwapFade);

        // 1) Sum the voices (each pans itself).
        for (auto& v : voices)
            if (v.isActive())
                v.renderAdd (dryL, dryR, n);

        // 2) Pedal / key mechanical noise (subtle).
        renderNoise (dryL, dryR, n);

        // 3) Mic blend: stereo width + overall level from the three knobs.
        for (int i = 0; i < n; ++i)
        {
            const float gC = smMicClose.getNextValue();
            const float gM = smMicMain.getNextValue();
            const float gR = smMicRoom.getNextValue();
            const float micSum = gC + gM + gR;
            const float w = micSum > 1.0e-4f ? (gC * kWClose + gM * kWMain + gR * kWRoom) / micSum : 0.5f;
            const float level = juce::jlimit (0.0f, 1.2f, micSum * 0.55f);

            const float mid  = 0.5f * (dryL[i] + dryR[i]);
            const float side = 0.5f * (dryL[i] - dryR[i]);
            dryL[i] = (mid + w * side) * level;
            dryR[i] = (mid - w * side) * level;
        }

        // 4) Reverb (shared); more room/main mic -> wetter.
        const float rev = smReverb.skip (n);
        {
            const float micSum = smMicClose.getCurrentValue() + smMicMain.getCurrentValue() + smMicRoom.getCurrentValue();
            const float roomBias = micSum > 1.0e-4f
                                     ? (smMicMain.getCurrentValue() * 0.4f + smMicRoom.getCurrentValue() * 1.0f) / micSum
                                     : 0.5f;
            juce::Reverb::Parameters rp;
            rp.roomSize  = juce::jmap (rev, 0.25f, 0.92f);
            rp.damping   = 0.4f;
            rp.wetLevel  = rev * (0.2f + 0.8f * roomBias);
            rp.dryLevel  = 1.0f - 0.3f * rev;
            rp.width     = 1.0f;
            rp.freezeMode = 0.0f;
            reverb.setParameters (rp);
            reverb.processStereo (dryL, dryR, n);
        }

        // 5) Tone tilt: high-shelf brightness.
        const float tone = smTone.skip (n);
        {
            const float gain = std::pow (2.0f, (tone - 0.5f) * 2.0f);   // 0.5x .. 2x
            const auto coeffs = juce::IIRCoefficients::makeHighShelf (sr, 2000.0, 0.7071, gain);
            toneL.setCoefficients (coeffs);
            toneR.setCoefficients (coeffs);
            toneL.processSamples (dryL, n);
            toneR.processSamples (dryR, n);
        }

        // 6) Mono + perspective, the studio chain, then the host buffer.
        const float monoAmt = smMono.skip (n);
        const bool  flip = (perspective == Perspective::Audience);

        // The rack the user built around this plugin sat after the piano's own
        // voicing and before anything protecting the output, so it goes here.
        // It reads and writes dryBus in place; the limiter still has the last word.
        // Read once, so a switch made mid-block takes effect at the next block.
        const bool chainOn = studioChainOn.load (std::memory_order_relaxed);

        // While the chain is bypassed it isn't run, so its filters and its
        // compressor still hold whatever was sounding when it was switched off.
        // Coming back on, it starts clean rather than playing that out.
        if (chainOn && ! studioWasOn)
            studio.reset();
        studioWasOn = chainOn;

        if (chainOn)
        {
            if (flip)
                for (int i = 0; i < n; ++i) std::swap (dryL[i], dryR[i]);

            if (monoAmt > 0.0f)
                for (int i = 0; i < n; ++i)
                {
                    const float m = 0.5f * (dryL[i] + dryR[i]);
                    dryL[i] += monoAmt * (m - dryL[i]);
                    dryR[i] += monoAmt * (m - dryR[i]);
                }

            studio.process (dryL, dryR, n);
        }

        float* out0 = buffer.getWritePointer (0);
        float* out1 = numOut > 1 ? buffer.getWritePointer (1) : nullptr;

        double sumSq = 0.0;
        for (int i = 0; i < n; ++i)
        {
            float l = dryL[i], r = dryR[i];

            if (! chainOn)
            {
                const float m = 0.5f * (l + r);
                l = l + monoAmt * (m - l);
                r = r + monoAmt * (m - r);
                if (flip) std::swap (l, r);
            }

            // Peak limiter: ride the gain instead of bending the waveform. A
            // per-sample waveshaper turns a dense chord into harmonic distortion;
            // a smoothed gain keeps the shape and simply makes it quieter. Linked
            // across channels so the stereo image doesn't shift when it engages.
            l *= kMasterGain;
            r *= kMasterGain;

            const float peak   = juce::jmax (std::abs (l), std::abs (r));
            const float target = peak > kLimitThreshold ? kLimitThreshold / peak : 1.0f;
            limiterGain += (target < limiterGain ? limAttack : limRelease) * (target - limiterGain);
            blockMinLimGain = juce::jmin (blockMinLimGain, limiterGain);

            l *= limiterGain;
            r *= limiterGain;

            // Safety net for the limiter's attack overshoot. Linear below its
            // threshold, so in normal playing it does nothing at all.
            l = softClip (l);
            r = softClip (r);

            if (out1 != nullptr) { out0[i] = l; out1[i] = r; }
            else                   out0[i] = 0.5f * (l + r);

            const float mono = 0.5f * (l + r);
            sumSq += (double) mono * (double) mono;
            pushFft (mono);
        }

        // 7) Publish telemetry, and tell the loader whether any voice is still
        // reading a library that has since been replaced.
        publishLevels();
        publishOutput (sumSq, n);

        minLimiterGain.store (blockMinLimGain, std::memory_order_relaxed);
        blockMinLimGain = 1.0f;

        bool stillOnOldSource = false;
        for (const auto& v : voices)
            if (v.isActive() && v.usesSamples() && v.source() != src)
            {
                stillOnOldSource = true;
                break;
            }

        oldSourceInUse.store (stillOnOldSource, std::memory_order_release);
        blockCount.fetch_add (1, std::memory_order_release);
    }

    // ---- live UI state (read from the message thread) ------------------------
    float getOutputLevelDb() const noexcept { return outLevelDb.load (std::memory_order_relaxed); }

    /** Limiter gain reduction over the last block, in dB (0 = not engaged, i.e.
        the signal passed through untouched). */
    float getLimiterReductionDb() const noexcept
    {
        const float g = minLimiterGain.load (std::memory_order_relaxed);
        return g >= 1.0f ? 0.0f : 20.0f * std::log10 (juce::jmax (1.0e-6f, g));
    }
    float getNoteLevel (int midiNote) const noexcept
    {
        return (midiNote >= 0 && midiNote < 128) ? noteLevels[(size_t) midiNote].load (std::memory_order_relaxed) : 0.0f;
    }
    void copySpectrum (float* dest, int numBins) const noexcept
    {
        const int c = juce::jmin (numBins, kNumBins);
        for (int i = 0; i < c; ++i)
            dest[i] = spectrum[(size_t) i].load (std::memory_order_relaxed);
    }
    int activeVoiceCount() const noexcept
    {
        int c = 0;
        for (const auto& v : voices) if (v.isActive()) ++c;
        return c;
    }
    bool getSustainHeld() const noexcept { return sustainHeld; }

    /** Studio-chain compressor gain reduction, in dB (0 = not compressing). */
    float getStudioGainReductionDb() const noexcept { return studio.gainReductionDb(); }

private:
    PianoVoice& allocateVoice() noexcept
    {
        for (auto& v : voices)
            if (! v.isActive())
                return v;

        // Nothing free: steal the quietest voice whose key is already up, and
        // only fall back to cutting off a held note if every key is still down.
        PianoVoice* best = nullptr;
        for (auto& v : voices)
            if (v.isReleasing() && (best == nullptr || v.currentAmp() < best->currentAmp()))
                best = &v;

        if (best == nullptr)
            for (auto& v : voices)
                if (best == nullptr || v.currentAmp() < best->currentAmp())
                    best = &v;

        return *best;
    }

    void triggerPedalNoise() noexcept { pedalNoiseLeft = pedalNoiseTotal; }
    void triggerKeyNoise()   noexcept { keyNoiseLeft   = keyNoiseTotal; }

    /** Envelope for a mechanical-noise burst: a ~1 ms ramp in, then an
        exponential fall. The ramp matters — a noise burst that starts at full
        amplitude is a step discontinuity, i.e. an audible click on every single
        key release and pedal move. */
    static float burstEnv (int left, int total) noexcept
    {
        const float p = 1.0f - (float) left / (float) juce::jmax (1, total);   // 0 -> 1
        const float a = juce::jmin (1.0f, p * 12.0f);
        return a * a * (3.0f - 2.0f * a) * std::exp (-4.0f * p);
    }

    void renderNoise (float* l, float* r, int n) noexcept
    {
        if (pedalNoiseLeft <= 0 && keyNoiseLeft <= 0) return;

        for (int i = 0; i < n; ++i)
        {
            float sL = 0.0f, sR = 0.0f;

            if (pedalNoiseLeft > 0)
            {
                const float e = burstEnv (pedalNoiseLeft, pedalNoiseTotal) * curPedalNoise * 0.12f;
                // Lowpassed: felt and wood thud, not a tick. Independent noise
                // per side so the burst has width instead of a hard centre.
                pedLpL += kPedalLpCoef * (noise() - pedLpL);
                pedLpR += kPedalLpCoef * (noise() - pedLpR);
                sL += pedLpL * e; sR += pedLpR * e;
                --pedalNoiseLeft;
            }

            if (keyNoiseLeft > 0)
            {
                const float e = burstEnv (keyNoiseLeft, keyNoiseTotal) * curKeyNoise * 0.07f;
                keyLpL += kKeyLpCoef * (noise() - keyLpL);
                keyLpR += kKeyLpCoef * (noise() - keyLpR);
                sL += keyLpL * e; sR += keyLpR * e;
                --keyNoiseLeft;
            }

            l[i] += sL; r[i] += sR;
        }
    }

    float noise() noexcept
    {
        noiseRng ^= noiseRng << 13; noiseRng ^= noiseRng >> 17; noiseRng ^= noiseRng << 5;
        return (float) ((int) noiseRng) / 2147483648.0f;
    }

    void publishLevels() noexcept
    {
        float scratch[128] = { };
        for (auto& v : voices)
            if (v.isActive())
            {
                const int nt = v.currentNote();
                if (nt >= 0 && nt < 128)
                    scratch[nt] = juce::jmax (scratch[nt], v.currentAmp());
            }
        for (int i = 0; i < 128; ++i)
            noteLevels[(size_t) i].store (scratch[i], std::memory_order_relaxed);
    }

    void publishOutput (double sumSq, int n) noexcept
    {
        const float rms = n > 0 ? std::sqrt ((float) (sumSq / (double) n)) : 0.0f;
        float db = juce::Decibels::gainToDecibels (rms, -100.0f);
        db = juce::jlimit (-42.0f, 0.0f, db);
        // Fast attack, slow release for a readable meter.
        const float prev = outLevelDb.load (std::memory_order_relaxed);
        const float smoothed = db > prev ? db : prev + (db - prev) * 0.2f;
        outLevelDb.store (smoothed, std::memory_order_relaxed);
    }

    void pushFft (float mono) noexcept
    {
        fifo[(size_t) fifoIndex] = mono;
        if (++fifoIndex >= kFftSize)
        {
            fifoIndex = 0;
            for (int i = 0; i < kFftSize; ++i)
                fftData[(size_t) i] = fifo[(size_t) i] * window[(size_t) i];
            std::fill (fftData.begin() + kFftSize, fftData.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (fftData.data());
            binSpectrum();
        }
    }

    void binSpectrum() noexcept
    {
        const double fLo = kSpectrumLoHz, fHi = kSpectrumHiHz;
        const double binHz = sr / (double) kFftSize;
        for (int k = 0; k < kNumBins; ++k)
        {
            const double e0 = fLo * std::pow (fHi / fLo, (double) k / (double) kNumBins);
            const double e1 = fLo * std::pow (fHi / fLo, (double) (k + 1) / (double) kNumBins);
            const int b0 = juce::jlimit (1, kFftSize / 2, (int) (e0 / binHz));
            const int b1 = juce::jlimit (b0 + 1, kFftSize / 2, (int) (e1 / binHz) + 1);

            float mag = 0.0f;
            for (int b = b0; b < b1; ++b)
                mag = juce::jmax (mag, fftData[(size_t) b]);

            const float normMag = mag * (2.0f / (float) kFftSize);
            const float db = juce::Decibels::gainToDecibels (normMag, -100.0f);
            const float v = juce::jlimit (0.0f, 1.0f, (db + 72.0f) / 72.0f);

            const float prev = spectrum[(size_t) k].load (std::memory_order_relaxed);
            spectrum[(size_t) k].store (juce::jmax (v, prev * 0.85f), std::memory_order_relaxed);   // fast rise, slow fall
        }
    }

    /** Catches genuine overs without touching anything below the threshold.

        A bare tanh() is nonlinear *everywhere* — at -6 dBFS it already bends the
        waveform by half a dB, and the odd harmonics that produces read as grit on
        a piano. This is exactly linear up to kClipCeiling and only curves above
        it, so ordinary playing passes through untouched and a dense fortissimo
        chord is rounded off instead of clipped. */
    static float softClip (float x) noexcept
    {
        const float a = std::abs (x);
        if (a <= kClipThreshold) return x;

        const float over    = (a - kClipThreshold) / kClipRange;
        const float shaped  = kClipThreshold + kClipRange * std::tanh (over);
        return x < 0.0f ? -shaped : shaped;
    }

    static constexpr float  kMasterGain     = 1.0f;
    static constexpr float  kClipThreshold  = 0.92f;   // safety net only
    static constexpr float  kClipRange      = 1.0f - kClipThreshold;

    static constexpr float  kLimitThreshold   = 0.85f;   // -1.4 dBFS
    static constexpr double kLimitAttackSecs  = 0.003;
    static constexpr double kLimitReleaseSecs = 0.15;
    static constexpr double kSourceSwapFade = 0.015;   // retiring a sampled voice

    static constexpr int kFftOrder = 10;
    static constexpr int kFftSize  = 1 << kFftOrder;

    double sr = 44100.0;
    int    numOut = 2;

    std::array<PianoVoice, kMaxVoices> voices;

    juce::SmoothedValue<float> smReverb, smTone, smMicClose, smMicMain, smMicRoom, smMono;
    float curTone = 0.6f, curDynamics = 0.7f, curPedalNoise = 0.35f, curKeyNoise = 0.25f;
    bool  sustainHeld = false;
    Perspective perspective = Perspective::Player;

    float limiterGain = 1.0f, limAttack = 1.0f, limRelease = 1.0f;
    float blockMinLimGain = 1.0f;
    std::atomic<float> minLimiterGain { 1.0f };

    juce::AudioBuffer<float> dryBus;
    juce::Reverb reverb;
    juce::IIRFilter toneL, toneR;
    StudioChain studio;
    std::atomic<bool> studioChainOn { true };
    bool studioWasOn = true;   // audio thread only: whether the chain ran last block

    static constexpr double kRetriggerFade = 0.012;   // re-struck key, seconds
    static constexpr float  kPedalLpCoef    = 0.20f;  // ~1.5 kHz one-pole @ 44.1k
    static constexpr float  kKeyLpCoef      = 0.35f;  // ~3 kHz

    int pedalNoiseLeft = 0, keyNoiseLeft = 0;
    int pedalNoiseTotal = 1764, keyNoiseTotal = 662;   // set in prepare()
    float pedLpL = 0.0f, pedLpR = 0.0f, keyLpL = 0.0f, keyLpR = 0.0f;
    juce::uint32 noiseRng = 0x1234abcdu;

    std::atomic<const SampleSource*> sampleSource { nullptr };
    std::atomic<juce::uint64> blockCount { 0 };
    std::atomic<bool> oldSourceInUse { false };

    // Published UI telemetry.
    std::atomic<float> outLevelDb { -100.0f };
    std::array<std::atomic<float>, 128> noteLevels;
    std::array<std::atomic<float>, kNumBins> spectrum;

    // FFT (audio-thread-private working buffers).
    juce::dsp::FFT fft { kFftOrder };
    std::array<float, kFftSize * 2> fftData { };
    std::array<float, kFftSize> fifo { };
    std::array<float, kFftSize> window { };
    int fifoIndex = 0;
};
