#pragma once

// FH Viewer: Bausteine der Oberfläche im Look der Faderhaus-App (flach, ruhig, Seitenleiste, Karten, Pillen ohne
// Rahmen). Farben und Maße nach den App-Tokens des Faderhaus-Designsystems (Graphit / Kappe / Tinte, Abstufungen über
// Deckkraft), Schrift Source Sans 3. Hell und Dunkel mit gleicher Geometrie, folgt Windows (ds::isDark()).
//
// Alle Bausteine lesen ihren Parameter beim Zeichnen; der Editor zeichnet die sichtbare Seite im Takt neu. Geändert
// wird über pro::ParamRef (Gesten für Host-Automation und Undo).

#include "FhPro.h"
#include "ViewerProcessor.h"

namespace viewerui::app
{
    namespace pro = pb::pro;
    using juce::Colour;
    using juce::Rectangle;

    //==============================================================================
    struct Theme
    {
        bool dark = true;
        Colour sidebarBg, sidebarLine, contentBg;
        Colour textTitle, textBody, textLabel;
        Colour cardBg, line, lineStrong;
        Colour fill, fillHover, fillPress, fillSoft;
        Colour navSelected, segSelected, segSelectedShadow;
        Colour primary, primaryHover, onPrimary;
        Colour surface, surfaceRing;
        Colour wellTop, wellBottom;
        Colour statusOk { 0xFF4CC98A }, statusErr { 0xFFFF5B4F };
        Colour accent;   // Farbe des Viewers: Schieber, Auswahl, Fortschritt

        static const Theme& get()
        {
            static const Theme light = make (false), darkTheme = make (true);
            return ds::isDark() ? darkTheme : light;
        }

    private:
        static Colour c (juce::uint32 rgb)              { return Colour (0xFF000000 | rgb); }
        static Colour a (juce::uint32 rgb, float alpha) { return Colour (0xFF000000 | rgb).withAlpha (alpha); }

        static Theme make (bool isDark)
        {
            constexpr juce::uint32 graphit = 0x232528, graphitHell = 0x4A4D53, kappe = 0xE6E8EB, tinte = 0x25282C;
            Theme t;
            t.dark = isDark;
            if (! isDark)
            {
                t.sidebarBg = c (0xEFF0F2);   t.sidebarLine = a (tinte, 0.09f);   t.contentBg = c (0xFFFFFF);
                t.textTitle = c (tinte);      t.textBody = c (0x33363B);          t.textLabel = c (0x6B6E74);
                t.cardBg = c (0xF5F6F7);      t.line = a (tinte, 0.09f);          t.lineStrong = a (tinte, 0.14f);
                t.fill = a (tinte, 0.065f);   t.fillHover = a (tinte, 0.10f);     t.fillPress = a (tinte, 0.14f);   t.fillSoft = a (tinte, 0.04f);
                t.navSelected = a (tinte, 0.085f);
                t.segSelected = c (0xFFFFFF); t.segSelectedShadow = a (0x000000, 0.12f);
                t.primary = c (tinte);        t.primaryHover = c (0x33363B);      t.onPrimary = c (0xFFFFFF);
                t.surface = c (0xFFFFFF);     t.surfaceRing = a (tinte, 0.14f);
                t.wellTop = c (0x101215);     t.wellBottom = c (0x1B1E22);
                t.accent = viewer::accentLight();
            }
            else
            {
                t.sidebarBg = c (graphit);    t.sidebarLine = a (kappe, 0.08f);   t.contentBg = c (0x1C1D1F);
                t.textTitle = c (kappe);      t.textBody = c (0xD3D5D9);          t.textLabel = c (0x9C9FA5);
                t.cardBg = c (0x27292C);      t.line = a (kappe, 0.08f);          t.lineStrong = a (kappe, 0.13f);
                t.fill = a (kappe, 0.08f);    t.fillHover = a (kappe, 0.12f);     t.fillPress = a (kappe, 0.16f);   t.fillSoft = a (kappe, 0.05f);
                t.navSelected = a (kappe, 0.10f);
                t.segSelected = c (graphitHell); t.segSelectedShadow = a (0x000000, 0.35f);
                t.primary = c (kappe);        t.primaryHover = c (0xF2F3F5);      t.onPrimary = c (graphit);
                t.surface = c (0x26282B);     t.surfaceRing = a (kappe, 0.13f);
                t.wellTop = c (0x08090A);     t.wellBottom = c (0x121417);
                t.accent = viewer::accentDark();
            }
            return t;
        }
    };

    namespace metrics
    {
        constexpr int sidebarW = 212, headerH = 60, pagePad = 24, gap = 16;
        constexpr int navH = 34, ctlH = 32, rowGap = 12, labelH = 18;
        constexpr float cardRadius = 14.0f, navRadius = 7.0f, segRadius = 9.0f, segTabRadius = 7.0f, tileRadius = 10.0f;
    }

    inline juce::Font uiFont (float px, pro::Weight w = pro::Weight::regular)   { return pro::font (px, w); }

    inline void text (juce::Graphics& g, const juce::String& s, Rectangle<float> r, float px, Colour colour,
                      pro::Weight w = pro::Weight::regular, juce::Justification j = juce::Justification::centredLeft)
    {
        pro::drawText (g, s, r, uiFont (px, w), colour, j);
    }

    inline void fillCard (juce::Graphics& g, Rectangle<float> r)
    {
        g.setColour (Theme::get().cardBg);
        g.fillRoundedRectangle (r, metrics::cardRadius);
    }

    //==============================================================================
    /** Menüs im App-Look (Auswahl-Pillen). */
    class MenuLook : public juce::LookAndFeel_V4
    {
    public:
        void apply()
        {
            const auto& t = Theme::get();
            setColour (juce::PopupMenu::backgroundColourId, t.surface);
            setColour (juce::PopupMenu::textColourId, t.textBody);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, t.fillHover);
            setColour (juce::PopupMenu::highlightedTextColourId, t.textTitle);
            setColour (juce::PopupMenu::headerTextColourId, t.textLabel);
            setColour (juce::TooltipWindow::backgroundColourId, t.surface);
            setColour (juce::TooltipWindow::textColourId, t.textBody);
            setColour (juce::TooltipWindow::outlineColourId, t.surfaceRing);
            setColour (juce::ScrollBar::thumbColourId, t.lineStrong);
        }
        void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
        {
            g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
            g.fillRoundedRectangle (0.0f, 0.0f, (float) w, (float) h, 9.0f);
        }
        void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
        {
            if (e.hasKeyboardFocus (true))
            {
                g.setColour (e.findColour (juce::TextEditor::focusedOutlineColourId));
                g.drawRoundedRectangle (1.0f, 1.0f, (float) w - 2.0f, (float) h - 2.0f, 8.0f, 1.5f);
            }
        }
        juce::Font getPopupMenuFont() override   { return uiFont (14.0f); }
        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            const auto& t = Theme::get();
            g.fillAll (t.surface);
            g.setColour (t.surfaceRing);
            g.drawRect (0, 0, w, h, 1);
        }
    };

    //==============================================================================
    /** Basis: Überfahren merken, Tooltip. */
    class Widget : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        void mouseEnter (const juce::MouseEvent&) override   { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override    { hover = false; hoverIndex = -1; repaint(); }
    protected:
        bool hover = false;
        int hoverIndex = -1;
    };

    /** Überschrift einer Gruppe bzw. Beschriftung (Schlüssel aus dem Wörterbuch). */
    class Label : public juce::Component
    {
    public:
        enum class Style { label, heading, body };
        explicit Label (juce::String keyToUse, Style s = Style::label) : key (std::move (keyToUse)), style (s)   { setInterceptsMouseClicks (false, false); }

        juce::String key, plain;   // plain: fertiger Text statt Schlüssel
        Style style;
        bool accent = false;

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const auto s = plain.isNotEmpty() ? plain : pb::tr (key);
            const auto r = getLocalBounds().toFloat();
            if (style == Style::heading)
                text (g, s, r, 17.0f, t.textTitle, pro::Weight::bold);
            else if (style == Style::body)
            {
                g.setColour (accent ? t.accent : t.textLabel);
                g.setFont (uiFont (13.0f));
                g.drawFittedText (s, getLocalBounds(), juce::Justification::topLeft, juce::jmax (1, getHeight() / 17), 1.0f);
            }
            else
                text (g, s, r, 12.5f, t.textLabel, pro::Weight::semiBold);
        }
    };

    //==============================================================================
    /** Pille mit Text: Zweitknopf (gefüllt, ohne Rahmen) oder Hauptaktion. */
    class PillButton : public Widget
    {
    public:
        PillButton (juce::String keyToUse, std::function<void()> click, bool isPrimary = false)
            : key (std::move (keyToUse)), onClick (std::move (click)), primary (isPrimary) {}

        juce::String key;
        std::function<void()> onClick;
        std::function<bool()> isOn;          // gefüllt in Akzent (z.B. Aufnahme läuft)
        std::function<juce::String()> textFn; // eigener Text statt Schlüssel
        bool primary = false, enabled = true, blink = false;
        Colour dot;                          // Punkt vor dem Text (transparent = keiner)

        juce::String shownText() const   { return textFn != nullptr ? textFn() : pb::tr (key); }
        int preferredWidth() const
        {
            return juce::roundToInt (pro::textWidth (uiFont (13.5f, pro::Weight::semiBold), shownText())) + 30 + (dot.isTransparent() ? 0 : 14);
        }

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            auto r = getLocalBounds().toFloat();
            const bool on = isOn != nullptr && isOn();
            Colour bg = primary ? (hover ? t.primaryHover : t.primary) : (down ? t.fillPress : hover ? t.fillHover : t.fill);
            Colour fg = primary ? t.onPrimary : t.textTitle;
            if (on)
            {
                bg = dot.isTransparent() ? t.accent : dot;
                fg = juce::Colours::white;
            }
            if (! enabled)
            {
                bg = t.fillSoft;
                fg = t.textLabel.withAlpha (0.6f);
            }
            g.setColour (bg);
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            auto textArea = r;
            if (! dot.isTransparent())
            {
                const float w = pro::textWidth (uiFont (13.5f, pro::Weight::semiBold), shownText()) + 14.0f;
                auto inner = r.withSizeKeepingCentre (w, r.getHeight());
                const bool lit = on || (blink && (juce::Time::getMillisecondCounter() / 400) % 2 == 0);
                g.setColour (on ? juce::Colours::white : lit ? dot : dot.withAlpha (0.55f));
                g.fillEllipse (inner.getX(), r.getCentreY() - 3.5f, 7.0f, 7.0f);
                textArea = inner.withTrimmedLeft (14.0f);
            }
            text (g, shownText(), textArea, 13.5f, fg, pro::Weight::semiBold, juce::Justification::centred);
        }
        void mouseDown (const juce::MouseEvent&) override   { down = true; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            down = false;
            repaint();
            if (enabled && onClick != nullptr && getLocalBounds().contains (e.getPosition()))
                onClick();
        }
    private:
        bool down = false;
    };

    //==============================================================================
    /** Segment-Umschalter an einem Auswahl-Parameter (oder mit eigenen Einträgen). */
    class Segmented : public Widget
    {
    public:
        Segmented (juce::AudioProcessorValueTreeState& s, const juce::String& id) : param (std::make_unique<pro::ParamRef> (s, id)) {}
        Segmented (juce::StringArray itemKeys, std::function<int()> get, std::function<void (int)> set)
            : keys (std::move (itemKeys)), getIndex (std::move (get)), setIndex (std::move (set)) {}

        juce::StringArray items() const
        {
            if (param != nullptr)
                return param->choices();
            juce::StringArray out;
            for (auto& k : keys)
                out.add (pb::tr (k));
            return out;
        }
        int selected() const   { return param != nullptr ? juce::roundToInt (param->plain()) : getIndex(); }

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const auto r = getLocalBounds().toFloat();
            g.setColour (t.fill);
            g.fillRoundedRectangle (r, metrics::segRadius);
            const auto list = items();
            const int n = juce::jmax (1, list.size());
            const float w = (r.getWidth() - 4.0f) / (float) n;
            for (int i = 0; i < list.size(); ++i)
            {
                const Rectangle<float> tab (r.getX() + 2.0f + w * (float) i, r.getY() + 2.0f, w, r.getHeight() - 4.0f);
                const bool on = i == selected();
                if (on)
                {
                    g.setColour (t.segSelectedShadow);
                    g.fillRoundedRectangle (tab.translated (0.0f, 1.0f), metrics::segTabRadius);
                    g.setColour (t.segSelected);
                    g.fillRoundedRectangle (tab, metrics::segTabRadius);
                }
                else if (i == hoverIndex)
                {
                    g.setColour (t.fillSoft);
                    g.fillRoundedRectangle (tab, metrics::segTabRadius);
                }
                text (g, list[i], tab.reduced (4.0f, 0.0f), 13.5f, on ? t.textTitle : t.textBody, on ? pro::Weight::semiBold : pro::Weight::regular,
                      juce::Justification::centred);
            }
        }
        void mouseMove (const juce::MouseEvent& e) override   { hoverIndex = indexAt (e.x); repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int i = indexAt (e.x);
            if (i < 0)
                return;
            if (param != nullptr)
                param->setOncePlain ((float) i);
            else
                setIndex (i);
            repaint();
        }
    private:
        int indexAt (int x) const
        {
            const int n = items().size();
            return n > 0 ? juce::jlimit (0, n - 1, (x - 2) * n / juce::jmax (1, getWidth() - 4)) : -1;
        }
        std::unique_ptr<pro::ParamRef> param;
        juce::StringArray keys;
        std::function<int()> getIndex;
        std::function<void (int)> setIndex;
    };

    //==============================================================================
    /** Auswahl-Pille: Name links, Wert rechts, öffnet die Liste. */
    class Select : public Widget
    {
    public:
        Select (juce::AudioProcessorValueTreeState& s, const juce::String& id, MenuLook& look) : param (s, id), menuLook (look) {}

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const auto r = getLocalBounds().toFloat();
            g.setColour (hover ? t.fillHover : t.fill);
            g.fillRoundedRectangle (r, 9.0f);
            text (g, param.name(), r.withTrimmedLeft (12.0f).withWidth (r.getWidth() * 0.42f), 13.0f, t.textLabel);
            const auto list = param.choices();
            const int i = juce::jlimit (0, juce::jmax (0, list.size() - 1), juce::roundToInt (param.plain()));
            text (g, list[i], r.withTrimmedLeft (r.getWidth() * 0.42f).withTrimmedRight (30.0f), 14.0f, t.textTitle, pro::Weight::semiBold,
                  juce::Justification::centredRight);
            juce::Path chevron;
            const float cx = r.getRight() - 17.0f, cy = r.getCentreY();
            chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
            chevron.lineTo (cx, cy + 2.0f);
            chevron.lineTo (cx + 4.0f, cy - 2.0f);
            g.setColour (t.textLabel);
            g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            juce::PopupMenu menu;
            menu.setLookAndFeel (&menuLook);
            const auto list = param.choices();
            const int current = juce::roundToInt (param.plain());
            for (int i = 0; i < list.size(); ++i)
                menu.addItem (i + 1, list[i], true, i == current);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()).withStandardItemHeight (30),
                                [safe = juce::Component::SafePointer<Select> (this)] (int result)
                                {
                                    if (safe != nullptr && result > 0)
                                    {
                                        safe->param.setOncePlain ((float) (result - 1));
                                        safe->repaint();
                                    }
                                });
        }
    private:
        pro::ParamRef param;
        MenuLook& menuLook;
    };

    //==============================================================================
    /** Schieber als Zeile: Name links, Wert rechts, darunter die Schiene. Doppelklick = Standard, Shift = fein. */
    class SliderRow : public Widget
    {
    public:
        SliderRow (juce::AudioProcessorValueTreeState& s, const juce::String& id) : param (s, id) {}
        static constexpr int height = 44;
        bool active = true;

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const auto r = getLocalBounds().toFloat();
            const float alpha = active ? 1.0f : 0.4f;
            text (g, param.name(), r.withHeight (20.0f), 13.5f, t.textBody.withMultipliedAlpha (alpha));
            text (g, param.text(), r.withHeight (20.0f), 13.5f, t.textTitle.withMultipliedAlpha (alpha), pro::Weight::semiBold, juce::Justification::centredRight);
            const auto track = trackArea();
            g.setColour (t.fill);
            g.fillRoundedRectangle (track, 2.0f);
            const float v = param.value01();
            const float x = track.getX() + track.getWidth() * v;
            g.setColour (t.accent.withMultipliedAlpha (alpha));
            if (param.isBipolar())
            {
                const float mid = track.getCentreX();
                g.fillRoundedRectangle (Rectangle<float>::leftTopRightBottom (juce::jmin (mid, x), track.getY(), juce::jmax (mid, x), track.getBottom()), 2.0f);
            }
            else
                g.fillRoundedRectangle (track.withRight (x), 2.0f);
            const float knob = hover || dragging ? 8.0f : 7.0f;
            g.setColour (t.dark ? Colour (0xFFE6E8EB) : Colour (0xFFFFFFFF));
            g.fillEllipse (x - knob, track.getCentreY() - knob, knob * 2.0f, knob * 2.0f);
            g.setColour (t.lineStrong);
            g.drawEllipse (x - knob, track.getCentreY() - knob, knob * 2.0f, knob * 2.0f, 1.0f);
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! active)
                return;
            dragging = true;
            startValue = param.value01();
            if (! trackArea().expanded (0.0f, 10.0f).withX (valueX() - 12.0f).withWidth (24.0f).contains (e.position))
                startValue = juce::jlimit (0.0f, 1.0f, (e.position.x - trackArea().getX()) / trackArea().getWidth());
            param.begin();
            param.set01 (startValue);
            repaint();
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging)
                return;
            const float d = (float) e.getDistanceFromDragStartX() / trackArea().getWidth() * (e.mods.isShiftDown() ? 0.25f : 1.0f);
            param.set01 (juce::jlimit (0.0f, 1.0f, startValue + d));
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragging)
                param.end();
            dragging = false;
            repaint();
        }
        void mouseDoubleClick (const juce::MouseEvent&) override   { if (active) { param.reset(); repaint(); } }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (! active || std::abs (w.deltaY) < 1.0e-4f || ! e.mods.isAnyModifierKeyDown())
            {
                // ohne Taste: das Rad scrollt die Seite, nicht den Wert
                Widget::mouseWheelMove (e, w);
                return;
            }
            param.setOnce01 (juce::jlimit (0.0f, 1.0f, param.value01() + pro::interact::wheelDelta (w, e.mods.isShiftDown())));
            repaint();
        }
    private:
        Rectangle<float> trackArea() const   { return { 8.0f, 31.0f, (float) getWidth() - 16.0f, 4.0f }; }
        float valueX() const                  { return trackArea().getX() + trackArea().getWidth() * param.value01(); }
        pro::ParamRef param;
        bool dragging = false;
        float startValue = 0.0f;
    };

    //==============================================================================
    /** Schalter als Zeile: Text links, Schalter rechts. An einem Parameter oder mit eigenen Funktionen. */
    class ToggleRow : public Widget
    {
    public:
        ToggleRow (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String labelKey)
            : param (std::make_unique<pro::ParamRef> (s, id)), key (std::move (labelKey)) {}
        ToggleRow (juce::String labelKey, std::function<bool()> get, std::function<void (bool)> set)
            : key (std::move (labelKey)), getOn (std::move (get)), setOn (std::move (set)) {}
        static constexpr int height = 32;

        bool isOn() const   { return param != nullptr ? param->plain() > 0.5f : getOn(); }

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const auto r = getLocalBounds().toFloat();
            text (g, pb::tr (key), r.withTrimmedRight (50.0f), 14.0f, t.textTitle, pro::Weight::semiBold);
            const Rectangle<float> sw (r.getRight() - 38.0f, r.getCentreY() - 11.0f, 38.0f, 22.0f);
            const bool on = isOn();
            g.setColour (on ? t.accent : (hover ? t.fillPress : t.fillHover));
            g.fillRoundedRectangle (sw, 11.0f);
            g.setColour (juce::Colours::white);
            g.fillEllipse (on ? sw.getRight() - 20.0f : sw.getX() + 2.0f, sw.getY() + 2.0f, 18.0f, 18.0f);
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (param != nullptr)
                param->setOncePlain (isOn() ? 0.0f : 1.0f);
            else
                setOn (! isOn());
            repaint();
        }
    private:
        std::unique_ptr<pro::ParamRef> param;
        juce::String key;
        std::function<bool()> getOn;
        std::function<void (bool)> setOn;
    };

    //==============================================================================
    /** Kachel-Raster wie die Produktkarten: dunkles Bild oben, Name darunter. Der Besitzer liefert Anzahl, Namen,
        Bild und Auswahl. */
    class TileGrid : public Widget
    {
    public:
        std::function<int()> count;
        std::function<juce::String (int)> title;
        std::function<void (juce::Graphics&, int, Rectangle<float>)> drawImage;   // in die dunkle Fläche
        std::function<bool (int)> isSelected;
        std::function<void (int)> onPick;
        std::function<void (int)> onContext;   // Rechtsklick (z.B. eigenen Look löschen)
        int minTileW = 132, imageH = 64, labelH = 26, gap = 10;

        int columnsFor (int width) const   { return juce::jmax (1, (width + gap) / (minTileW + gap)); }
        int heightFor (int width) const
        {
            const int n = count != nullptr ? count() : 0;
            const int rows = (n + columnsFor (width) - 1) / columnsFor (width);
            return rows * (imageH + labelH + gap) - (rows > 0 ? gap : 0);
        }
        Rectangle<float> tile (int i) const
        {
            const int cols = columnsFor (getWidth());
            const float w = ((float) getWidth() - (float) (gap * (cols - 1))) / (float) cols;
            return { (float) (i % cols) * (w + (float) gap), (float) (i / cols) * (float) (imageH + labelH + gap), w, (float) (imageH + labelH) };
        }

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const int n = count != nullptr ? count() : 0;
            for (int i = 0; i < n; ++i)
            {
                const auto r = tile (i);
                if (! g.clipRegionIntersects (r.getSmallestIntegerContainer()))
                    continue;
                const bool on = isSelected != nullptr && isSelected (i);
                g.setColour (i == hoverIndex ? t.fillHover : t.fill);
                g.fillRoundedRectangle (r, metrics::tileRadius);
                const auto image = r.withHeight ((float) imageH);
                {
                    juce::Graphics::ScopedSaveState state (g);
                    juce::Path clip;
                    clip.addRoundedRectangle (image.getX(), image.getY(), image.getWidth(), image.getHeight(), metrics::tileRadius, metrics::tileRadius, true, true, false, false);
                    g.reduceClipRegion (clip);
                    g.setGradientFill (juce::ColourGradient (t.wellTop, image.getTopLeft(), t.wellBottom, image.getBottomLeft(), false));
                    g.fillRect (image);
                    if (drawImage != nullptr)
                        drawImage (g, i, image);
                }
                text (g, title != nullptr ? title (i) : juce::String(), r.withTop (image.getBottom()).reduced (9.0f, 0.0f), 13.0f,
                      on ? t.textTitle : t.textBody, on ? pro::Weight::semiBold : pro::Weight::regular);
                if (on)
                {
                    g.setColour (t.accent);
                    g.drawRoundedRectangle (r.reduced (1.0f), metrics::tileRadius - 1.0f, 2.0f);
                }
            }
        }
        void mouseMove (const juce::MouseEvent& e) override   { hoverIndex = indexAt (e.position); repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int i = indexAt (e.position);
            if (i < 0 || e.getDistanceFromDragStart() > 6)
                return;
            if (e.mods.isPopupMenu())
            {
                if (onContext != nullptr)
                    onContext (i);
            }
            else if (onPick != nullptr)
                onPick (i);
            repaint();
        }
    private:
        int indexAt (juce::Point<float> p) const
        {
            const int n = count != nullptr ? count() : 0;
            for (int i = 0; i < n; ++i)
                if (tile (i).contains (p))
                    return i;
            return -1;
        }
    };

    //==============================================================================
    /** Fortschrittsbalken (0..1). */
    class ProgressBar : public juce::Component
    {
    public:
        float progress = 0.0f;
        bool running = false;
        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const auto r = getLocalBounds().toFloat();
            g.setColour (t.fill);
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            if (progress > 0.0f)
            {
                g.setColour (t.accent);
                g.fillRoundedRectangle (r.withWidth (juce::jmax (r.getHeight(), r.getWidth() * juce::jlimit (0.0f, 1.0f, progress))), r.getHeight() * 0.5f);
            }
        }
    };

    //==============================================================================
    /** Seitenleiste: Marke, Bereiche, unten der Zustand der Aufnahme. */
    class Sidebar : public Widget
    {
    public:
        struct Item { juce::String key; int icon; };
        std::vector<Item> items;
        int selected = 0;
        std::function<void (int)> onSelect;
        juce::String status;         // z.B. "Aufnahme 0:32"
        bool statusLive = false;

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const auto r = getLocalBounds().toFloat();
            g.fillAll (t.sidebarBg);
            g.setColour (t.sidebarLine);
            g.fillRect (r.getRight() - 1.0f, 0.0f, 1.0f, r.getHeight());

            // Marke: Fader-Kappe und Name
            const float mx = 22.0f, my = 22.0f;
            juce::Path cap;
            cap.addRoundedRectangle (mx, my + 6.0f, 22.0f, 15.0f, 3.5f);
            cap.addTriangle (mx, my + 9.0f, mx + 11.0f, my, mx + 22.0f, my + 9.0f);
            g.setColour (t.textTitle);
            g.fillPath (cap);
            g.fillRoundedRectangle (mx + 10.0f, my - 5.0f, 2.0f, 4.0f, 1.0f);
            g.fillRoundedRectangle (mx + 10.0f, my + 23.0f, 2.0f, 4.0f, 1.0f);
            g.setColour (t.sidebarBg);
            g.fillRoundedRectangle (mx + 5.0f, my + 12.0f, 12.0f, 2.4f, 1.2f);
            text (g, "FH", { mx + 32.0f, my - 2.0f, 30.0f, 26.0f }, 13.0f, t.textLabel, pro::Weight::bold);
            text (g, "Viewer", { mx + 54.0f, my - 2.0f, 120.0f, 26.0f }, 20.0f, t.textTitle, pro::Weight::bold);

            text (g, pb::tr ("app.nav"), { 20.0f, 78.0f, r.getWidth() - 40.0f, 18.0f }, 12.0f, t.textLabel, pro::Weight::semiBold);
            for (int i = 0; i < (int) items.size(); ++i)
            {
                const auto row = itemArea (i);
                const bool on = i == selected;
                if (on || i == hoverIndex)
                {
                    g.setColour (on ? t.navSelected : t.fillSoft);
                    g.fillRoundedRectangle (row, metrics::navRadius);
                }
                drawIcon (g, items[(size_t) i].icon, { row.getX() + 11.0f, row.getCentreY() - 8.5f, 17.0f, 17.0f }, on ? t.textTitle : t.textLabel);
                text (g, pb::tr (items[(size_t) i].key), row.withTrimmedLeft (38.0f), 14.5f, t.textTitle, on ? pro::Weight::semiBold : pro::Weight::regular);
            }

            if (status.isNotEmpty())
            {
                const Rectangle<float> box (10.0f, r.getBottom() - 46.0f, r.getWidth() - 21.0f, 34.0f);
                g.setColour (t.fillSoft);
                g.fillRoundedRectangle (box, 9.0f);
                g.setColour (statusLive ? t.statusErr : t.statusOk);
                g.fillEllipse (box.getX() + 12.0f, box.getCentreY() - 3.0f, 6.0f, 6.0f);
                text (g, status, box.withTrimmedLeft (26.0f).withTrimmedRight (8.0f), 13.0f, t.textBody);
            }
        }
        void mouseMove (const juce::MouseEvent& e) override   { hoverIndex = indexAt (e.position); repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int i = indexAt (e.position);
            if (i >= 0 && onSelect != nullptr)
                onSelect (i);
        }

        /** 0 Wellenform, 1 Video, 2 Export, 3 Einstellungen. */
        static void drawIcon (juce::Graphics& g, int icon, Rectangle<float> r, Colour colour)
        {
            juce::Path p;
            const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
            if (icon == 0)
            {
                const float bars[] { 0.35f, 0.8f, 0.5f, 1.0f, 0.6f, 0.3f };
                for (int i = 0; i < 6; ++i)
                {
                    const float bx = x + 1.5f + (float) i * (w - 3.0f) / 5.0f, bh = h * 0.9f * bars[i];
                    p.startNewSubPath (bx, y + h * 0.5f - bh * 0.5f);
                    p.lineTo (bx, y + h * 0.5f + bh * 0.5f);
                }
            }
            else if (icon == 1)
            {
                p.addRoundedRectangle (x + 1.0f, y + 2.5f, w - 2.0f, h - 5.0f, 3.0f);
                p.addTriangle (x + w * 0.42f, y + h * 0.34f, x + w * 0.42f, y + h * 0.66f, x + w * 0.68f, y + h * 0.5f);
            }
            else if (icon == 2)
            {
                p.startNewSubPath (x + w * 0.5f, y + 1.5f);
                p.lineTo (x + w * 0.5f, y + h * 0.66f);
                p.startNewSubPath (x + w * 0.27f, y + h * 0.42f);
                p.lineTo (x + w * 0.5f, y + h * 0.68f);
                p.lineTo (x + w * 0.73f, y + h * 0.42f);
                p.startNewSubPath (x + 1.5f, y + h * 0.7f);
                p.lineTo (x + 1.5f, y + h - 1.5f);
                p.lineTo (x + w - 1.5f, y + h - 1.5f);
                p.lineTo (x + w - 1.5f, y + h * 0.7f);
            }
            else
            {
                for (int i = 0; i < 3; ++i)
                {
                    const float ly = y + 3.0f + (float) i * (h - 6.0f) * 0.5f;
                    p.startNewSubPath (x + 1.5f, ly);
                    p.lineTo (x + w - 1.5f, ly);
                    const float kx = x + w * (i == 1 ? 0.33f : 0.67f);
                    p.addEllipse (kx - 2.2f, ly - 2.2f, 4.4f, 4.4f);
                }
            }
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    private:
        Rectangle<float> itemArea (int i) const   { return { 10.0f, 102.0f + (float) i * (metrics::navH + 2), (float) getWidth() - 21.0f, (float) metrics::navH }; }
        int indexAt (juce::Point<float> p) const
        {
            for (int i = 0; i < (int) items.size(); ++i)
                if (itemArea (i).contains (p))
                    return i;
            return -1;
        }
    };

    //==============================================================================
    /** Chips zum Umschalten der Einstellungs-Gruppe (Looks, Bild, Hintergrund ...), umbrechend. */
    class Chips : public Widget
    {
    public:
        juce::StringArray keys;
        int selected = 0;
        std::function<void (int)> onSelect;
        std::function<bool (int)> isDimmed;   // Ebene ausgeschaltet
        static constexpr int chipH = 30, chipGap = 6;

        int heightFor (int width) const   { return layout (width).second; }

        void paint (juce::Graphics& g) override
        {
            const auto& t = Theme::get();
            const auto rects = layout (getWidth()).first;
            for (int i = 0; i < keys.size(); ++i)
            {
                const auto r = rects[(size_t) i];
                const bool on = i == selected;
                g.setColour (on ? t.primary : (i == hoverIndex ? t.fillHover : t.fill));
                g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
                const bool dim = ! on && isDimmed != nullptr && isDimmed (i);
                text (g, pb::tr (keys[i]), r, 13.5f, on ? t.onPrimary : (dim ? t.textLabel.withAlpha (0.7f) : t.textTitle), pro::Weight::semiBold,
                      juce::Justification::centred);
            }
        }
        void mouseMove (const juce::MouseEvent& e) override   { hoverIndex = indexAt (e.position); repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int i = indexAt (e.position);
            if (i >= 0 && onSelect != nullptr)
                onSelect (i);
        }
    private:
        std::pair<std::vector<Rectangle<float>>, int> layout (int width) const
        {
            std::vector<Rectangle<float>> out;
            float x = 0.0f, y = 0.0f;
            for (auto& k : keys)
            {
                const float w = pro::textWidth (uiFont (13.5f, pro::Weight::semiBold), pb::tr (k)) + 26.0f;
                if (x > 0.0f && x + w > (float) width)
                {
                    x = 0.0f;
                    y += (float) (chipH + chipGap);
                }
                out.push_back ({ x, y, w, (float) chipH });
                x += w + (float) chipGap;
            }
            return { out, (int) y + chipH };
        }
        int indexAt (juce::Point<float> p) const
        {
            const auto rects = layout (getWidth()).first;
            for (int i = 0; i < (int) rects.size(); ++i)
                if (rects[(size_t) i].contains (p))
                    return i;
            return -1;
        }
    };

    //==============================================================================
    /** Fläche einer Seite: zeichnet die Karten hinter ihren Kindern. */
    class Panel : public juce::Component
    {
    public:
        std::vector<Rectangle<int>> cards;
        bool opaqueBackground = false;
        void paint (juce::Graphics& g) override
        {
            if (opaqueBackground)
                g.fillAll (Theme::get().contentBg);
            for (auto& c : cards)
                fillCard (g, c.toFloat());
        }
    };
}
