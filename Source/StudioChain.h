#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>

/**
    StudioChain — the post-processing rack the user built around this plugin in
    Ableton, reproduced inside it so the piano sounds that way from the start.

    The settings were not read out of the .adg: the chain is three commercial
    FabFilter plugins whose state is proprietary binary, and a misparse would
    silently give the wrong curve. They were MEASURED instead, by loading each
    plugin with the exact state Ableton had saved and sweeping it:

        Piano -> Utility -7.0 dB -> Pro-C 2 -> Pro-Q 4 -> Pro-Q 4 -> Utility 0 dB

    Compressor (FabFilter Pro-C 2), from its static curve at 1 kHz and a
    -40 -> -6 dBFS step:
        threshold  ~-17 dBFS      ratio ~4:1 (output slope 0.246)
        knee        wide/soft, gain reduction starts around -26 dBFS
        attack      very fast (~3 dB overshoot, caught immediately)
        release     ~150 ms       makeup +2.83 dB

    EQ (two Pro-Q 4 instances), combined magnitude response:
        24 dB/oct high-pass around 130 Hz  (-5.8 dB at 112 Hz, flat by 175 Hz)
        a broad, shallow scoop of about -1 dB across 200 Hz - 1.2 kHz
        a large high shelf reaching +16.3 dB, half gain near 3.2 kHz

    The filter values below were fitted numerically to that measured curve
    (coordinate descent over corner frequencies, gains and Qs): mean error
    0.29 dB above 60 Hz, worst 1.5 dB in the shelf's transition, where a single
    shelf cannot quite follow the two stacked EQs.

    The chain sits after the piano's own voicing (mic blend, reverb, tone) and
    before the master limiter, which is where it sat in the Ableton rack.
*/
class StudioChain
{
public:
    // ---- measured constants -------------------------------------------------

    /** Their Utility trimmed -7.0 dB before the compressor. That trim was set
        against the plugin's older, hotter output; the level has since dropped by
        about 3.5 dB (peak), so trimming the full -7 dB again would under-drive
        the compressor and lose the sound it was set up to produce. The
        difference is compensated here so the compressor is hit as hard as it was
        in their session. */
    static constexpr float kInputTrimDb   = -3.5f;

    static constexpr float kThresholdDb   = -17.0f;
    static constexpr float kRatio         = 4.0f;
    static constexpr float kKneeDb        = 18.0f;
    static constexpr double kAttackSecs   = 0.002;
    static constexpr double kReleaseSecs  = 0.150;
    static constexpr float kMakeupDb      = 2.83f;

    static constexpr float kHighPassHz    = 126.0f;
    static constexpr float kScoopHz       = 525.0f;
    static constexpr float kScoopGainDb   = -1.30f;
    static constexpr float kScoopQ        = 0.60f;
    static constexpr float kShelfHz       = 3150.0f;
    static constexpr float kShelfGainDb   = 16.30f;
    static constexpr float kShelfQ        = 0.65f;

    void prepare (double sampleRate)
    {
        sr = sampleRate;

        // 24 dB/oct high-pass = two Butterworth sections.
        const auto hp1 = juce::IIRCoefficients::makeHighPass (sr, kHighPassHz, 0.54119610f);
        const auto hp2 = juce::IIRCoefficients::makeHighPass (sr, kHighPassHz, 1.30656296f);
        const auto scoop = juce::IIRCoefficients::makePeakFilter (sr, kScoopHz, kScoopQ, dbToGain (kScoopGainDb));
        const auto shelf = juce::IIRCoefficients::makeHighShelf (sr, kShelfHz, kShelfQ, dbToGain (kShelfGainDb));

        for (int c = 0; c < 2; ++c)
        {
            hpA[c].setCoefficients (hp1);
            hpB[c].setCoefficients (hp2);
            peak[c].setCoefficients (scoop);
            high[c].setCoefficients (shelf);
        }

        attackCoef  = 1.0f - (float) std::exp (-1.0 / (kAttackSecs  * sr));
        releaseCoef = 1.0f - (float) std::exp (-1.0 / (kReleaseSecs * sr));

        reset();
    }

    void reset() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            hpA[c].reset(); hpB[c].reset(); peak[c].reset(); high[c].reset();
        }
        envDb = 0.0f;
    }

    /** Current gain reduction in dB (negative), for metering. */
    float gainReductionDb() const noexcept { return -envDb; }

    void process (float* left, float* right, int numSamples) noexcept
    {
        const float trim   = dbToGain (kInputTrimDb);
        const float makeup = dbToGain (kMakeupDb);

        for (int i = 0; i < numSamples; ++i)
        {
            float l = left[i] * trim;
            float r = right[i] * trim;

            // --- compressor: peak detector, linked across channels ------------
            const float detector = juce::jmax (std::abs (l), std::abs (r));
            const float inDb = 20.0f * std::log10 (juce::jmax (1.0e-7f, detector));

            // Soft knee: gain reduction eases in over kKneeDb centred on the
            // threshold, which is what the measured curve shows (reduction
            // begins about 9 dB below the threshold, not at it).
            const float over = inDb - kThresholdDb;
            const float slope = 1.0f - 1.0f / kRatio;
            float targetDb;

            if (over <= -kKneeDb * 0.5f)
                targetDb = 0.0f;
            else if (over >= kKneeDb * 0.5f)
                targetDb = slope * over;
            else
            {
                const float x = over + kKneeDb * 0.5f;
                targetDb = slope * x * x / (2.0f * kKneeDb);
            }

            envDb += (targetDb > envDb ? attackCoef : releaseCoef) * (targetDb - envDb);

            const float compGain = dbToGain (-envDb) * makeup;
            l *= compGain;
            r *= compGain;

            // --- EQ ----------------------------------------------------------
            l = high[0].processSingleSampleRaw (peak[0].processSingleSampleRaw (
                    hpB[0].processSingleSampleRaw (hpA[0].processSingleSampleRaw (l))));
            r = high[1].processSingleSampleRaw (peak[1].processSingleSampleRaw (
                    hpB[1].processSingleSampleRaw (hpA[1].processSingleSampleRaw (r))));

            left[i]  = l;
            right[i] = r;
        }
    }

private:
    static float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }

    double sr = 44100.0;
    juce::IIRFilter hpA[2], hpB[2], peak[2], high[2];
    float envDb = 0.0f;
    float attackCoef = 1.0f, releaseCoef = 1.0f;
};
