#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <vector>
#include <array>
#include <map>
#include <atomic>
#include <cstdlib>

/**
    SampleSource — the seam that lets a real recorded grand piano replace the
    built-in synthesized voice without touching the engine, processor, or editor.

    A "region" is one recording: a single note captured at one velocity layer.
    A voice resolves a (note, velocity) pair to a region index once, at note-on,
    and then reads PCM from it. Velocity layers matter: a real piano's timbre
    changes with how hard it is struck, so a library with one recording per note
    reduces velocity to a volume knob no matter how good the recording is.

    Deliberately depends only on juce_audio_basics (AudioBuffer) — no file-format
    code — so the headless DSP tests can include the engine without linking
    juce_audio_formats. The actual folder→library decode lives in the processor.
*/
struct SampleSource
{
    virtual ~SampleSource() = default;

    /** True if some recording can voice this MIDI note (directly or by
        pitch-shifting the nearest available root note). */
    virtual bool hasNote (int midiNote) const noexcept = 0;

    /** The recording to play for this (note, velocity) pair, or -1 if none.
        An opaque handle — pass it back to the calls below. Resolved once at
        note-on, so this may do a little work, but it must not allocate. */
    virtual int regionFor (int midiNote, float velocity01) const noexcept = 0;

    /** The MIDI note `region` was recorded at, for the pitch-shift ratio. */
    virtual int rootNoteOf (int region) const noexcept = 0;

    /** Length in frames of `region`'s recording. */
    virtual int lengthSamples (int region) const noexcept = 0;

    /** Channel count of `region`'s recording (1 or 2). */
    virtual int numChannels (int region) const noexcept = 0;

    /** Linearly-interpolated read of `region` at fractional frame `pos` for the
        given channel (clamped to the recording's channel count). 0 past the end. */
    virtual float read (int region, double pos, int channel) const noexcept = 0;

    /** Sample rate the recordings were captured at (for the resample ratio). */
    virtual double sourceSampleRate() const noexcept = 0;
};

/**
    An immutable, fully in-memory set of recordings implementing SampleSource.
    Built once (off the audio thread) and published to the engine via an atomic
    pointer swap; never mutated after construction, so the audio thread can read
    it lock-free.

    Note/velocity lookup is resolved through a flat table built at construction,
    so `regionFor` is a constant-time array read on the audio thread rather than
    a map search.

    The folder→library loader (`loadFromFolder`) is DECLARED here but DEFINED in
    PluginProcessor.cpp, where juce_audio_formats is available — keeping this
    header (and therefore the engine and the tests) format-code-free.
*/
class SampleLibrary : public SampleSource
{
public:
    /** How many velocity layers to keep in memory. A full 16-layer grand piano
        runs to about a gigabyte once decoded, which is more than some sessions
        can spare, so the user can trade layers for RAM. */
    enum class LayerBudget { Full = 0, Half = 1, Light = 2 };

    /** Decoded PCM is held as 16-bit rather than float. A full 16-layer grand
        piano is 2.4 GB as float32, which no plugin should ask a session for;
        16-bit halves that at a quantisation floor around -96 dBFS, well under
        the noise floor of the recordings themselves. */
    using Pcm = juce::int16;

    static int maxLayersFor (LayerBudget b) noexcept
    {
        switch (b)
        {
            case LayerBudget::Half:  return 8;
            case LayerBudget::Light: return 4;
            case LayerBudget::Full:  break;
        }
        return 16;
    }

    static const char* nameOf (LayerBudget b) noexcept
    {
        switch (b)
        {
            case LayerBudget::Half:  return "8 layers";
            case LayerBudget::Light: return "4 layers";
            case LayerBudget::Full:  break;
        }
        return "All layers";
    }

    struct Note
    {
        int rootNote = -1;        // MIDI note this recording was captured at
        int layer = 0;            // velocity layer, ascending (0 = softest)
        int numCh = 0;            // 1 or 2
        int numFrames = 0;
        std::vector<Pcm> pcm;     // interleaved, numFrames * numCh
    };

    SampleLibrary() = default;

    explicit SampleLibrary (std::vector<Note> notesIn, double srcSampleRate, juce::String nameIn)
        : notes (std::move (notesIn)), srcSr (srcSampleRate), name (std::move (nameIn))
    {
        ++totalConstructed();
        buildIndex();
    }

    /** How many libraries have been decoded this process. Concurrent requests for
        the same library are coalesced, so this is what distinguishes one shared
        decode from several duplicated ones — which wall-clock timing cannot, as
        duplicates simply run in parallel. */
    static std::atomic<juce::uint64>& totalConstructed() noexcept
    {
        static std::atomic<juce::uint64> count { 0 };
        return count;
    }

    bool         isEmpty()      const noexcept { return notes.empty(); }
    juce::String getName()      const          { return name; }
    int          numRegions()   const noexcept { return (int) notes.size(); }
    int          numRootNotes() const noexcept { return (int) roots.size(); }
    int          numLayers()    const noexcept { return layerCount; }

    /** Total decoded PCM held in memory, in bytes. */
    juce::int64 memoryBytes() const noexcept
    {
        juce::int64 t = 0;
        for (const auto& n : notes)
            t += (juce::int64) n.pcm.size() * (juce::int64) sizeof (Pcm);
        return t;
    }

    bool hasNote (int) const noexcept override { return ! notes.empty(); }

    int regionFor (int midiNote, float velocity01) const noexcept override
    {
        if (notes.empty() || midiNote < 0 || midiNote > 127) return -1;
        const float v = juce::jlimit (0.0f, 1.0f, velocity01);
        const int band = juce::jlimit (0, kVelBands - 1, (int) (v * (float) kVelBands));
        return table[(size_t) (midiNote * kVelBands + band)];
    }

    int rootNoteOf (int region) const noexcept override
    {
        return valid (region) ? notes[(size_t) region].rootNote : -1;
    }

    int lengthSamples (int region) const noexcept override
    {
        return valid (region) ? notes[(size_t) region].numFrames : 0;
    }

    int numChannels (int region) const noexcept override
    {
        return valid (region) ? notes[(size_t) region].numCh : 0;
    }

    float read (int region, double pos, int channel) const noexcept override
    {
        if (! valid (region)) return 0.0f;

        const auto& n = notes[(size_t) region];
        if (pos < 0.0 || pos >= (double) (n.numFrames - 1)) return 0.0f;

        const int ch = juce::jlimit (0, n.numCh - 1, channel);
        const int i0 = (int) pos;
        const float frac = (float) (pos - (double) i0);
        const Pcm* d = n.pcm.data() + (size_t) i0 * (size_t) n.numCh + (size_t) ch;
        const float a = (float) d[0] * kPcmScale;
        const float b = (float) d[n.numCh] * kPcmScale;
        return a + frac * (b - a);
    }

    double sourceSampleRate() const noexcept override { return srcSr; }

    /** Decodes every WAV/AIFF/FLAC in `folder` into a SampleLibrary. Each file
        maps to a root MIDI note parsed from its name (a MIDI number, or a note
        name such as "C4" / "A#3" / "Gb2") and, if present, a velocity layer from
        a trailing "v<n>" (e.g. "A0v13.flac"). At most `maxLayers` layers are
        kept, spread evenly over those available. Returns an empty library if
        nothing usable was found. Defined in PluginProcessor.cpp (needs
        juce_audio_formats). */
    static std::unique_ptr<SampleLibrary> loadFromFolder (const juce::File& folder, int maxLayers);

    /** As loadFromFolder, but decoded libraries are shared process-wide: several
        plugin instances pointed at the same folder and budget share one copy
        instead of each holding its own gigabyte. The cache holds weak
        references, so the memory is freed once the last instance drops it. */
    static std::shared_ptr<SampleLibrary> loadShared (const juce::File& folder, int maxLayers);

    /** The library installed alongside the plugin, if any — loaded automatically
        so a fresh instance is a real piano rather than the fallback synth. The
        user's Samples folder is searched first, then the system-wide one the
        installer fills. Returns a non-existent File when nothing is installed. */
    static juce::File defaultFolder();

    /** The library defaultFolder() would pick from these Samples folders, searched
        in order: in each, a "Salamander" sub-folder, otherwise the first sub-folder
        holding audio. Folders without audio are skipped. Returns a non-existent
        File when none of them holds a library. */
    static juce::File findLibrary (const juce::Array<juce::File>& samplesFolders);

    /** Root of the plugin's own per-user support folder:
        ~/Library/Application Support/Zanders Audio/Zanders Piano on macOS,
        %APPDATA%/Zanders Audio/Zanders Piano on Windows. */
    static juce::File supportFolder();

    /** The machine-wide support folder the installer writes the samples to:
        /Library/Application Support/Zanders Audio/Zanders Piano on macOS,
        %PROGRAMDATA%/Zanders Audio/Zanders Piano on Windows. */
    static juce::File systemSupportFolder();

private:
    static constexpr int   kVelBands = 32;   // velocity resolution of the lookup table
    static constexpr float kPcmScale = 1.0f / 32768.0f;

    bool valid (int region) const noexcept
    {
        return region >= 0 && region < (int) notes.size();
    }

    void buildIndex()
    {
        table.fill (-1);
        roots.clear();
        layerCount = 0;
        if (notes.empty()) return;

        // Group region indices by root note, ordered softest layer first.
        std::map<int, std::vector<int>> byRoot;
        for (int i = 0; i < (int) notes.size(); ++i)
            byRoot[notes[(size_t) i].rootNote].push_back (i);

        for (auto& kv : byRoot)
        {
            std::sort (kv.second.begin(), kv.second.end(),
                       [this] (int a, int b) { return notes[(size_t) a].layer < notes[(size_t) b].layer; });
            roots.push_back (kv.first);
            layerCount = juce::jmax (layerCount, (int) kv.second.size());
        }

        // Flatten to a note x velocity-band table: the nearest recorded root
        // note, then that root's layer whose band the velocity falls in.
        for (int n = 0; n < 128; ++n)
        {
            int best = roots.front(), bestDist = std::abs (best - n);
            for (int r : roots)
            {
                const int d = std::abs (r - n);
                if (d < bestDist) { bestDist = d; best = r; }
            }

            const auto& layers = byRoot[best];
            if (layers.empty()) continue;

            const int count = (int) layers.size();
            for (int b = 0; b < kVelBands; ++b)
            {
                const int li = juce::jlimit (0, count - 1, (b * count) / kVelBands);
                table[(size_t) (n * kVelBands + b)] = layers[(size_t) li];
            }
        }
    }

    std::vector<Note> notes;
    std::vector<int>  roots;                       // sorted, distinct root notes
    std::array<int, 128 * kVelBands> table { };    // (note, velocity band) -> region
    int    layerCount = 0;
    double srcSr = 44100.0;
    juce::String name;
};
