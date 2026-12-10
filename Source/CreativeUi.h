#pragma once

// FH Viewer, Ansicht "Creative": Leinwand (16:9, Bild vom Vorschau-Thread), Ebenenliste rechts, Einstellungen der
// gewählten Ebene in der Konsole darunter.

#include "ViewUi.h"
#include "Scene.h"
#include "Themes.h"

namespace viewerui
{
    enum Layer { layerVisual, layerBackground, layerWave, layerShapes, layerText, numLayers };

    inline const char* layerParam (int l)
    {
        const char* ids[] { "l_visual", "l_bg", "l_wave", "l_shapes", "l_text" };
        return ids[juce::jlimit (0, numLayers - 1, l)];
    }

    //==============================================================================
    /** Leinwand: zeigt das letzte Bild der Vorschau; Doppelklick = große Ansicht. */
    class Canvas : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Canvas()   { setTooltip (pb::tr ("tip.canvas")); }

        juce::Image frame;
        juce::String message;            // statt Bild (kein OpenGL ...)
        std::function<void()> onDoubleClick;
        float pixelScale = 1.0f;         // Pixel je Design-Pixel (aus dem letzten paint)
        bool dropHover = false;

        void paint (juce::Graphics& g) override
        {
            pixelScale = juce::jmax (0.5f, g.getInternalContext().getPhysicalPixelScaleFactor());
            const auto& outer = pro::lookOf (*this);
            auto b = getLocalBounds().toFloat();
            const auto& T = drawScreen (g, b, outer, 8.0f);
            if (frame.isValid())
            {
                juce::Graphics::ScopedSaveState s (g);
                juce::Path clip;
                clip.addRoundedRectangle (b.reduced (1.0f), 7.0f);
                g.reduceClipRegion (clip);
                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.setOpacity (1.0f);   // drawImage nimmt sonst die Deckkraft der letzten Farbe
                g.drawImage (frame, b.reduced (1.0f), juce::RectanglePlacement::stretchToFit);
            }
            else
            {
                pro::drawText (g, message.isNotEmpty() ? message : pb::tr ("canvas.starting"), b.reduced (20.0f),
                               pro::font (13.0f, pro::Weight::semiBold), T.faint);
            }
            if (dropHover)
            {
                g.setColour (outer.acc());
                g.drawRoundedRectangle (b.reduced (2.0f), 7.0f, 2.0f);
            }
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (onDoubleClick != nullptr)
                onDoubleClick();
        }
    };

    //==============================================================================
    /** Ebenenliste: je Zeile Ein/Aus (Punkt, an den Parameter gebunden), Name, gewählte Zeile umrandet. */
    class LayerList : public juce::Component,
                      private juce::AudioProcessorParameter::Listener,
                      private juce::AsyncUpdater
    {
    public:
        explicit LayerList (juce::AudioProcessorValueTreeState& p) : params (p)
        {
            for (int i = 0; i < numLayers; ++i)
            {
                refs.emplace_back (p, layerParam (i));
                if (auto* prm = refs.back().get())
                    prm->addListener (this);
            }
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        ~LayerList() override
        {
            for (auto& r : refs)
                if (auto* prm = r.get())
                    prm->removeListener (this);
        }

        static constexpr int rowH = 32;
        int selected = 0;
        std::function<void (int)> onSelect;

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const char* keys[] { "layer.visual", "layer.background", "layer.wave", "layer.shapes", "layer.text" };
            for (int i = 0; i < numLayers; ++i)
            {
                auto r = rowArea (i);
                const bool on = refs[(size_t) i].value01() > 0.5f;
                const bool sel = i == selected;
                if (sel)
                {
                    g.setColour (look.A (T.dark ? 0.14f : 0.10f));
                    g.fillRoundedRectangle (r, 8.0f);
                    g.setColour (look.acc());
                    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
                }
                else if (hover == i)
                {
                    g.setColour (T.ctrlHi);
                    g.fillRoundedRectangle (r, 8.0f);
                }
                // Punkt = sichtbar
                const auto dot = toggleArea (i).withSizeKeepingCentre (10.0f, 10.0f);
                if (on)
                {
                    g.setColour (look.A (0.35f));
                    g.fillEllipse (dot.expanded (3.0f));
                    g.setColour (look.acc());
                    g.fillEllipse (dot);
                }
                else
                {
                    g.setColour (T.faint);
                    g.drawEllipse (dot.reduced (0.5f), 1.2f);
                }
                pro::drawText (g, pb::tr (keys[i]), r.withTrimmedLeft (36.0f).withTrimmedRight (30.0f),
                               pro::font (13.0f, pro::Weight::semiBold), on ? T.text : T.faint, juce::Justification::centredLeft);
                // Pfeil rechts
                juce::Path p;
                const float cx = r.getRight() - 16.0f, cy = r.getCentreY();
                p.startNewSubPath (cx - 2.5f, cy - 4.5f);
                p.lineTo (cx + 2.0f, cy);
                p.lineTo (cx - 2.5f, cy + 4.5f);
                g.setColour (sel ? look.acc() : T.faint);
                g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = rowAt (e.position);
            if (h != hover) { hover = h; repaint(); }
        }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasClicked())
                return;
            const int i = rowAt (e.position);
            if (i < 0)
                return;
            if (toggleArea (i).expanded (6.0f).contains (e.position))
                refs[(size_t) i].setOnce01 (refs[(size_t) i].value01() > 0.5f ? 0.0f : 1.0f);
            else
            {
                selected = i;
                if (onSelect != nullptr)
                    onSelect (i);
            }
            repaint();
        }

    private:
        juce::Rectangle<float> rowArea (int i) const   { return { 0.0f, (float) (i * (rowH + 4)), (float) getWidth(), (float) rowH }; }
        juce::Rectangle<float> toggleArea (int i) const
        {
            auto r = rowArea (i);
            return r.withWidth (34.0f);
        }
        int rowAt (juce::Point<float> p) const
        {
            for (int i = 0; i < numLayers; ++i)
                if (rowArea (i).contains (p))
                    return i;
            return -1;
        }
        void parameterValueChanged (int, float) override  { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override                  { repaint(); }

        juce::AudioProcessorValueTreeState& params;
        std::vector<pro::ParamRef> refs;
        int hover = -1;
    };

    //==============================================================================
    /** Galerie der mitgelieferten Hintergründe: Kacheln mit Vorschau, erste Kachel = eigenes Bild. Gebunden an den
        Parameter "bg_theme" (Presets können ein Theme setzen). */
    class ThemeGallery : public juce::Component,
                         public juce::SettableTooltipClient,
                         private juce::AudioProcessorParameter::Listener,
                         private juce::AsyncUpdater
    {
    public:
        ThemeGallery (juce::AudioProcessorValueTreeState& p, std::function<juce::Image()> own, std::function<void()> choose)
            : param (p, "bg_theme"), ownImage (std::move (own)), chooseOwn (std::move (choose))
        {
            for (int i = 1; i < themes::numThemes; ++i)
                thumbs[(size_t) i] = themes::render (i, tileW * 2, tileH * 2);
            if (auto* prm = param.get())
                prm->addListener (this);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTooltip (pb::tr ("tip.gallery"));
        }
        ~ThemeGallery() override
        {
            if (auto* prm = param.get())
                prm->removeListener (this);
        }

        static constexpr int tileW = 78, tileH = 44, gap = 8, labelH = 15;
        static constexpr int width = themes::numThemes * (tileW + gap) - gap, height = tileH + labelH;

        int selected() const   { return juce::jlimit (0, themes::numThemes - 1, juce::roundToInt (param.plain())); }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const auto keys = themes::keys();
            const int sel = selected();
            for (int i = 0; i < themes::numThemes; ++i)
            {
                const auto r = tileArea (i);
                {
                    juce::Graphics::ScopedSaveState s (g);
                    juce::Path clip;
                    clip.addRoundedRectangle (r, 6.0f);
                    g.reduceClipRegion (clip);
                    g.setColour (juce::Colour (0xff16181c));
                    g.fillRect (r);
                    const auto img = i == 0 ? ownImage() : thumbs[(size_t) i];
                    if (img.isValid())
                    {
                        g.setOpacity (1.0f);
                        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                        g.drawImage (img, r, juce::RectanglePlacement::fillDestination);
                    }
                    else
                    {
                        // Plus: eigenes Bild wählen
                        g.setColour (pro::Tokens::get (true).muted);
                        g.fillRect (juce::Rectangle<float> (16.0f, 2.0f).withCentre (r.getCentre()));
                        g.fillRect (juce::Rectangle<float> (2.0f, 16.0f).withCentre (r.getCentre()));
                    }
                }
                const bool on = i == sel;
                g.setColour (on ? look.acc() : hover == i ? T.text.withAlpha (0.6f) : T.line2);
                g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, on ? 2.0f : 1.0f);
                pro::drawText (g, pb::tr (keys[i]), { r.getX() - 3.0f, r.getBottom() + 2.0f, r.getWidth() + 6.0f, (float) labelH - 2.0f },
                               pro::font (10.0f, pro::Weight::semiBold), on ? (T.dark ? look.accText() : T.text) : T.muted);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = tileAt (e.position);
            if (h != hover) { hover = h; repaint(); }
        }
        void mouseExit (const juce::MouseEvent&) override  { hover = -1; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int i = tileAt (e.position);
            if (i < 0 || ! e.mouseWasClicked())
                return;
            param.setOncePlain ((float) i);
            if (i == 0 && ! ownImage().isValid() && chooseOwn != nullptr)
                chooseOwn();
            repaint();
        }

    private:
        juce::Rectangle<float> tileArea (int i) const   { return { (float) (i * (tileW + gap)), 0.0f, (float) tileW, (float) tileH }; }
        int tileAt (juce::Point<float> p) const
        {
            for (int i = 0; i < themes::numThemes; ++i)
                if (tileArea (i).withHeight ((float) height).contains (p))
                    return i;
            return -1;
        }
        void parameterValueChanged (int, float) override  { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override                  { repaint(); }

        pro::ParamRef param;
        std::function<juce::Image()> ownImage;
        std::function<void()> chooseOwn;
        std::array<juce::Image, themes::numThemes> thumbs;
        int hover = -1;
    };

    //==============================================================================
    /** Eingabefeld im Profi-Look (Titel, Künstler). Schreibt bei jeder Änderung in den Zustand. */
    class TextField : public juce::TextEditor
    {
    public:
        TextField (ViewerProcessor& p, juce::Identifier prop) : processor (p), property (std::move (prop))
        {
            setText (processor.getProperty (property).toString(), false);
            setSelectAllWhenFocused (false);
            setIndents (10, 0);
            setJustification (juce::Justification::centredLeft);
            onTextChange = [this] { processor.setProperty (property, getText()); };
            onReturnKey = [this] { unfocusAllComponents(); };
            onEscapeKey = [this] { unfocusAllComponents(); };
            setFont (pro::font (13.0f, pro::Weight::semiBold));
        }

        void applyLook (const pro::Look& look)
        {
            const auto& T = look.tokens();
            setColour (backgroundColourId, T.ctrl);
            setColour (outlineColourId, T.line2);
            setColour (focusedOutlineColourId, look.acc());
            setColour (textColourId, T.text);
            setColour (highlightColourId, look.A (0.3f));
            setColour (highlightedTextColourId, T.text);
            setColour (juce::CaretComponent::caretColourId, look.acc());
            applyColourToAllText (T.text);
            repaint();
        }

        void refreshFromState()
        {
            const auto v = processor.getProperty (property).toString();
            if (v != getText() && ! hasKeyboardFocus (true))
                setText (v, false);
        }

    private:
        ViewerProcessor& processor;
        juce::Identifier property;
    };

    //==============================================================================
    /** Eine Farbe (Textfarbe), Klick = Farbwähler. */
    class ColourDot : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        ColourDot (ViewerProcessor& p, juce::Identifier prop, juce::Colour fallback)
            : processor (p), property (std::move (prop)), fallbackColour (fallback)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        juce::Colour colour() const
        {
            return loudness::fromHex (processor.getProperty (property).toString(), fallbackColour);
        }

        void paint (juce::Graphics& g) override
        {
            const auto& T = pro::lookOf (*this).tokens();
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (colour());
            g.fillEllipse (r);
            g.setColour (isMouseOver() ? T.text : T.line2);
            g.drawEllipse (r.reduced (0.5f), isMouseOver() ? 1.5f : 1.0f);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasClicked())
                return;
            auto picker = std::make_unique<Picker> (*this);
            juce::CallOutBox::launchAsynchronously (std::move (picker), localAreaToGlobal (getLocalBounds()), nullptr);
        }

    private:
        class Picker : public juce::Component, private juce::ChangeListener
        {
        public:
            explicit Picker (ColourDot& d) : owner (d)
            {
                selector.setCurrentColour (owner.colour());
                selector.addChangeListener (this);
                addAndMakeVisible (selector);
                setSize (260, 240);
            }
            ~Picker() override   { selector.removeChangeListener (this); }
            void resized() override   { selector.setBounds (getLocalBounds()); }
        private:
            void changeListenerCallback (juce::ChangeBroadcaster*) override
            {
                owner.processor.setProperty (owner.property, loudness::toHex (selector.getCurrentColour().withAlpha (1.0f)));
                owner.repaint();
            }
            ColourDot& owner;
            juce::ColourSelector selector { juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders };
        };

        ViewerProcessor& processor;
        juce::Identifier property;
        juce::Colour fallbackColour;
    };

    //==============================================================================
    /** Einzeiliger Text in einer Farbe (Dateiname, Status). */
    class InfoText : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        InfoText()   { setInterceptsMouseClicks (false, false); }
        juce::String text;
        bool faint = true, accent = false;
        float px = 12.0f;
        juce::Justification just = juce::Justification::centredLeft;
        /** Anklickbar (z.B. "im Ordner zeigen"). */
        void setOnClick (std::function<void()> f)
        {
            onClick = std::move (f);
            setInterceptsMouseClicks (onClick != nullptr, false);
            setMouseCursor (onClick != nullptr ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        }
        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            pro::drawText (g, text, getLocalBounds().toFloat(), pro::font (px, pro::Weight::semiBold, 0.0f, true),
                           accent ? look.accText() : faint ? T.faint : T.text, just);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasClicked() && onClick != nullptr)
                onClick();
        }
    private:
        std::function<void()> onClick;
    };

    //==============================================================================
    /** Hauptknopf (MP4 rendern): Akzentfläche; während des Renderns Fortschrittsbalken und "Abbrechen". */
    class RenderButton : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        RenderButton()   { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        std::function<void()> onClick;
        bool running = false;
        float progress = 0.0f;
        bool enabled = true;

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            auto b = getLocalBounds().toFloat().reduced (0.5f);
            const float rr = b.getHeight() * 0.5f;
            if (running)
            {
                g.setColour (T.ctrl);
                g.fillRoundedRectangle (b, rr);
                juce::Graphics::ScopedSaveState s (g);
                juce::Path clip;
                clip.addRoundedRectangle (b, rr);
                g.reduceClipRegion (clip);
                g.setColour (look.A (T.dark ? 0.45f : 0.35f));
                g.fillRect (b.withWidth (b.getWidth() * juce::jlimit (0.0f, 1.0f, progress)));
                g.setColour (look.acc());
                g.drawRoundedRectangle (b, rr, 1.0f);
                pro::drawText (g, pb::tr ("video.rendering", juce::roundToInt (progress * 100.0f)) + "   " + pro::upper (pb::tr ("video.cancel")),
                               b, pro::font (12.5f, pro::Weight::bold, 0.06f, true), T.text);
                return;
            }
            const bool hot = isMouseOver() && enabled;
            g.setColour (enabled ? look.acc().withMultipliedBrightness (hot ? 1.08f : 1.0f) : T.ctrl);
            g.fillRoundedRectangle (b, rr);
            if (enabled)
            {
                g.setColour (look.A (0.35f));
                g.drawRoundedRectangle (b.expanded (1.5f), rr + 1.5f, 3.0f);
            }
            pro::drawText (g, pro::upper (pb::tr ("video.render")), b, pro::font (12.5f, pro::Weight::bold, 0.14f),
                           enabled ? juce::Colour (0xff141018) : T.faint);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasClicked() && onClick != nullptr)
                onClick();
        }
    };
}
