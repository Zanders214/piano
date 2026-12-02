#pragma once

// A small layered sample library written to a temporary folder, so the
// RealtimeSanitizer driver and the benchmark can drive the sampled voice path
// without the 700 MB Salamander set (which CI doesn't have).
//
// Root notes every third semitone from C2 to C6, two velocity layers each,
// one second of stereo 48 kHz audio per file, named like Salamander ("C4v1.wav").

#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>

namespace GeneratedLibrary
{
    inline juce::File create (const juce::String& folderName)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (folderName);
        dir.deleteRecursively();
        dir.createDirectory();

        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        constexpr double sr = 48000.0;
        constexpr int frames = 48000;

        juce::WavAudioFormat wav;
        juce::AudioBuffer<float> buf (2, frames);

        for (int midi = 36; midi <= 84; midi += 3)
        {
            const double f = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
            for (int layer : { 1, 2 })
            {
                const float amp = layer == 1 ? 0.15f : 0.4f;
                for (int c = 0; c < 2; ++c)
                {
                    auto* d = buf.getWritePointer (c);
                    for (int i = 0; i < frames; ++i)
                    {
                        const double t = i / sr;
                        d[i] = amp * (float) (std::exp (-3.0 * t)
                                              * (std::sin (2.0 * juce::MathConstants<double>::pi * f * t)
                                                 + 0.3 * std::sin (4.0 * juce::MathConstants<double>::pi * f * t + c)));
                    }
                }

                const auto name = juce::String (names[midi % 12]) + juce::String (midi / 12 - 1)
                                + "v" + juce::String (layer) + ".wav";
                auto file = dir.getChildFile (name);
                std::unique_ptr<juce::OutputStream> out (file.createOutputStream());
                std::unique_ptr<juce::AudioFormatWriter> w (
                    wav.createWriterFor (out.get(), sr, 2, 24, {}, 0));
                if (w == nullptr)
                    continue;
                out.release();   // the writer owns the stream now
                w->writeFromAudioSampleBuffer (buf, 0, frames);
            }
        }

        return dir;
    }
}
