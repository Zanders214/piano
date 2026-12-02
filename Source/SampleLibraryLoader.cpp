#include "SampleLibrary.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <vector>
#include <map>
#include <memory>
#include <future>

/*
    SampleLibrary::loadFromFolder — the folder->library decode.

    Lives in its own translation unit (not PluginProcessor.cpp) because it needs
    juce_audio_formats but nothing from juce_audio_processors. That keeps it
    linkable into the headless test binary, so the name parsing and velocity-layer
    selection are covered by the same tests as the DSP.
*/

namespace
{
    // Strict note name: the WHOLE string must be a note, e.g. "C4", "A#3", "Gb2"
    // (C4 == MIDI 60). Returns -1 otherwise. Used for layered libraries, where a
    // lenient scan would happily read "harmLA0" as A0 and mix string-resonance
    // samples in with the notes.
    int parseNoteNameStrict (const juce::String& s)
    {
        int i = 0;
        const int len = s.length();
        if (len < 2) return -1;

        static const int semis[] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
        const auto up = juce::CharacterFunctions::toUpperCase (s[i]);
        if (up < 'A' || up > 'G') return -1;
        int semitone = semis[up - 'A'];
        ++i;

        if (i < len && (s[i] == '#' || s[i] == 's')) { semitone += 1; ++i; }
        else if (i < len && s[i] == 'b')             { semitone -= 1; ++i; }

        int sign = 1;
        if (i < len && s[i] == '-') { sign = -1; ++i; }
        if (i >= len) return -1;

        int octave = 0, digits = 0;
        while (i < len && s[i] >= '0' && s[i] <= '9') { octave = octave * 10 + (s[i] - '0'); ++i; ++digits; }
        if (digits == 0 || i != len) return -1;      // trailing junk -> not a note name

        const int midi = (sign * octave + 1) * 12 + semitone;
        return (midi >= 0 && midi <= 127) ? midi : -1;
    }

    // Splits a file name into a root note and an optional velocity layer from a
    // trailing "v<n>" (Salamander names its files "A0v1" ... "C8v16").
    struct ParsedName { int root = -1; int layer = -1; };

    ParsedName parseSampleName (const juce::String& nameNoExt)
    {
        ParsedName out;
        const juce::String s = nameNoExt.trim();

        // Trailing "v<digits>"?
        int i = s.length();
        while (i > 0 && s[i - 1] >= '0' && s[i - 1] <= '9') --i;
        if (i < s.length() && i > 0 && (s[i - 1] == 'v' || s[i - 1] == 'V'))
        {
            const int root = parseNoteNameStrict (s.substring (0, i - 1));
            if (root >= 0)
            {
                out.root  = root;
                out.layer = s.substring (i).getIntValue();
                return out;
            }
        }

        out.root = parseNoteNameStrict (s);
        return out;
    }

    // Parses a root MIDI note from a sample file name: a bare MIDI number, or a
    // note name like "C4", "A#3", "Gb2" (C4 == MIDI 60). Returns -1 if unparsable.
    // Lenient, for folders with names like "Piano_C4_soft.wav".
    int parseRootNote (const juce::String& nameNoExt)
    {
        const juce::String s = nameNoExt.trim();

        if (s.containsOnly ("0123456789") && s.isNotEmpty())
        {
            const int n = s.getIntValue();
            if (n >= 0 && n <= 127) return n;
        }

        static const int semis[] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
        for (int i = 0; i < s.length(); ++i)
        {
            const auto c = s[i];
            const auto up = juce::CharacterFunctions::toUpperCase (c);
            if (up >= 'A' && up <= 'G')
            {
                int semitone = semis[up - 'A'];
                int j = i + 1;
                if (j < s.length() && (s[j] == '#' || s[j] == 's')) { semitone += 1; ++j; }
                else if (j < s.length() && (s[j] == 'b'))           { semitone -= 1; ++j; }

                if (j < s.length() && (s[j] == '-' || (s[j] >= '0' && s[j] <= '9')))
                {
                    int sign = 1, k = j;
                    if (s[k] == '-') { sign = -1; ++k; }
                    if (k < s.length() && s[k] >= '0' && s[k] <= '9')
                    {
                        const int octave = sign * (s[k] - '0');
                        const int midi = (octave + 1) * 12 + semitone;
                        if (midi >= 0 && midi <= 127) return midi;
                    }
                }
            }
        }
        return -1;
    }
}

std::unique_ptr<SampleLibrary> SampleLibrary::loadFromFolder (const juce::File& folder, int maxLayers)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();      // WAV, AIFF, and (per JUCE config) FLAC / Ogg

    auto files = folder.findChildFiles (juce::File::findFiles, false,
                                        "*.wav;*.aif;*.aiff;*.flac;*.ogg");

    // Pass 1: work out what kind of folder this is. If ANY file carries a
    // velocity-layer suffix the folder is a layered library, and files without
    // one (Salamander's release and string-resonance samples) are not notes.
    struct Entry { juce::File file; int root; int layer; };
    std::vector<Entry> entries;
    bool layered = false;

    for (const auto& file : files)
    {
        const auto parsed = parseSampleName (file.getFileNameWithoutExtension());
        if (parsed.layer >= 0 && parsed.root >= 0)
        {
            layered = true;
            entries.push_back ({ file, parsed.root, parsed.layer });
        }
        else if (parsed.root >= 0)
        {
            entries.push_back ({ file, parsed.root, -1 });
        }
        else
        {
            // Fall back to the lenient scan for arbitrary user folders.
            const int root = parseRootNote (file.getFileNameWithoutExtension());
            if (root >= 0) entries.push_back ({ file, root, -1 });
        }
    }

    if (layered)
    {
        entries.erase (std::remove_if (entries.begin(), entries.end(),
                                       [] (const Entry& e) { return e.layer < 0; }),
                       entries.end());

        // Keep at most `maxLayers`, spread evenly over those available, so a
        // reduced set still spans the full soft-to-hard range.
        std::vector<int> layerNums;
        for (const auto& e : entries)
            if (std::find (layerNums.begin(), layerNums.end(), e.layer) == layerNums.end())
                layerNums.push_back (e.layer);
        std::sort (layerNums.begin(), layerNums.end());

        const int have = (int) layerNums.size();
        const int want = juce::jlimit (1, have, maxLayers);
        if (want < have)
        {
            std::vector<int> keep;
            for (int i = 0; i < want; ++i)
                keep.push_back (layerNums[(size_t) ((i * (have - 1)) / juce::jmax (1, want - 1))]);

            entries.erase (std::remove_if (entries.begin(), entries.end(),
                                           [&keep] (const Entry& e)
                                           { return std::find (keep.begin(), keep.end(), e.layer) == keep.end(); }),
                           entries.end());
            layerNums = keep;
        }

        // Renumber the surviving layers to a dense 0..n-1, softest first.
        for (auto& e : entries)
            e.layer = (int) std::distance (layerNums.begin(),
                                           std::find (layerNums.begin(), layerNums.end(), e.layer));
    }

    // Pass 2: decode. PCM is stored interleaved as 16-bit — see SampleLibrary::Pcm.
    std::vector<SampleLibrary::Note> notes;
    notes.reserve (entries.size());
    double srcSr = 44100.0;
    juce::AudioBuffer<float> scratch;

    for (const auto& e : entries)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (e.file));
        if (reader == nullptr || reader->lengthInSamples <= 0) continue;

        const int len = (int) juce::jmin ((juce::int64) (60 * 96000), reader->lengthInSamples);
        const int ch  = (int) juce::jmin (2u, reader->numChannels);
        if (len <= 1 || ch <= 0) continue;

        scratch.setSize (ch, len, false, false, true);
        reader->read (&scratch, 0, len, 0, true, ch > 1);
        srcSr = reader->sampleRate > 0 ? reader->sampleRate : srcSr;

        SampleLibrary::Note note;
        note.rootNote  = e.root;
        note.layer     = juce::jmax (0, e.layer);
        note.numCh     = ch;
        note.numFrames = len;
        note.pcm.resize ((size_t) len * (size_t) ch);

        for (int c = 0; c < ch; ++c)
        {
            const float* src = scratch.getReadPointer (c);
            for (int i = 0; i < len; ++i)
            {
                const float v = juce::jlimit (-1.0f, 1.0f, src[i]);
                note.pcm[(size_t) i * (size_t) ch + (size_t) c] =
                    (SampleLibrary::Pcm) juce::roundToInt (v * 32767.0f);
            }
        }

        notes.push_back (std::move (note));
    }

    return std::make_unique<SampleLibrary> (std::move (notes), srcSr, folder.getFileName());
}


namespace
{
    // <base>/Zanders Audio/Zanders Piano. On macOS JUCE's application-data
    // directories are ~/Library and /Library, not their "Application Support"
    // sub-folders, so that segment is added by hand there.
    juce::File zandersPianoFolderUnder (juce::File::SpecialLocationType base)
    {
        auto root = juce::File::getSpecialLocation (base);

       #if JUCE_MAC
        root = root.getChildFile ("Application Support");
       #endif

        return root.getChildFile ("Zanders Audio").getChildFile ("Zanders Piano");
    }

    bool holdsAudio (const juce::File& dir)
    {
        return dir.isDirectory()
            && dir.getNumberOfChildFiles (juce::File::findFiles, "*.wav;*.aif;*.aiff;*.flac;*.ogg") > 0;
    }

    // The library inside one Samples folder: "Salamander" if it holds audio,
    // otherwise the first sub-folder that does. A folder without audio never
    // counts, so an empty one can't hide a real library further down the list.
    juce::File libraryIn (const juce::File& samples)
    {
        const auto preferred = samples.getChildFile ("Salamander");
        if (holdsAudio (preferred)) return preferred;

        for (const auto& d : samples.findChildFiles (juce::File::findDirectories, false))
            if (holdsAudio (d))
                return d;

        return {};
    }
}

juce::File SampleLibrary::supportFolder()
{
    return zandersPianoFolderUnder (juce::File::userApplicationDataDirectory);
}

juce::File SampleLibrary::systemSupportFolder()
{
    return zandersPianoFolderUnder (juce::File::commonApplicationDataDirectory);
}

juce::File SampleLibrary::findLibrary (const juce::Array<juce::File>& samplesFolders)
{
    for (const auto& samples : samplesFolders)
    {
        const auto lib = libraryIn (samples);
        if (lib.isDirectory()) return lib;
    }

    return {};
}

juce::File SampleLibrary::defaultFolder()
{
    // The user's own library wins; the installer's system-wide copy is the fallback.
    return findLibrary ({ supportFolder().getChildFile ("Samples"),
                          systemSupportFolder().getChildFile ("Samples") });
}

std::shared_ptr<SampleLibrary> SampleLibrary::loadShared (const juce::File& folder, int maxLayers)
{
    static juce::CriticalSection cacheLock;
    static std::map<juce::String, std::weak_ptr<SampleLibrary>> cache;
    // Decodes currently running, keyed the same way. Without this, instances that
    // start together (a project with several piano tracks) all miss the cache and
    // each decode the same library — several gigabytes in flight for a set that
    // is about 1.2 GB, before the duplicates are discarded again.
    static std::map<juce::String, std::shared_future<std::shared_ptr<SampleLibrary>>> inFlight;

    const juce::String key = folder.getFullPathName() + "|" + juce::String (maxLayers);

    std::promise<std::shared_ptr<SampleLibrary>> promise;
    std::shared_future<std::shared_ptr<SampleLibrary>> pending;
    bool decodeHere = false;

    {
        const juce::ScopedLock sl (cacheLock);

        const auto cached = cache.find (key);
        if (cached != cache.end())
            if (auto existing = cached->second.lock())
                return existing;

        const auto running = inFlight.find (key);
        if (running != inFlight.end())
        {
            pending = running->second;      // someone is already decoding this one
        }
        else
        {
            pending = promise.get_future().share();
            inFlight.emplace (key, pending);
            decodeHere = true;
        }
    }

    // Wait for the decode already in progress instead of starting a second one.
    if (! decodeHere)
        return pending.get();

    std::shared_ptr<SampleLibrary> fresh;
    try
    {
        // Outside the lock: it takes seconds, and a different folder must be free
        // to decode at the same time.
        fresh = std::shared_ptr<SampleLibrary> (loadFromFolder (folder, maxLayers).release());
    }
    catch (...)
    {
        {
            const juce::ScopedLock sl (cacheLock);
            inFlight.erase (key);
        }
        promise.set_value (nullptr);        // never leave waiters blocked
        throw;
    }

    {
        const juce::ScopedLock sl (cacheLock);

        // Drop entries whose libraries have already been released.
        for (auto i = cache.begin(); i != cache.end();)
            i = i->second.expired() ? cache.erase (i) : std::next (i);

        cache[key] = fresh;
        inFlight.erase (key);
    }

    promise.set_value (fresh);
    return fresh;
}
