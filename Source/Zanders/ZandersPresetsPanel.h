#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <utility>

#include "ZandersDraw.h"
#include "ZandersPresetManager.h"

namespace Zanders
{
    /**
        PresetsPanel (Zanders Plugins Designs): the presets on a small plate of
        their own, over the face (dimmed under it), just under the preset
        window. It covers the editor and is laid out in the editor's design
        pixels, so it scales with the face.

        Under LIBRARY, a black window lists Init (the default sound) and then
        every preset in the folder, the plug-in's own tagged FACTORY; a lamp is
        lit by the one in use. Up to nine rows show; more scroll. A click loads
        a preset and keeps the panel open, so each can be heard; a
        double-click loads it and closes the panel; the up and down arrow keys
        load the one before or after.

        Under PRESET, keys for the one in use: SAVE AS, UPDATE and DELETE (the
        last two greyed out when no saved preset is in use). Under FILES:
        IMPORT, EXPORT and FOLDER. What the keys do is the owner's (Handlers).

        The cross, Escape, Return or a click outside the plate closes it.
    */
    class PresetsPanel final : public juce::Component
    {
    public:
        enum class Key { save, update, remove, importFile, exportFile, folder };
        static constexpr int numKeys = 6;

        struct Handlers
        {
            std::function<void (const juce::File&)> load;   // an empty File: Init
            std::function<void (Key)> key;
            std::function<void()>     closed;
        };

        PresetsPanel (PresetManager& p, Handlers h, float faceWidth)
            : presets (p), handlers (std::move (h)), designWidth (faceWidth)
        {
            setWantsKeyboardFocus (true);
            setTitle ("Presets");
            reload();
        }

        /** Where the plate's top goes, in the editor's design pixels. */
        void setAnchor (float designY)
        {
            anchorY = designY;
            repaint();
        }

        /** Re-reads the folder and the preset in use. */
        void reload()
        {
            presets.installFactoryPresets();   // the first time only
            files   = presets.getPresets();
            current = presets.getCurrentName();
            scrollBy (0.0f);
            repaint();
        }

        // The rows: 0 is Init, then each preset in the folder.
        int  getNumRows() const noexcept        { return files.size() + 1; }
        juce::String getRowName (int row) const { return row == 0 ? juce::String ("Init") : files[row - 1].getFileNameWithoutExtension(); }
        bool isRowCurrent (int row) const       { return row == 0 ? current.isEmpty() : getRowName (row) == current; }
        bool isFactory (int row) const          { return row > 0 && presets.isFactory (getRowName (row)); }

        bool isKeyEnabled (Key k) const
        {
            if (k == Key::update || k == Key::remove)
                return presets.currentIsSaved();
            if (k == Key::folder)
                return presets.getFolder().isDirectory();
            return true;
        }

        /** Where row `row` is (empty when it's scrolled out of the window). */
        juce::Rectangle<float> rowBounds (int row) const
        {
            const auto r = rowOnPlate (row);
            const auto list = listInside();
            if (r.getBottom() <= list.getY() || r.getY() >= list.getBottom())
                return {};
            return toView (r.getIntersection (list));
        }

        juce::Rectangle<float> keyBounds (Key k) const { return toView (keyOnPlate (k)); }
        juce::Rectangle<float> closeBounds() const     { return toView ({ plateW - 36.0f, 7.0f, 22.0f, 22.0f }); }
        juce::Rectangle<float> plateBounds() const     { return toView ({ 0.0f, 0.0f, plateW, plateHeight() }); }

        void focus()
        {
            if (isShowing())
                grabKeyboardFocus();
        }

        void close() const
        {
            if (handlers.closed != nullptr)
                handlers.closed();
        }

        /** Loads row `row` (Init for 0). */
        void loadRow (int row)
        {
            if (row < 0 || row >= getNumRows() || handlers.load == nullptr)
                return;
            handlers.load (row == 0 ? juce::File() : files[row - 1]);
            reload();
            showRow (row);
        }

        void pressKey (Key k) const
        {
            if (isKeyEnabled (k) && handlers.key != nullptr)
                handlers.key (k);
        }

        //==============================================================================
        void paint (juce::Graphics& g) override
        {
            const float s = scale();
            const auto& t = theme();
            g.fillAll (juce::Colours::black.withAlpha (0.5f));

            // A plate of its own.
            const auto plate = plateBounds();
            juce::Path outline;
            outline.addRoundedRectangle (plate, 6.0f * s);
            juce::DropShadow (juce::Colours::black.withAlpha (0.6f), juce::roundToInt (24.0f * s), { 0, juce::roundToInt (8.0f * s) })
                .drawForPath (g, outline);
            Draw::faceplate (g, plate, t, s);

            // The title, the cross and a divider under them.
            g.setFont (Fonts::legend (12.0f * s, true, 0.24f));
            Draw::engravedText (g, "PRESETS", toView ({ 24.0f, 7.0f, 160.0f, 22.0f }),
                                juce::Justification::centredLeft, t.ink, t, s);
            paintCross (g, s, t);
            const auto rule = toView ({ pad, 34.0f, plateW - 2.0f * pad, 1.0f });
            Draw::engravedLineH (g, rule.getX(), rule.getRight(), rule.getY(), t, s);

            paintHeading (g, "LIBRARY", juce::String (files.size()) + (files.size() == 1 ? " preset" : " presets"), libraryHeadingY);
            paintList (g, s, t);
            paintHeading (g, "PRESET", current.isEmpty() ? juce::String ("none in use") : current, presetHeadingY());
            paintHeading (g, "FILES", {}, filesHeadingY());
            for (int k = 0; k < numKeys; ++k)
                paintKey (g, (Key) k, s, t);
        }

        void resized() override { scrollBy (0.0f); }

        void parentSizeChanged() override
        {
            if (const auto* parent = getParentComponent())
                setBounds (parent->getLocalBounds());
        }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& e) override
        {
            setHot (rowAt (e.position), keyAt (e.position), closeBounds().contains (e.position));
        }

        void mouseExit (const juce::MouseEvent&) override { setHot (-1, -1, false); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            pressedKey = keyAt (e.position);
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            const int down = std::exchange (pressedKey, -1);
            repaint();
            if (e.mouseWasDraggedSinceMouseDown())
                return;
            if (const int key = keyAt (e.position); key >= 0 && key == down)
                pressKey ((Key) key);
            else if (const int row = rowAt (e.position); row >= 0)
                loadRow (row);
            else if (closeBounds().contains (e.position) || ! plateBounds().contains (e.position))
                close();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (rowAt (e.position) >= 0)
                close();   // the first click loaded it
        }

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
        {
            scrollBy (-wheel.deltaY * rowH * 6.0f);
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey || key == juce::KeyPress::returnKey)
            {
                close();
                return true;
            }
            if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
            {
                int row = 0;
                while (row < getNumRows() && ! isRowCurrent (row))
                    ++row;
                const int step = key == juce::KeyPress::upKey ? -1 : 1;
                loadRow (row >= getNumRows() ? 0 : juce::jlimit (0, getNumRows() - 1, row + step));
                return true;
            }
            return false;
        }

    private:
        // Design pixels on the plate (its top left is 0, 0).
        static constexpr float plateW = 270.0f;
        static constexpr float pad    = 14.0f;
        static constexpr float headH  = 18.0f;
        static constexpr float rowH   = 20.0f;
        static constexpr float keyH   = 18.0f;
        static constexpr float keyGap = 5.0f;
        static constexpr int   mostRows = 9;   // the list scrolls past these
        static constexpr float libraryHeadingY = 38.0f;
        static constexpr float listY  = libraryHeadingY + headH;

        float scale() const noexcept { return (float) getWidth() / designWidth; }

        // From the top down: the list, PRESET's heading and keys, FILES' heading and keys.
        float listHeight() const noexcept     { return (float) juce::jlimit (4, mostRows, getNumRows()) * rowH + 6.0f; }
        float presetHeadingY() const noexcept { return listY + listHeight() + 8.0f; }
        float presetKeysY() const noexcept    { return presetHeadingY() + headH; }
        float filesHeadingY() const noexcept  { return presetKeysY() + keyH + 6.0f; }
        float filesKeysY() const noexcept     { return filesHeadingY() + headH; }
        float plateHeight() const noexcept    { return filesKeysY() + keyH + pad; }
        juce::Rectangle<float> listWindow() const { return { pad, listY, plateW - 2.0f * pad, listHeight() }; }
        juce::Rectangle<float> listInside() const { return listWindow().reduced (3.0f); }

        juce::Rectangle<float> rowOnPlate (int row) const
        {
            const auto list = listInside();
            return { list.getX(), list.getY() + (float) row * rowH - scroll, list.getWidth(), rowH };
        }

        juce::Rectangle<float> keyOnPlate (Key k) const
        {
            const auto index = (int) k;
            const int inRow  = index % 3;
            const float y    = index < 3 ? presetKeysY() : filesKeysY();
            const float w    = (plateW - 2.0f * pad - 2.0f * keyGap) / 3.0f;
            return { pad + (float) inRow * (w + keyGap), y, w, keyH };
        }

        juce::Rectangle<float> toView (juce::Rectangle<float> onPlate) const
        {
            const float s = scale();
            // Under the preset window, centred across the face, kept on the face.
            const float faceH = (float) getHeight() / juce::jmax (0.01f, s);
            const float top   = juce::jlimit (6.0f, juce::jmax (6.0f, faceH - plateHeight() - 6.0f), anchorY);
            return onPlate.translated ((designWidth - plateW) * 0.5f, top) * s;
        }

        int rowAt (juce::Point<float> p) const
        {
            for (int row = 0; row < getNumRows(); ++row)
                if (rowBounds (row).contains (p))
                    return row;
            return -1;
        }

        int keyAt (juce::Point<float> p) const
        {
            for (int k = 0; k < numKeys; ++k)
                if (keyBounds ((Key) k).contains (p))
                    return k;
            return -1;
        }

        void scrollBy (float delta)
        {
            const float most = juce::jmax (0.0f, (float) getNumRows() * rowH - listInside().getHeight());
            scroll = juce::jlimit (0.0f, most, scroll + delta);
            repaint();
        }

        /** Scrolls just enough to show row `row`. */
        void showRow (int row)
        {
            const auto list = listInside();
            const auto r = rowOnPlate (row);
            if (r.getY() < list.getY())
                scrollBy (r.getY() - list.getY());
            else if (r.getBottom() > list.getBottom())
                scrollBy (r.getBottom() - list.getBottom());
        }

        void setHot (int row, int key, bool cross)
        {
            if (row == hotRow && key == hotKey && cross == crossHot)
                return;
            hotRow   = row;
            hotKey   = key;
            crossHot = cross;
            repaint();
        }

        static juce::String keyLegend (Key k)
        {
            switch (k)
            {
                case Key::save:       return "SAVE AS";
                case Key::update:     return "UPDATE";
                case Key::remove:     return "DELETE";
                case Key::importFile: return "IMPORT";
                case Key::exportFile: return "EXPORT";
                case Key::folder:     return "FOLDER";
            }
            return {};
        }

        void paintHeading (juce::Graphics& g, const juce::String& name, const juce::String& note, float y) const
        {
            const float s = scale();
            const auto& t = theme();
            const auto r = toView ({ pad, y, plateW - 2.0f * pad, headH });
            g.setFont (Fonts::legend (10.0f * s, true, 0.16f));
            Draw::engravedText (g, name, r, juce::Justification::centredLeft, t.inkMuted, t, s);
            if (note.isNotEmpty())
            {
                g.setFont (Fonts::legend (10.0f * s, false, 0.02f));
                g.setColour (t.inkMuted);
                g.drawText (Fonts::fitted (g.getCurrentFont(), note, r.getWidth() * 0.6f), r,
                            juce::Justification::centredRight, false);
            }
        }

        void paintRowTag (juce::Graphics& g, int row, juce::Rectangle<float>& inner, float s, const Theme& t) const
        {
            juce::String tag;
            float width = 0.0f;
            if (row == 0)
            {
                tag = "DEFAULT SOUND";
                width = 80.0f;
            }
            else if (isFactory (row))
            {
                tag = "FACTORY";
                width = 52.0f;
            }
            if (tag.isEmpty())
                return;
            g.setFont (Fonts::legend (9.0f * s, true, 0.14f));
            g.setColour (t.switchIdle.withAlpha (0.55f));
            g.drawText (tag, inner.removeFromRight (width * s), juce::Justification::centredRight, false);
        }

        void paintList (juce::Graphics& g, float s, const Theme& t) const
        {
            const auto window = toView (listWindow());
            Draw::recess (g, window, 3.0f * s, t.window, t, s);

            juce::Graphics::ScopedSaveState saved (g);
            g.reduceClipRegion (toView (listInside()).toNearestInt());
            for (int row = 0; row < getNumRows(); ++row)
            {
                const auto r = toView (rowOnPlate (row));
                if (r.getBottom() < window.getY() || r.getY() > window.getBottom())
                    continue;
                const bool on = isRowCurrent (row);
                if (row == hotRow)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.07f));
                    g.fillRoundedRectangle (r.reduced (1.0f * s), 2.0f * s);
                }
                if (row == 1)   // a hairline sets Init apart from the presets
                {
                    g.setColour (juce::Colours::white.withAlpha (0.08f));
                    g.fillRect (r.withHeight (Draw::hairline (s)).withTrimmedLeft (8.0f * s).withTrimmedRight (8.0f * s));
                }

                auto inner = r.reduced (8.0f * s, 0.0f);
                const auto lamp = inner.removeFromLeft (12.0f * s);
                if (on)
                {
                    Draw::statusLamp (g, lamp.getCentre(), 6.0f * s, t.ledStatus, s);
                }
                else
                {
                    g.setColour (t.keyLampOff);
                    g.fillEllipse (juce::Rectangle (5.0f * s, 5.0f * s).withCentre (lamp.getCentre()));
                }
                inner.removeFromLeft (6.0f * s);
                paintRowTag (g, row, inner, s, t);

                g.setFont (Fonts::legend (12.0f * s, on, 0.04f));
                g.setColour (on || row == hotRow ? t.keyLegend : t.switchIdle);
                g.drawText (Fonts::fitted (g.getCurrentFont(), getRowName (row), inner.getWidth()), inner,
                            juce::Justification::centredLeft, false);
            }

            // A thin bar at the right when the list scrolls.
            const auto inside = listInside();
            const float total = (float) getNumRows() * rowH;
            if (total > inside.getHeight())
            {
                const float h = inside.getHeight() * inside.getHeight() / total;
                const float y = inside.getY() + (inside.getHeight() - h) * scroll / (total - inside.getHeight());
                g.setColour (t.switchIdle.withAlpha (0.35f));
                g.fillRoundedRectangle (toView ({ inside.getRight() - 4.0f, y, 2.5f, h }), 1.25f * s);
            }
        }

        void paintKey (juce::Graphics& g, Key k, float s, const Theme& t) const
        {
            const auto r = keyBounds (k);
            const bool enabled = isKeyEnabled (k);
            const bool down = enabled && pressedKey == (int) k && hotKey == (int) k;
            juce::Graphics::ScopedSaveState saved (g);
            if (! enabled)
                g.setOpacity (0.45f);
            Draw::key (g, r, down, t, s);
            if (enabled && hotKey == (int) k && ! down)
            {
                g.setColour (juce::Colours::white.withAlpha (0.05f));
                g.fillRoundedRectangle (r, 3.0f * s);
            }
            g.setFont (Fonts::legend (9.5f * s, true, 0.14f));
            g.setColour (t.keyLegend);
            g.drawText (keyLegend (k), r.translated (0.0f, down ? 1.0f * s : 0.0f), juce::Justification::centred, false);
        }

        void paintCross (juce::Graphics& g, float s, const Theme& t) const
        {
            const auto c = closeBounds().getCentre();
            const float arm = 4.2f * s;
            juce::Path cross;
            cross.startNewSubPath (c.x - arm, c.y - arm);
            cross.lineTo (c.x + arm, c.y + arm);
            cross.startNewSubPath (c.x + arm, c.y - arm);
            cross.lineTo (c.x - arm, c.y + arm);
            g.setColour (crossHot ? t.inkStrong : t.ink);
            g.strokePath (cross, juce::PathStrokeType (1.6f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        PresetManager&          presets;
        Handlers                handlers;
        const float             designWidth;
        float                   anchorY = 50.0f;   // design pixels: the plate's top
        juce::Array<juce::File> files;
        juce::String            current;
        float scroll     = 0.0f;   // design pixels
        int   hotRow     = -1;
        int   hotKey     = -1;
        int   pressedKey = -1;
        bool  crossHot   = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetsPanel)
    };
}
