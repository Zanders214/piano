#include "ZandersTheme.h"
#include "BinaryData.h"

namespace Zanders
{
    namespace
    {
        juce::Colour white (float alpha) { return juce::Colours::white.withAlpha (alpha); }
        juce::Colour black (float alpha) { return juce::Colours::black.withAlpha (alpha); }
    }

    namespace
    {
        Theme makeLightTheme()
        {
            Theme l;
            l.isDark = false;
            l.plateTop = juce::Colour (0xffdcdfe3);  l.plateMid = juce::Colour (0xffc6cacf);
            l.plateBottom = juce::Colour (0xffb4b8be); l.plateEdge = juce::Colour (0xff8f9399);
            l.brushLight = white (0.06f);  l.brushDark = black (0.035f);
            l.bevelLight = white (0.6f);   l.grooveLine = black (0.18f);

            l.inkStrong = juce::Colour (0xff1d1f23); l.ink = juce::Colour (0xff26292e);
            l.inkMuted = juce::Colour (0xff3d4148);  l.inkWarn = juce::Colour (0xff6e4600);
            l.brandRed = juce::Colour (0xff9e2a18);

            l.keyTop = juce::Colour (0xff3d3f44);    l.keyBottom = juce::Colour (0xff1c1d20);
            l.keyEdge = juce::Colour (0xff0d0e10);   l.window = juce::Colour (0xff1b1c1f);
            l.meterWindow = juce::Colour (0xff131416); l.groove = juce::Colour (0xff15161a);

            l.knurlHi = juce::Colour (0xff2a2c30);   l.knurlLo = juce::Colour (0xff101113);
            l.faderCapEdge = juce::Colour (0xff26282c); l.faderCapFace = juce::Colour (0xff4a4d52);
            l.faderCapLine = juce::Colour (0xfff1ede0);

            l.screwHi = juce::Colour (0xfff6f7f8);   l.screwMid = juce::Colour (0xff9a9ea4);
            l.screwLo = juce::Colour (0xff63676c);   l.screwSlot = juce::Colour (0xff4b4e53);

            l.ledSocket = juce::Colour (0xff2a2b2e);
            l.meterLowOff = juce::Colour (0xff1f3322); l.meterMidOff = juce::Colour (0xff3a3120);
            l.meterHighOff = juce::Colour (0xff3a2220);

            l.keyShine = 0.14f; l.keyPlateHighlight = 0.6f; l.keyDrop = 0.3f; l.keyDropBlur = 3.0f;
            l.recessInner = 0.9f; l.recessBevel = 0.6f; l.meterInner = 0.85f; l.meterBevel = 0.65f;
            l.knobDrop = 0.45f; l.knobDropBlur = 14.0f; l.knobRing = 0.0f;
            l.engrave = white (0.55f); l.engraveOffset = 1.0f;
            return l;
        }
    }

    const Theme& Theme::light()
    {
        static const Theme t = makeLightTheme();
        return t;
    }

    namespace
    {
        Theme makeDarkTheme()
        {
            Theme d;
            d.isDark = true;
            d.plateTop = juce::Colour (0xff2e3034);  d.plateMid = juce::Colour (0xff1f2124);
            d.plateBottom = juce::Colour (0xff17181b); d.plateEdge = juce::Colour (0xff0b0c0d);
            d.brushLight = white (0.025f); d.brushDark = black (0.12f);
            d.bevelLight = white (0.07f);  d.grooveLine = black (0.55f);

            d.inkStrong = juce::Colour (0xffeef0f2); d.ink = juce::Colour (0xffd9dce0);
            d.inkMuted = juce::Colour (0xff9aa0a8);  d.inkWarn = juce::Colour (0xffffb020);
            d.brandRed = juce::Colour (0xffff6a52);

            d.keyTop = juce::Colour (0xff4b4e54);    d.keyBottom = juce::Colour (0xff2a2c30);
            d.keyEdge = juce::Colour (0xff060708);   d.window = juce::Colour (0xff0c0d0e);
            d.meterWindow = juce::Colour (0xff0a0b0c); d.groove = juce::Colour (0xff060708);

            d.knurlHi = juce::Colour (0xff2e3034);   d.knurlLo = juce::Colour (0xff111214);
            d.faderCapEdge = juce::Colour (0xff8f9399); d.faderCapFace = juce::Colour (0xffe9ebee);
            d.faderCapLine = juce::Colour (0xff1b1c1f);

            d.screwHi = juce::Colour (0xffa3a7ad);   d.screwMid = juce::Colour (0xff55585d);
            d.screwLo = juce::Colour (0xff2a2c2f);   d.screwSlot = juce::Colour (0xff18191b);

            d.ledSocket = juce::Colour (0xff0b0c0d);
            d.meterLowOff = juce::Colour (0xff18261a); d.meterMidOff = juce::Colour (0xff2b2518);
            d.meterHighOff = juce::Colour (0xff2b1a18);

            d.keyShine = 0.18f; d.keyPlateHighlight = 0.06f; d.keyDrop = 0.6f; d.keyDropBlur = 4.0f;
            d.recessInner = 0.95f; d.recessBevel = 0.08f; d.meterInner = 0.95f; d.meterBevel = 0.07f;
            d.knobDrop = 0.7f; d.knobDropBlur = 16.0f; d.knobRing = 0.07f;
            d.engrave = black (0.6f); d.engraveOffset = -1.0f;
            return d;
        }
    }

    const Theme& Theme::dark()
    {
        static const Theme t = makeDarkTheme();
        return t;
    }

    //==============================================================================
    ThemeManager& ThemeManager::get()
    {
        // The Desktop first, so that it is deleted at shutdown after us (we
        // stop listening to it then).
        juce::Desktop::getInstance();
        return *getInstance();
    }

    ThemeManager::ThemeManager()
    {
        // One file for every Zanders plug-in, e.g. on a Mac
        // ~/Library/Application Support/Zanders/Zanders.settings.
        juce::PropertiesFile::Options options;
        options.applicationName     = "Zanders";
        options.filenameSuffix      = "settings";
        options.folderName          = "Zanders";
        options.osxLibrarySubFolder = "Application Support";
        options.commonToAllUsers    = false;
        options.storageFormat       = juce::PropertiesFile::storeAsXML;
        settings = std::make_unique<juce::PropertiesFile> (options);

        mode = fromString (settings->getValue ("theme"));
        lastDark = isDark();
        juce::Desktop::getInstance().addDarkModeSettingListener (this);
    }

    ThemeManager::~ThemeManager()
    {
        juce::Desktop::getInstance().removeDarkModeSettingListener (this);
        clearSingletonInstance();
    }

    void ThemeManager::setMode (ThemeMode newMode)
    {
        settings->setValue ("theme", toString (newMode));
        settings->saveIfNeeded();

        if (newMode == mode)
            return;

        mode = newMode;
        notify();
    }

    void ThemeManager::reloadSavedMode()
    {
        settings->reload();
        if (const auto saved = fromString (settings->getValue ("theme")); saved != mode)
        {
            mode = saved;
            notify();
        }
    }

    bool ThemeManager::isDark() const noexcept
    {
        switch (mode)
        {
            case ThemeMode::light: return false;
            case ThemeMode::dark:  return true;
            case ThemeMode::automatic: break;
        }
        return juce::Desktop::getInstance().isDarkModeActive();
    }

    void ThemeManager::darkModeSettingChanged()
    {
        if (mode == ThemeMode::automatic && isDark() != lastDark)
            notify();
    }

    void ThemeManager::notify()
    {
        lastDark = isDark();
        listeners.call ([] (Listener& l) { l.themeChanged(); });
    }

    juce::String ThemeManager::toString (ThemeMode m)
    {
        switch (m)
        {
            case ThemeMode::light: return "light";
            case ThemeMode::dark:  return "dark";
            case ThemeMode::automatic: break;
        }
        return "auto";
    }

    ThemeMode ThemeManager::fromString (const juce::String& s)
    {
        if (s == "light") return ThemeMode::light;
        if (s == "dark")  return ThemeMode::dark;
        return ThemeMode::automatic;
    }

    //==============================================================================
    const Fonts::Faces& Fonts::faces()
    {
        static const Faces f = []
        {
            Faces loaded;
            loaded.legendSemi = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedSemiBold_ttf,
                                                                         (size_t) BinaryData::BarlowCondensedSemiBold_ttfSize);
            loaded.legendBold = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedBold_ttf,
                                                                         (size_t) BinaryData::BarlowCondensedBold_ttfSize);
            loaded.readout    = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoMedium_ttf,
                                                                         (size_t) BinaryData::IBMPlexMonoMedium_ttfSize);
            return loaded;
        }();
        return f;
    }
}
