#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>

/**
    Zanders Plugins Designs: the rack-hardware look every Zanders plug-in shares.

    This folder is plug-in neutral (nothing in it knows about PreDrop), so the
    next plug-in can copy or share it as it is. It holds:

      - Theme: the design system's colour tokens, one set for the light theme
        (brushed aluminium) and one for the dark theme (black anodised).
      - ThemeManager: which theme is showing. Auto (the default) follows the
        computer's dark-mode setting; Light and Dark pin it. The choice is saved
        once per user in a shared "Zanders" settings file, so every Zanders
        plug-in uses the same one.
      - Fonts: the embedded legend (Barlow Condensed) and readout (IBM Plex
        Mono) faces.

    Token names follow the design system: plate-top is plateTop, and so on.
*/
namespace Zanders
{
    // Deliberately one flat table, field for field the design system's tokens
    // (tokens.json); grouping it would break every `t.token` call site.
    struct Theme // NOSONAR: cpp:S1820 (more than 20 fields) is intended here
    {
        bool isDark = false;

        // The plate
        juce::Colour plateTop;
        juce::Colour plateMid;
        juce::Colour plateBottom;
        juce::Colour plateEdge;
        juce::Colour brushLight;
        juce::Colour brushDark;
        juce::Colour bevelLight;
        juce::Colour grooveLine;

        // Ink on the plate
        juce::Colour inkStrong;
        juce::Colour ink;
        juce::Colour inkMuted;
        juce::Colour inkWarn;
        juce::Colour brandRed;

        // Keys, windows and grooves
        juce::Colour keyTop;
        juce::Colour keyBottom;
        juce::Colour keyEdge;
        juce::Colour window;
        juce::Colour meterWindow;
        juce::Colour groove;

        // Knobs and faders
        juce::Colour knurlHi;
        juce::Colour knurlLo;
        juce::Colour faderCapEdge;
        juce::Colour faderCapFace;
        juce::Colour faderCapLine;

        // Screws
        juce::Colour screwHi;
        juce::Colour screwMid;
        juce::Colour screwLo;
        juce::Colour screwSlot;

        // LEDs and meters that change with the theme
        juce::Colour ledSocket;
        juce::Colour meterLowOff;
        juce::Colour meterMidOff;
        juce::Colour meterHighOff;

        // Shadows, as the alpha of black (or white) each one uses
        float keyShine;
        float keyPlateHighlight;
        float keyDrop;
        float keyDropBlur;
        float recessInner;
        float recessBevel;
        float meterInner;
        float meterBevel;
        float knobDrop;
        float knobDropBlur;
        float knobRing;
        juce::Colour engrave;   // the engraved legend's shadow colour
        float engraveOffset;    // +1 px down (light) or -1 px up (dark)

        // The same in both themes
        juce::Colour knobPointer { 0xffc8321e };
        juce::Colour keyLegend   { 0xffefe9d6 };
        juce::Colour switchIdle  { 0xff8a9098 };
        juce::Colour capSilverHi { 0xfff1f2f4 };
        juce::Colour capSilverLo { 0xff9a9ea4 };
        juce::Colour capRim      { 0xff6f7379 };
        juce::Colour ledGreen    { 0xff39d353 };
        juce::Colour ledBlue     { 0xff3fa9ff };
        juce::Colour ledRed      { 0xffff4a3a };
        juce::Colour ledAmber    { 0xffffb020 };
        juce::Colour ledStatus   { 0xff5cff6e };
        juce::Colour keyLampOff  { 0xff4a2620 };
        juce::Colour meterLow    { 0xff46e05a };
        juce::Colour meterMid    { 0xffffbf2e };
        juce::Colour meterHigh   { 0xffff4936 };

        static const Theme& light();
        static const Theme& dark();
    };

    enum class ThemeMode { automatic, light, dark };

    /** Which theme is showing, and the user's saved choice. Message thread only. */
    class ThemeManager final : public juce::DeletedAtShutdown,
                               private juce::DarkModeSettingListener
    {
    public:
        struct Listener
        {
            virtual ~Listener() = default;
            virtual void themeChanged() = 0;
        };

        static ThemeManager& get();

        ThemeMode getMode() const noexcept { return mode; }

        /** Saves the choice for every Zanders plug-in and repaints the open ones. */
        void setMode (ThemeMode newMode);

        /** Reads the saved choice again, in case another plug-in changed it. */
        void reloadSavedMode();

        bool isDark() const noexcept;
        const Theme& current() const noexcept { return isDark() ? Theme::dark() : Theme::light(); }

        void addListener (Listener* l)    { listeners.add (l); }
        void removeListener (Listener* l) { listeners.remove (l); }

        ~ThemeManager() override;

        JUCE_DECLARE_SINGLETON_SINGLETHREADED_MINIMAL_INLINE (ThemeManager)

    private:
        ThemeManager();
        void darkModeSettingChanged() override;
        void notify();

        static juce::String toString (ThemeMode);
        static ThemeMode fromString (const juce::String&);

        std::unique_ptr<juce::PropertiesFile> settings;
        ThemeMode mode = ThemeMode::automatic;
        bool lastDark = false;
        juce::ListenerList<Listener> listeners;

        JUCE_DECLARE_NON_COPYABLE (ThemeManager)
    };

    /** The theme showing now. */
    inline const Theme& theme() { return ThemeManager::get().current(); }

    /**
        Legend and readout faces: Barlow Condensed (600 / 700) and IBM Plex Mono
        (500), embedded in the plug-in as BinaryData so they look the same on
        every computer. The plug-in's binary-data target has to include
        BarlowCondensed-SemiBold.ttf, BarlowCondensed-Bold.ttf and
        IBMPlexMono-Medium.ttf (see Fonts/). Letter spacing is in em.
    */
    namespace Fonts
    {
        struct Faces
        {
            juce::Typeface::Ptr legendSemi;
            juce::Typeface::Ptr legendBold;
            juce::Typeface::Ptr readout;
        };

        /** The embedded faces, loaded once (defined in ZandersTheme.cpp). */
        const Faces& faces();

        inline juce::Font legend (float height, bool bold = true, float letterSpacingEm = 0.0f)
        {
            const auto& tf = bold ? faces().legendBold : faces().legendSemi;
            auto options = juce::FontOptions().withHeight (height);
            options = tf != nullptr ? options.withTypeface (tf) : options.withHorizontalScale (0.72f);

            juce::Font f (options);
            if (std::abs (letterSpacingEm) > 1.0e-6f)
                f.setExtraKerningFactor (letterSpacingEm);
            return f;
        }

        inline juce::Font readout (float height, float letterSpacingEm = 0.0f)
        {
            const auto& tf = faces().readout;
            juce::Font f (tf != nullptr ? juce::FontOptions().withTypeface (tf).withHeight (height)
                                        : juce::FontOptions().withName (juce::Font::getDefaultMonospacedFontName())
                                                             .withHeight (height));
            if (std::abs (letterSpacingEm) > 1.0e-6f)
                f.setExtraKerningFactor (letterSpacingEm);
            return f;
        }

        inline float width (const juce::Font& font, const juce::String& text)
        {
            juce::GlyphArrangement arrangement;
            arrangement.addLineOfText (font, text, 0.0f, 0.0f);
            return arrangement.getBoundingBox (0, -1, true).getWidth();
        }

        /** `text` cut with an ellipsis until it fits `room` px (never wrapped or shrunk). */
        inline juce::String fitted (const juce::Font& font, const juce::String& text, float room)
        {
            // From the code point: a "\u2026" literal isn't UTF-8 under MSVC's default code page.
            const auto ellipsis = juce::String::charToString ((juce::juce_wchar) 0x2026);
            auto result = text;
            for (auto kept = text; kept.isNotEmpty() && width (font, result) > room;)
            {
                kept = kept.dropLastCharacters (1).trimEnd();
                result = kept + ellipsis;
            }
            return result;
        }
    }
}
