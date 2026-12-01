#include "ZandersPresetManager.h"

#include <algorithm>

namespace Zanders
{
    namespace
    {
        const juce::Identifier parameterTag  { "PARAM" };
        const juce::Identifier currentNameId { "presetName" };   // on the plug-in's state, saved with the project
        constexpr int formatVersion = 1;
    }

    PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s, Config c)
        : state (s), config (std::move (c)), presetFolder (defaultFolder (config.pluginName))
    {
    }

    juce::File PresetManager::defaultFolder (const juce::String& pluginName)
    {
       #if JUCE_MAC
        return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                   .getChildFile ("Library/Audio/Presets/Zanders").getChildFile (pluginName);
       #else
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Zanders").getChildFile (pluginName).getChildFile ("Presets");
       #endif
    }

    juce::Array<juce::File> PresetManager::getPresets() const
    {
        auto files = presetFolder.findChildFiles (juce::File::findFiles, false, "*" + config.fileExtension);
        std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
        {
            return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0;
        });
        return files;
    }

    juce::String PresetManager::getCurrentName() const
    {
        return state.state.getProperty (currentNameId).toString();
    }

    void PresetManager::setCurrentName (const juce::String& name)
    {
        state.state.setProperty (currentNameId, name, nullptr);
    }

    bool PresetManager::isSoundParameter (const juce::String& id) const
    {
        return ! config.leftOut.contains (id);
    }

    bool PresetManager::isFactory (const juce::String& name) const
    {
        return std::any_of (config.factory.begin(), config.factory.end(),
                            [&name] (const Factory& f) { return f.name == name; });
    }

    juce::ValueTree PresetManager::capture() const
    {
        juce::ValueTree preset (config.presetTag);
        preset.setProperty ("version", formatVersion, nullptr);

        for (const auto* p : state.processor.getParameters())
            if (const auto* withId = dynamic_cast<const juce::RangedAudioParameter*> (p);
                withId != nullptr && isSoundParameter (withId->getParameterID()))
            {
                juce::ValueTree value (parameterTag);
                value.setProperty ("id", withId->getParameterID(), nullptr);
                value.setProperty ("value", withId->convertFrom0to1 (withId->getValue()), nullptr);
                preset.appendChild (value, nullptr);
            }
        return preset;
    }

    bool PresetManager::apply (const juce::ValueTree& preset)
    {
        if (! preset.hasType (config.presetTag))
            return false;

        for (auto* p : state.processor.getParameters())
        {
            auto* withId = dynamic_cast<juce::RangedAudioParameter*> (p);
            if (withId == nullptr || ! isSoundParameter (withId->getParameterID()))
                continue;

            const auto saved = preset.getChildWithProperty ("id", withId->getParameterID());
            const float normalised = saved.isValid() ? withId->convertTo0to1 ((float) saved.getProperty ("value"))
                                                     : withId->getDefaultValue();
            withId->beginChangeGesture();
            withId->setValueNotifyingHost (normalised);
            withId->endChangeGesture();
        }
        return true;
    }

    juce::File PresetManager::fileFor (const juce::String& name) const
    {
        return presetFolder.getChildFile (juce::File::createLegalFileName (name.trim()) + config.fileExtension);
    }

    juce::String PresetManager::save (const juce::String& name)
    {
        const auto legal = juce::File::createLegalFileName (name.trim());
        if (legal.isEmpty())
            return "Give the preset a name.";
        if (const auto made = presetFolder.createDirectory(); made.failed())
            return "Couldn't make the presets folder: " + made.getErrorMessage();

        if (const auto error = write (capture(), fileFor (legal)); error.isNotEmpty())
            return error;
        setCurrentName (legal);
        return {};
    }

    bool PresetManager::currentIsSaved() const
    {
        const auto name = getCurrentName();
        return name.isNotEmpty() && fileFor (name).existsAsFile();
    }

    juce::String PresetManager::update()
    {
        if (! currentIsSaved())
            return "There's no saved preset to update.";
        return save (getCurrentName());
    }

    juce::String PresetManager::remove (const juce::String& name)
    {
        const auto file = fileFor (name);
        if (name.trim().isEmpty() || ! file.existsAsFile())
            return "There's no preset called " + name.trim() + ".";
        if (! file.deleteFile())
            return "Couldn't delete " + file.getFullPathName() + ".";
        if (getCurrentName() == file.getFileNameWithoutExtension())
            setCurrentName ({});
        return {};
    }

    juce::String PresetManager::exportTo (const juce::File& file) const
    {
        return write (capture(), file.withFileExtension (config.fileExtension));
    }

    juce::String PresetManager::notAPreset (const juce::File& file) const
    {
        return file.getFileName() + " isn't a " + config.pluginName + " preset.";
    }

    juce::String PresetManager::load (const juce::File& file)
    {
        if (! apply (read (file)))
            return notAPreset (file);
        setCurrentName (file.getFileNameWithoutExtension());
        return {};
    }

    void PresetManager::loadInit()
    {
        apply (juce::ValueTree (config.presetTag));   // mentions nothing, so all of it returns to its default
        setCurrentName ({});
    }

    juce::String PresetManager::importFrom (const juce::File& file)
    {
        const auto preset = read (file);
        if (! preset.hasType (config.presetTag))
            return notAPreset (file);

        // Keep a copy beside the others, under its own name (numbered if another
        // preset has it); the same file imported again isn't copied twice.
        auto kept = file;
        if (file.getParentDirectory() != presetFolder)
        {
            if (const auto made = presetFolder.createDirectory(); made.failed())
                return "Couldn't make the presets folder: " + made.getErrorMessage();
            const auto name = file.getFileNameWithoutExtension();
            kept = fileFor (name);
            int number = 1;
            while (kept.existsAsFile() && ! kept.hasIdenticalContentTo (file))
                kept = fileFor (name + " (" + juce::String (++number) + ")");
            if (! kept.existsAsFile() && ! file.copyFileTo (kept))
                return "Couldn't copy " + file.getFileName() + " into the presets folder.";
        }

        apply (preset);
        setCurrentName (kept.getFileNameWithoutExtension());
        return {};
    }

    juce::ValueTree PresetManager::makePreset (const Factory& factory) const
    {
        juce::ValueTree preset (config.presetTag);
        preset.setProperty ("version", formatVersion, nullptr);
        for (const auto& [id, value] : factory.values)
        {
            juce::ValueTree parameter (parameterTag);
            parameter.setProperty ("id", id, nullptr);
            parameter.setProperty ("value", value, nullptr);
            preset.appendChild (parameter, nullptr);
        }
        return preset;
    }

    int PresetManager::installFactoryPresets() const
    {
        // A marker in the folder records that they've been written.
        const auto marker = presetFolder.getChildFile (".factory-presets-1");
        if (marker.existsAsFile() || presetFolder.createDirectory().failed())
            return 0;

        int written = 0;
        for (const auto& factory : config.factory)
            if (const auto file = fileFor (factory.name); ! file.existsAsFile() && write (makePreset (factory), file).isEmpty())
                ++written;
        marker.create();
        return written;
    }

    juce::String PresetManager::write (const juce::ValueTree& preset, const juce::File& file)
    {
        if (const auto xml = preset.createXml(); xml == nullptr || ! xml->writeTo (file))
            return "Couldn't write " + file.getFullPathName() + ".";
        return {};
    }

    juce::ValueTree PresetManager::read (const juce::File& file)
    {
        if (const auto xml = juce::XmlDocument::parse (file))
            return juce::ValueTree::fromXml (*xml);
        return {};
    }
}
