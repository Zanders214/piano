#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>

#include "ZandersLookAndFeel.h"
#include "ZandersPresetManager.h"
#include "ZandersPresetsPanel.h"

namespace Zanders
{
    /**
        A small plate over the editor (drawn inside it rather than as a window
        of its own, which a host could put behind itself), with a title, what
        the prompt shows (contentHeight() design pixels tall) and a CANCEL and
        a confirm key. Return confirms, Escape cancels.
    */
    class PresetPrompt : public juce::Component
    {
    public:
        PresetPrompt (const juce::String& titleText, const juce::String& confirmText, float contentHeight, float faceWidth)
            : title (titleText), contentUnits (contentHeight), designWidth (faceWidth)
        {
            for (auto* b : { &confirmButton, &cancelButton })
            {
                LookAndFeel::setLamp (*b, LookAndFeel::Lamp::none);
                addAndMakeVisible (*b);
            }
            cancelButton.setButtonText ("CANCEL");
            cancelButton.onClick  = [this] { finish (0); };
            confirmButton.setButtonText (confirmText);
            confirmButton.onClick = [this] { finish (1); };
            setWantsKeyboardFocus (true);
        }

        /** Called with 1 to confirm, 0 to cancel. It may delete the prompt. */
        void setOnFinish (std::function<void (int)> callback) { onFinish = std::move (callback); }

        juce::TextButton& confirm() noexcept { return confirmButton; }

        virtual void focus()
        {
            if (isShowing())
                grabKeyboardFocus();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::returnKey) { finish (1); return true; }
            if (key == juce::KeyPress::escapeKey) { finish (0); return true; }
            return false;
        }

        void paint (juce::Graphics& g) override
        {
            const float s = scale();
            const auto& t = theme();
            g.fillAll (juce::Colours::black.withAlpha (0.6f));

            const auto r = panel.toFloat();
            juce::Path shape;
            shape.addRoundedRectangle (r, 6.0f * s);
            juce::DropShadow (juce::Colours::black.withAlpha (0.6f), juce::roundToInt (24.0f * s), { 0, juce::roundToInt (8.0f * s) })
                .drawForPath (g, shape);
            Draw::faceplate (g, r, t, s);

            g.setFont (Fonts::legend (11.0f * s, true, 0.16f));
            Draw::engravedText (g, title, titleArea.toFloat(), juce::Justification::centredLeft, t.ink, t, s);
            paintContent (g);
        }

        void resized() override
        {
            panel = getLocalBounds().withSizeKeepingCentre (px (260.0f), px (78.0f + contentUnits));
            auto area = panel.reduced (px (14.0f), px (12.0f));
            titleArea = area.removeFromTop (px (14.0f));
            area.removeFromTop (px (8.0f));
            content = area.removeFromTop (px (contentUnits));
            area.removeFromTop (px (10.0f));
            auto row = area.removeFromTop (px (18.0f));
            confirmButton.setBounds (row.removeFromRight (px (84.0f)));
            row.removeFromRight (px (8.0f));
            cancelButton.setBounds (row.removeFromRight (px (84.0f)));
            layoutContent (scale());
        }

        void parentSizeChanged() override
        {
            if (const auto* parent = getParentComponent())
                setBounds (parent->getLocalBounds());
        }

    protected:
        /** Draws what the prompt shows into `content`. */
        virtual void paintContent (juce::Graphics&) const
        {
            // Nothing by default: a prompt may only lay out child components.
        }

        /** Lays out what the prompt shows in `content`, at scale `s`. */
        virtual void layoutContent (float)
        {
            // Nothing by default: a prompt may only paint its content.
        }

        float scale() const noexcept { return (float) getWidth() / designWidth; }
        int   px (float v) const     { return juce::roundToInt (v * scale()); }

        void finish (int result) const
        {
            if (result == 1 && ! confirmButton.isEnabled())
                return;
            if (onFinish != nullptr)
                onFinish (result);
        }

        /** Where what the prompt shows goes. */
        juce::Rectangle<int> getContentArea() const noexcept { return content; }

    private:
        juce::Rectangle<int> content;
        const juce::String   title;
        const float          contentUnits;
        const float          designWidth;
        juce::TextButton     confirmButton;
        juce::TextButton     cancelButton;
        juce::Rectangle<int> panel;
        juce::Rectangle<int> titleArea;
        std::function<void (int)> onFinish;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetPrompt)
    };

    /** Asks for a preset's name. SAVE reads REPLACE when a preset of that name exists. */
    class PresetNamePrompt final : public PresetPrompt
    {
    public:
        PresetNamePrompt (const PresetManager& p, const juce::String& name, float faceWidth)
            : PresetPrompt ("SAVE PRESET", "SAVE", 26.0f, faceWidth), presets (p)
        {
            nameField.setText (name, false);
            nameField.setSelectAllWhenFocused (true);
            nameField.onReturnKey  = [this] { finish (1); };
            nameField.onEscapeKey  = [this] { finish (0); };
            nameField.onTextChange = [this] { update(); };
            addAndMakeVisible (nameField);
            update();
        }

        juce::TextEditor& field() noexcept { return nameField; }

        void focus() override
        {
            if (isShowing())
                nameField.grabKeyboardFocus();
        }

    private:
        void layoutContent (float s) override
        {
            nameField.setFont (Fonts::legend (14.0f * s, false, 0.02f));
            nameField.setIndents (juce::roundToInt (6.0f * s), juce::roundToInt (5.0f * s));
            nameField.setBounds (getContentArea());
        }

        void update()
        {
            const auto name = nameField.getText().trim();
            confirm().setButtonText (name.isNotEmpty() && presets.fileFor (name).existsAsFile() ? "REPLACE" : "SAVE");
            confirm().setEnabled (juce::File::createLegalFileName (name).isNotEmpty());
        }

        const PresetManager& presets;
        juce::TextEditor     nameField;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetNamePrompt)
    };

    /** Asks before a preset is deleted, naming it. */
    class PresetDeletePrompt final : public PresetPrompt
    {
    public:
        PresetDeletePrompt (const juce::String& presetName, float faceWidth)
            : PresetPrompt ("DELETE PRESET", "DELETE", 32.0f, faceWidth), name (presetName)
        {
        }

        const juce::String& getPresetName() const noexcept { return name; }

        /** The question asked. */
        juce::String getMessage() const { return "Delete \"" + name + "\" from your presets? This can't be undone."; }

    private:
        void paintContent (juce::Graphics& g) const override
        {
            g.setFont (Fonts::legend (13.0f * scale(), false, 0.02f));
            g.setColour (theme().ink);
            g.drawFittedText (getMessage(), getContentArea(), juce::Justification::centredLeft, 2, 1.0f);
        }

        const juce::String name;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetDeletePrompt)
    };

    /**
        PresetWindow (Zanders Plugins Designs): the black window in the header,
        an arrow at each end. The name of the preset in use (PRESETS before
        there is one) sits between the arrows; they load the one before or
        after it in the library (Init, then A-Z), round the ends. The name opens the
        PresetsPanel over the editor, whose keys save (asking for a name),
        update, delete (asking first), import and export preset files and show
        the folder.

        `faceWidth` is the editor's width at 1x: the panel and prompts are
        laid out in those design pixels.
    */
    class PresetWindow final : public juce::Component
    {
    public:
        PresetWindow (PresetManager& p, float faceWidth) : presets (p), designWidth (faceWidth)
        {
            setComponentID ("presets");
            for (auto* b : { &previous, &next, &name })
                addAndMakeVisible (*b);
            previous.setTitle ("Previous preset");
            next.setTitle ("Next preset");
            previous.onClick = [this] { step (-1); };
            next.onClick     = [this] { step (1); };
            name.onClick     = [this] { openPanel(); };
            name.setTooltip ("Presets: load, save, update or delete one, or import and export preset files.");
            previous.setTooltip ("The previous preset");
            next.setTooltip ("The next preset");
            refresh();
        }

        ~PresetWindow() override
        {
            prompt.reset();
            panel.reset();
        }

        void paint (juce::Graphics& g) override
        {
            const auto& t = theme();
            const float k = (float) getHeight() / 18.0f;
            const float bevel = juce::jmax (1.0f, k);
            const auto r = getLocalBounds().toFloat().withTrimmedBottom (bevel);
            Draw::recess (g, r, 3.0f * k, t.window, t, k);

            if (name.isOver() || name.isDown())
            {
                g.setColour (juce::Colours::white.withAlpha (name.isDown() ? 0.08f : 0.05f));
                g.fillRect (name.getBounds().toFloat().withTrimmedBottom (bevel));
            }
            for (const auto* arrow : { &previous, &next })
            {
                const auto a = arrow->getBounds().toFloat().withTrimmedBottom (bevel);
                if (arrow->isOver() || arrow->isDown())
                {
                    g.setColour (juce::Colours::white.withAlpha (arrow->isDown() ? 0.08f : 0.05f));
                    g.fillRoundedRectangle (a, 3.0f * k);
                }
                // A 4 x 8 px chevron.
                const auto c = a.getCentre();
                const float d = arrow == &previous ? 1.0f : -1.0f;
                juce::Path chevron;
                chevron.startNewSubPath (c.x + 2.0f * k * d, c.y - 4.0f * k);
                chevron.lineTo (c.x - 2.0f * k * d, c.y);
                chevron.lineTo (c.x + 2.0f * k * d, c.y + 4.0f * k);
                g.setColour (arrow->isOver() ? t.keyLegend : t.switchIdle);
                g.strokePath (chevron, juce::PathStrokeType (1.5f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            g.setFont (windowFont ((float) getHeight()));
            g.setColour (t.keyLegend);
            g.drawText (label, name.getBounds().toFloat().withTrimmedBottom (bevel), juce::Justification::centred, false);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            const int arrowW = juce::roundToInt ((float) getHeight() * 1.05f);
            previous.setBounds (r.removeFromLeft (arrowW));
            next.setBounds (r.removeFromRight (arrowW));
            name.setBounds (r);
            fitLabel();
        }

        /** Follows the current preset's name, however it was loaded. From the editor's timer. */
        void refresh()
        {
            const auto current = presets.getCurrentName();
            if (current == shownName)
                return;
            shownName = current;
            fitLabel();
            reloadPanel();
        }

        /** The name shown (upper case, shortened to fit). */
        const juce::String& getLabel() const noexcept { return label; }

        juce::Button& previousArrow() noexcept { return previous; }
        juce::Button& nextArrow() noexcept     { return next; }
        juce::Button& nameKey() noexcept       { return name; }

        /** Loads the preset `delta` places from the one in use, in the
            library's order: Init, then every preset A-Z, round the ends. So
            with none in use (Init), › loads the first preset and ‹ the last. */
        void step (int delta)
        {
            presets.installFactoryPresets();   // the first time only
            const auto files = presets.getPresets();

            // Place 0 is Init; a name that isn't in the folder counts as Init too.
            int index = 0;
            for (int i = 0; i < files.size(); ++i)
                if (files[i].getFileNameWithoutExtension() == presets.getCurrentName())
                    index = i + 1;
            const int count = files.size() + 1;

            if (const int to = ((index + delta) % count + count) % count; to == 0)
                presets.loadInit();
            else
                report (presets.load (files[to - 1]), "Couldn't load that preset");
            refresh();
        }

        /** Opens the presets panel over the editor, its top just under this window. */
        PresetsPanel& openPanel()
        {
            auto* editor = face();
            PresetsPanel::Handlers handlers;
            handlers.load = [this] (const juce::File& file)
            {
                if (file == juce::File())
                    presets.loadInit();
                else
                    report (presets.load (file), "Couldn't load that preset");
                refresh();
            };
            handlers.key    = [this] (PresetsPanel::Key key) { press (key); };
            handlers.closed = [this] { closePanelSoon(); };
            panel = std::make_unique<PresetsPanel> (presets, std::move (handlers), designWidth);
            editor->addAndMakeVisible (*panel);
            panel->setBounds (editor->getLocalBounds());
            const float s = (float) editor->getWidth() / designWidth;
            panel->setAnchor ((float) editor->getLocalArea (this, getLocalBounds()).getBottom() / s + 6.0f);
            panel->focus();
            return *panel;
        }

        void closePanel() { panel.reset(); }

        /** Closes the panel once the call that asked for it has returned (it may be the panel's own). */
        void closePanelSoon()
        {
            juce::Component::SafePointer<PresetWindow> safe (this);
            juce::MessageManager::callAsync ([safe]
            {
                if (auto* window = safe.getComponent())
                    window->closePanel();
            });
        }

        PresetsPanel* getPanel() noexcept { return panel.get(); }

        /** What a panel key does. */
        void press (PresetsPanel::Key key)
        {
            using Key = PresetsPanel::Key;
            switch (key)
            {
                case Key::save:       startNaming(); break;
                case Key::update:     report (presets.update(), "Couldn't update the preset"); break;
                case Key::remove:     startDeleting(); break;
                case Key::importFile: chooseImportFile(); break;
                case Key::exportFile: chooseExportFile(); break;
                case Key::folder:     presets.getFolder().revealToUser(); break;
            }
            refresh();
            reloadPanel();
        }

        /** Opens the name prompt over the editor (and the panel), offering the
            current name; it saves on SAVE. */
        PresetNamePrompt& startNaming()
        {
            auto& naming = show (std::make_unique<PresetNamePrompt> (presets, shownName, designWidth));
            naming.setOnFinish ([this] (int result) { finishLater (result); });
            return naming;
        }

        /** Asks over the editor before deleting the current preset (nothing if it isn't saved). */
        PresetDeletePrompt* startDeleting()
        {
            if (! presets.currentIsSaved())
                return nullptr;
            auto& deleting = show (std::make_unique<PresetDeletePrompt> (presets.getCurrentName(), designWidth));
            deleting.setOnFinish ([this] (int result) { finishLater (result); });
            return &deleting;
        }

        PresetNamePrompt*   getNamePrompt() noexcept   { return dynamic_cast<PresetNamePrompt*> (prompt.get()); }
        PresetDeletePrompt* getDeletePrompt() noexcept { return dynamic_cast<PresetDeletePrompt*> (prompt.get()); }

        /** Closes the open prompt: 1 saves or deletes, 0 cancels. */
        void finishPrompt (int result)
        {
            if (auto* naming = getNamePrompt())
            {
                const auto newName = naming->field().getText();
                prompt.reset();
                if (result == 1)
                    report (presets.save (newName), "Couldn't save the preset");
            }
            else if (const auto* deleting = getDeletePrompt())
            {
                const auto doomed = deleting->getPresetName();
                prompt.reset();
                if (result == 1)
                    report (presets.remove (doomed), "Couldn't delete the preset");
            }
            refresh();
            reloadPanel();
            if (panel != nullptr)
                panel->focus();
        }

    private:
        /** A part of the window that clicks: the window paints it. */
        struct Zone final : public juce::Button
        {
            Zone() : juce::Button ({}) {}
            void paintButton (juce::Graphics&, bool, bool) override
            {
                // Drawn by PresetWindow::paint.
            }
            void buttonStateChanged() override
            {
                if (auto* parent = getParentComponent())
                    parent->repaint();
            }
        };

        /** Puts a prompt over the editor, replacing any other. */
        template <typename Prompt>
        Prompt& show (std::unique_ptr<Prompt> made)
        {
            auto& shown = *made;
            prompt = std::move (made);
            auto* editor = face();
            editor->addAndMakeVisible (shown);
            shown.setBounds (editor->getLocalBounds());
            shown.focus();
            return shown;
        }

        /** A prompt's keys call back from inside themselves: close it after they return. */
        void finishLater (int result)
        {
            juce::Component::SafePointer<PresetWindow> safe (this);
            juce::MessageManager::callAsync ([safe, result]
            {
                if (auto* window = safe.getComponent())
                    window->finishPrompt (result);
            });
        }

        /** The editor the prompts and the panel go over (in a standalone app, not its window). */
        juce::Component* face()
        {
            if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())
                return editor;
            return getTopLevelComponent();
        }

        void reloadPanel()
        {
            if (panel != nullptr)
                panel->reload();
        }

        void fitLabel()
        {
            const auto text = shownName.isEmpty() ? juce::String ("PRESETS") : shownName.toUpperCase();
            name.setTitle ("Presets: " + (shownName.isEmpty() ? juce::String ("none in use") : shownName));
            label = name.getWidth() > 0 ? Fonts::fitted (windowFont ((float) getHeight()), text, (float) name.getWidth() - 4.0f)
                                        : text;
            repaint();
        }

        void chooseExportFile()
        {
            const auto& config = presets.getConfig();
            const auto fileName = shownName.isNotEmpty() ? shownName : config.pluginName + " preset";
            chooser = std::make_unique<juce::FileChooser> ("Export the preset",
                                                           juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                                                               .getChildFile (juce::File::createLegalFileName (fileName) + config.fileExtension),
                                                           "*" + config.fileExtension);
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                    | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [safe = juce::Component::SafePointer (this)] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult() != juce::File())
                    report (safe->presets.exportTo (fc.getResult()), "Couldn't export the preset");
            });
        }

        void chooseImportFile()
        {
            chooser = std::make_unique<juce::FileChooser> ("Import a preset", juce::File(), "*" + presets.getConfig().fileExtension);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safe = juce::Component::SafePointer (this)] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult().existsAsFile())
                {
                    report (safe->presets.importFrom (fc.getResult()), "Couldn't import that preset");
                    safe->refresh();
                    safe->reloadPanel();
                }
            });
        }

        static void report (const juce::String& error, const juce::String& title)
        {
            if (error.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, error);
        }

        // legend-window: 11 px at the window's 18 px height, 0.12 em.
        static juce::Font windowFont (float heightPx) { return Fonts::legend (11.0f * heightPx / 18.0f, true, 0.12f); }

        PresetManager&                     presets;
        const float                        designWidth;
        Zone                               previous;
        Zone                               next;
        Zone                               name;
        std::unique_ptr<PresetPrompt>      prompt;   // naming or deleting, over the editor
        std::unique_ptr<PresetsPanel>      panel;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::String                       shownName { "?" };   // forces the first label
        juce::String                       label;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetWindow)
    };
}
