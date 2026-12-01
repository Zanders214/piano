#include "ZandersLookAndFeel.h"

namespace Zanders
{
    LookAndFeel::LookAndFeel()
    {
        applyTheme();
        ThemeManager::get().addListener (this);
    }

    LookAndFeel::~LookAndFeel()
    {
        if (auto* manager = ThemeManager::getInstanceWithoutCreating())
            manager->removeListener (this);
    }

    void LookAndFeel::applyTheme()
    {
        const auto& t = theme();

        setColour (juce::ResizableWindow::backgroundColourId, t.plateMid);

        setColour (juce::PopupMenu::backgroundColourId, t.plateMid);
        setColour (juce::PopupMenu::textColourId, t.ink);
        setColour (juce::PopupMenu::headerTextColourId, t.inkMuted);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, t.keyTop);
        setColour (juce::PopupMenu::highlightedTextColourId, t.keyLegend);

        setColour (juce::TooltipWindow::backgroundColourId, t.window);
        setColour (juce::TooltipWindow::textColourId, t.keyLegend);
        setColour (juce::TooltipWindow::outlineColourId, t.keyEdge);

        setColour (juce::TextEditor::backgroundColourId, t.window);
        setColour (juce::TextEditor::textColourId, t.keyLegend);
        setColour (juce::TextEditor::highlightColourId, t.ledAmber.withAlpha (0.35f));
        setColour (juce::TextEditor::highlightedTextColourId, t.keyLegend);
        setColour (juce::TextEditor::outlineColourId, t.keyEdge);
        setColour (juce::TextEditor::focusedOutlineColourId, t.ledAmber);
        setColour (juce::CaretComponent::caretColourId, t.keyLegend);

        setColour (juce::Label::textColourId, t.ink);
        setColour (juce::Label::textWhenEditingColourId, t.keyLegend);
        setColour (juce::Label::backgroundWhenEditingColourId, t.window);
        setColour (juce::Label::outlineWhenEditingColourId, t.ledAmber);

        setColour (juce::TextButton::buttonColourId, t.keyBottom);
        setColour (juce::TextButton::textColourOffId, t.keyLegend);
        setColour (juce::TextButton::textColourOnId, t.keyLegend);

        setColour (juce::AlertWindow::backgroundColourId, t.plateMid);
        setColour (juce::AlertWindow::textColourId, t.ink);
        setColour (juce::AlertWindow::outlineColourId, t.plateEdge);

        setColour (juce::ScrollBar::thumbColourId, t.inkMuted);
    }

    juce::Font LookAndFeel::keyFont (const juce::Button&, float heightPx) const
    {
        return Fonts::legend (heightPx * 11.0f / 18.0f, true, 0.14f);
    }

    void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                            bool highlighted, bool down)
    {
        const auto& t = theme();
        const float s = uiScale;
        const auto r = button.getLocalBounds().toFloat().reduced (0.5f * s);
        Draw::key (g, r, down, t, s);

        if (highlighted && ! down)
        {
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillRoundedRectangle (r, 3.0f * s);
        }
    }

    void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
    {
        const auto& t = theme();
        const float s    = uiScale;
        const auto  area = button.getLocalBounds().toFloat();
        const float k    = area.getHeight() / 18.0f;   // the key's own scale
        const auto  lamp = getLamp (button);

        const auto font = keyFont (button, area.getHeight());
        const auto text = button.getButtonText();
        const float tw  = Fonts::width (font, text);

        float lampW = 0.0f;
        if (lamp == Lamp::toggle)      lampW = 8.0f * k;
        else if (lamp == Lamp::status) lampW = 5.0f * k;
        const float gap   = lamp == Lamp::none ? 0.0f : 6.0f * k;
        const float left  = area.getCentreX() - (lampW + gap + tw) * 0.5f;
        const float cy    = area.getCentreY();

        if (lamp == Lamp::toggle)
            Draw::keyLamp (g, { left, cy - 1.5f * k, lampW, 3.0f * k }, button.getToggleState(), t, s);
        else if (lamp == Lamp::status)
            Draw::statusLamp (g, { left + lampW * 0.5f, cy }, lampW, t.ledStatus, s);

        auto colour = button.isColourSpecified (juce::TextButton::textColourOffId)
                          ? button.findColour (juce::TextButton::textColourOffId) : t.keyLegend;
        if (! button.isEnabled())
            colour = colour.withMultipliedAlpha (0.45f);

        g.setFont (font);
        g.setColour (colour);
        g.drawText (text, juce::Rectangle (left + lampW + gap, area.getY(), tw + 2.0f * s, area.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    void LookAndFeel::drawKnob (juce::Graphics& g, juce::Point<float> centre, float size, float angle, bool dial)
    {
        const auto& t = theme();

        // A main knob follows the design (128 px skirt in a 172 px footprint,
        // the rest for the scale); a small one fills more of its square.
        const float skirt = dial ? size * 128.0f / 172.0f : size * 0.84f;
        const float cap   = skirt * 92.0f / 128.0f;

        if (dial)
            Draw::dialScale (g, centre, size / 172.0f, t, uiScale);

        knobCache.draw (g, centre, skirt, cap, t);
        Draw::knobPointer (g, centre, skirt, cap, angle, t);
    }

    void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                                        float startAngle, float endAngle, juce::Slider& slider)
    {
        const auto bounds = juce::Rectangle (x, y, width, height).toFloat();
        const float size  = juce::jmin (bounds.getWidth(), bounds.getHeight());
        const float angle = startAngle + (endAngle - startAngle) * juce::jlimit (0.0f, 1.0f, position);
        drawKnob (g, bounds.getCentre(), size, angle, hasDial (slider));
    }

    void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                        float, float, juce::Slider::SliderStyle, juce::Slider&)
    {
        Draw::fader (g, juce::Rectangle (x, y, width, height).toFloat(), sliderPos, theme(), uiScale);
    }

    void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
    {
        const auto& t = theme();
        g.setGradientFill (juce::ColourGradient::vertical (t.plateTop, 0.0f, t.plateBottom, (float) height));
        g.fillAll();
        g.setColour (t.plateEdge);
        g.drawRect (0, 0, width, height);
    }

    juce::Font LookAndFeel::getPopupMenuFont()
    {
        return Fonts::legend (16.0f, false, 0.02f);
    }

    juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                        juce::Rectangle<int> parentArea)
    {
        // A tooltip is plain text in a window: wrap it at a readable width.
        const auto font = Fonts::legend (14.0f, false, 0.02f);
        juce::TextLayout layout;
        juce::AttributedString text;
        text.append (tipText, font, juce::Colours::white);
        layout.createLayoutWithBalancedLineLengths (text, 260.0f);

        const int w = (int) std::ceil (layout.getWidth()) + 16;
        const int h = (int) std::ceil (layout.getHeight()) + 10;
        return juce::Rectangle (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
            .constrainedWithin (parentArea);
    }

    void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
    {
        const auto& t = theme();
        const auto r = juce::Rectangle (width, height).toFloat();
        g.setColour (t.window);
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (t.keyEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);

        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (text, Fonts::legend (14.0f, false, 0.02f), t.keyLegend);
        juce::TextLayout layout;
        layout.createLayoutWithBalancedLineLengths (s, (float) width - 16.0f);
        layout.draw (g, r.reduced (8.0f, 5.0f));
    }

    void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
    {
        Draw::recess (g, juce::Rectangle (width, height).toFloat().withTrimmedBottom (1.0f), 2.0f * uiScale,
                      editor.findColour (juce::TextEditor::backgroundColourId), theme(), uiScale, { false, false });
    }

    void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
    {
        if (! editor.isEnabled())
            return;
        const bool focused = editor.hasKeyboardFocus (true) && ! editor.isReadOnly();
        g.setColour (editor.findColour (focused ? juce::TextEditor::focusedOutlineColourId
                                                : juce::TextEditor::outlineColourId));
        g.drawRoundedRectangle (juce::Rectangle (width, height).toFloat().withTrimmedBottom (1.0f).reduced (0.5f),
                                2.0f * uiScale, focused ? 1.5f : 1.0f);
    }

    void LookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool, bool)
    {
        const auto& t = theme();
        const auto size = (float) juce::jmin (w, h);
        for (int step = 1; step <= 3; ++step)
        {
            const float i = 0.3f * (float) step;
            g.setColour (t.grooveLine);
            g.drawLine ((float) w - size * i, (float) h, (float) w, (float) h - size * i, 1.0f);
            g.setColour (t.bevelLight);
            g.drawLine ((float) w - size * i + 1.0f, (float) h, (float) w, (float) h - size * i + 1.0f, 1.0f);
        }
    }
}
