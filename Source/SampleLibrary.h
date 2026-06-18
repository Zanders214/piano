#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <vector>
#include <map>
#include <cstdlib>

/**
    SampleSource — the seam that lets a real recorded grand piano replace the
    built-in synthesized voice without touching the engine, processor, or editor.

    v1 ships a synthesized voice (see PianoVoice.h); if the user points the plugin
    at a folder of WAV samples, the processor builds a SampleLibrary (below) and
    hands the engine a `const SampleSource*`. Voices then read PCM from it instead
    of synthesizing, while the SAME amplitude/sustain envelope governs decay — so
    behaviour (sustain ring, fast damp, culling) is identical either way.

    Deliberately depends only on juce_audio_basics (AudioBuffer) — no file-format
    code — so the headless DSP tests can include the engine without linking
    juce_audio_formats. The actual folder→library decode lives in the processor.
*/
struct SampleSource
{
    virtual ~SampleSource() = default;

    /** True if some recorded sample can voice this MIDI note (directly or by
        pitch-shifting the nearest available root note). */
    virtual bool hasNote (int midiNote) const noexcept = 0;

    /** The root note whose recording should be pitch-shifted to play `midiNote`
        (the nearest available sample). Returns -1 if the library is empty. */
    virtual int rootNoteFor (int midiNote) const noexcept = 0;

    /** Length in frames of the recording stored for `rootNote`. */
    virtual int lengthSamples (int rootNote) const noexcept = 0;

    /** Linearly-interpolated read of `rootNote`'s recording at fractional frame
        `pos`, for the given channel (clamped to the recording's channel count).
        Returns 0 past the end. */
    virtual float read (int rootNote, double pos, int channel) const noexcept = 0;

    /** Sample rate the recordings were captured at (for the resample ratio). */
    virtual double sourceSampleRate() const noexcept = 0;
};

/**
    An immutable, fully in-memory set of per-note recordings implementing
    SampleSource. Built once (off the audio thread) and published to the engine
    via an atomic pointer swap; never mutated after construction, so the audio
    thread can read it lock-free.

    The folder→library loader (`loadFromFolder`) is DECLARED here but DEFINED in
    PluginProcessor.cpp, where juce_audio_formats is available — keeping this
    header (and therefore the engine and the tests) format-code-free.
*/
class SampleLibrary : public SampleSource
{
public:
    struct Note
    {
        int rootNote = -1;                 // MIDI note this recording was captured at
        juce::AudioBuffer<float> audio;    // the PCM (1 or 2 channels)
    };

    SampleLibrary() = default;

    explicit SampleLibrary (std::vector<Note> notesIn, double srcSampleRate, juce::String nameIn)
        : notes (std::move (notesIn)), srcSr (srcSampleRate), name (std::move (nameIn))
    {
        buildIndex();
    }

    bool   isEmpty()         const noexcept { return notes.empty(); }
    juce::String getName()   const          { return name; }

    bool hasNote (int) const noexcept override { return ! notes.empty(); }

    int rootNoteFor (int midiNote) const noexcept override
    {
        if (notes.empty()) return -1;
        int best = notes.front().rootNote, bestDist = std::abs (best - midiNote);
        for (const auto& n : notes)
        {
            const int d = std::abs (n.rootNote - midiNote);
            if (d < bestDist) { bestDist = d; best = n.rootNote; }
        }
        return best;
    }

    int lengthSamples (int rootNote) const noexcept override
    {
        if (const auto* n = find (rootNote)) return n->audio.getNumSamples();
        return 0;
    }

    float read (int rootNote, double pos, int channel) const noexcept override
    {
        const auto* n = find (rootNote);
        if (n == nullptr) return 0.0f;

        const auto& buf = n->audio;
        const int len = buf.getNumSamples();
        if (pos < 0.0 || pos >= (double) (len - 1)) return 0.0f;

        const int ch = juce::jlimit (0, buf.getNumChannels() - 1, channel);
        const int i0 = (int) pos;
        const float frac = (float) (pos - (double) i0);
        const float* d = buf.getReadPointer (ch);
        return d[i0] + frac * (d[i0 + 1] - d[i0]);
    }

    double sourceSampleRate() const noexcept override { return srcSr; }

    /** Decodes every WAV/AIFF in `folder` into a SampleLibrary, mapping each file
        to a root MIDI note parsed from its name (a MIDI number, or a note name
        such as "C4" / "A#3" / "Gb2"). Returns an empty library if nothing usable
        was found. Defined in PluginProcessor.cpp (needs juce_audio_formats). */
    static std::unique_ptr<SampleLibrary> loadFromFolder (const juce::File& folder);

private:
    const Note* find (int rootNote) const noexcept
    {
        const auto it = index.find (rootNote);
        return it != index.end() ? &notes[(size_t) it->second] : nullptr;
    }

    void buildIndex()
    {
        for (int i = 0; i < (int) notes.size(); ++i)
            index[notes[(size_t) i].rootNote] = i;
    }

    std::vector<Note> notes;
    std::map<int, int> index;   // rootNote -> index into notes
    double srcSr = 44100.0;
    juce::String name;
};
