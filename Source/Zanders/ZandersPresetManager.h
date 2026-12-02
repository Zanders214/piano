#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <utility>
#include <vector>

namespace Zanders
{
    /**
        A Zanders plug-in's presets, saved as files of its own extension.

        A preset holds the parameters that make the sound; the ones a plug-in
        lists in Config::leftOut (what belongs to the moment, such as a STOP
        key) stay as they are. A preset that doesn't mention a parameter
        returns it to its default, so older presets still load.

        Presets live in one folder (on a Mac ~/Library/Audio/Presets/Zanders/
        <plug-in>, elsewhere the user's app-data folder), listed by name. Any
        preset file can also be exported anywhere and imported back (which
        copies it into the folder). The current preset (the last one saved or
        loaded, whose name is kept in the plug-in's state, so with the project)
        can be updated with the sound as it is now, or deleted. The plug-in's
        own presets are written into the folder the first time the presets are
        listed.

        For the message thread.
    */
    class PresetManager
    {
    public:
        /** A preset the plug-in comes with: a name and the settings that
            differ from the defaults (parameter ID, real value). */
        struct Factory
        {
            juce::String name;
            std::vector<std::pair<juce::String, float>> values;
        };

        struct Config
        {
            juce::String         pluginName;      // the folder's name and in messages: "TapeStop"
            juce::String         fileExtension;   // with its dot: ".tapestop"
            juce::Identifier     presetTag;       // the files' root element
            juce::StringArray    leftOut;         // parameter IDs a preset doesn't hold
            std::vector<Factory> factory;
        };

        PresetManager (juce::AudioProcessorValueTreeState& state, Config config);

        const Config& getConfig() const noexcept { return config; }

        /** Where presets are kept unless setFolder() says otherwise. */
        static juce::File defaultFolder (const juce::String& pluginName);

        void       setFolder (const juce::File& folder) { presetFolder = folder; }
        juce::File getFolder() const                    { return presetFolder; }

        /** The presets in the folder, sorted by name. */
        juce::Array<juce::File> getPresets() const;

        /** The preset last saved or loaded, or empty. */
        juce::String getCurrentName() const;

        /** Whether a parameter is part of a preset. */
        bool isSoundParameter (const juce::String& parameterId) const;

        /** Whether a preset of this name is one the plug-in comes with. */
        bool isFactory (const juce::String& name) const;

        /** The sound as it is now, as a preset. */
        juce::ValueTree capture() const;

        /** Sets the sound from a preset. False (changing nothing) if it isn't one. */
        bool apply (const juce::ValueTree& preset);

        // Each of these returns an error to show, or an empty string on success.

        /** Saves the sound into the folder under `name`, replacing one of that name. */
        juce::String save (const juce::String& name);

        /** Whether the current preset is a file in the folder, to update or delete. */
        bool currentIsSaved() const;

        /** Saves the sound over the current preset, keeping its name. */
        juce::String update();

        /** Deletes the preset of this name from the folder. The sound stays as
            it is; if it was the current preset, none is named any more. */
        juce::String remove (const juce::String& name);

        /** Writes the sound to any file (given the preset extension). */
        juce::String exportTo (const juce::File& file) const;

        /** Loads a preset file. */
        juce::String load (const juce::File& file);

        /** Back to the plug-in's starting sound (no preset named). */
        void loadInit();

        /** Loads a preset file and keeps a copy in the folder. */
        juce::String importFrom (const juce::File& file);

        /** The file a preset of this name is saved as. */
        juce::File fileFor (const juce::String& name) const;

        /** A factory preset as a preset. */
        juce::ValueTree makePreset (const Factory& factory) const;

        /** Writes the factory presets into the folder, once: after that, one
            that was deleted stays deleted, and a preset of the same name is
            never replaced. Returns how many were written. */
        int installFactoryPresets() const;

    private:
        juce::String notAPreset (const juce::File& file) const;
        static juce::String write (const juce::ValueTree& preset, const juce::File& file);
        static juce::ValueTree read (const juce::File& file);
        void setCurrentName (const juce::String& name);

        juce::AudioProcessorValueTreeState& state;
        const Config config;
        juce::File   presetFolder;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetManager)
    };
}
