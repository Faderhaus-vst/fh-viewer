#pragma once

// FH Viewer: Oberfläche im Look der Faderhaus-App (statt der Profi-Linie): Seitenleiste mit den Bereichen
//
//   WELLENFORM     laufende Wellenform und Aufnahme (Zoom/Scroll/Auswahl), rechts die Anzeige-Einstellungen
//   VIDEO          Leinwand 16:9 (Vorschau-Thread, OpenGL), rechts Looks und die Ebenen als Gruppen:
//                  Kachel-Raster für Looks, Bilder, Hintergründe und Schriften, Schieber und Schalter für den Rest
//   EXPORT         wie ein App-Dialog: Quelle, Auflösung, Bildrate, Rendern mit Fortschrittsbalken
//   EINSTELLUNGEN  Sprache, Darstellung, Empfindlichkeit, A/B, Rückgängig, Bypass
//
// Das Fenster ist frei skalierbar und nutzt die ganze Breite. Hell/Dunkel folgt Windows (ds::Theme).
// Bilder und Audiodateien können aufs Fenster gezogen werden (Bild = Hintergrund, Audio = Aufnahme).
//
// Editor-Bild ohne Host: PB_DEMO=1 füllt Live-Welle und Aufnahme mit dem Testsignal (DemoSignal.h).
// PB_DEMO_VIEW = video | export | settings wählt den Bereich, PB_DEMO_LAYER die Gruppe im Video-Bereich
// (0 Bild, 1 Hintergrund, 2 Wellenform, 3 Formen, 4 Text, 5 Looks), PB_DEMO_PRESET / _VISUAL / _SCENE / _FONT /
// PB_DEMO_ZOOM="start,ende" wie bisher.

#include "AppUi.h"
#include "ViewUi.h"
#include "CreativeUi.h"
#include "DemoSignal.h"
#include "DemoImage.h"
#include "Features.h"
#include "Fonts.h"
#include "Themes.h"
#include "PreviewRenderer.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace viewerui
{
    class AppEditor : public juce::AudioProcessorEditor,
                      public juce::FileDragAndDropTarget,
                      private juce::Timer,
                      private juce::ChangeListener
    {
    public:
        enum Page { pageWave, pageVideo, pageExport, pageSettings, numPages };
        enum Section { secVisual, secBackground, secWave, secShapes, secText, secLooks, numSections };   // 0..4 = Ebenen

        explicit AppEditor (ViewerProcessor& p)
            : juce::AudioProcessorEditor (p), processor (p), model { p }, session (pro::Session::of (p))
        {
            setLookAndFeel (&menuLook);
            menuLook.apply();
            ds::Theme::get().addChangeListener (this);

            model.liveRate = p.getProcessingSampleRate();
            model.gradient = p.gradient();
            p.tap.discardPending();
            analyzer.prepare (model.liveRate);
            monoRing.assign ((size_t) FeatureAnalyzer::fftSize, 0.0f);

            addAndMakeVisible (root);
            root.addAndMakeVisible (sidebar);
            sidebar.items = { { "nav.wave", 0 }, { "nav.video", 1 }, { "nav.export", 2 }, { "nav.settings", 3 } };
            sidebar.onSelect = [this] (int i) { setPage (i); };

            // Kopfzeile des Inhalts: Titel links, Aufnahme rechts
            root.addAndMakeVisible (pageTitle);
            rec.dot = juce::Colour (0xffff4d4d);
            arm.dot = app::Theme::get().accent;
            rec.isOn = [this] { return processor.tap.captureState() == AudioTap::CaptureState::recording; };
            arm.isOn = [this] { return processor.tap.captureState() == AudioTap::CaptureState::armed; };
            rec.setTooltip (pb::tr ("tip.rec"));
            arm.setTooltip (pb::tr ("tip.arm"));
            clear.setTooltip (pb::tr ("tip.clear"));
            for (auto* b : { &rec, &arm, &clear })
                root.addAndMakeVisible (*b);

            for (auto* pg : { &wavePage, &videoPage, &exportPage, &settingsPage })
                root.addChildComponent (*pg);

            //--- Wellenform
            for (auto* c : std::initializer_list<juce::Component*> { &live, &capture, &capWindow, &windowSeg, &capChannels, &channelSeg, &capColouring,
                                                                     &colouringSeg, &schemeSelect, &swatches, &floorSlider, &zoomSlider, &waveHint })
                wavePage.addAndMakeVisible (*c);
            swatches.onChange = [this] { model.gradient = processor.gradient(); };
            schemeSelect.setTooltip (pb::tr ("tip.scheme"));

            //--- Video
            videoPage.addAndMakeVisible (chips);
            videoPage.addAndMakeVisible (sectionView);
            videoPage.addAndMakeVisible (videoHint);
            sectionView.setViewedComponent (&sectionPanel, false);
            sectionView.setScrollBarsShown (true, false);
            sectionView.setScrollBarThickness (8);
            chips.keys = { "layer.visual", "layer.background", "layer.wave", "layer.shapes", "sec.text", "sec.looks" };
            chips.onSelect = [this] (int s) { selectSection (s); };
            chips.isDimmed = [this] (int s) { return s < secLooks && processor.param (layerParam (s)) < 0.5f; };
            for (auto* c : sectionControls())
                sectionPanel.addChildComponent (*c);

            canvas.onDoubleClick = [this] { setBigCanvas (! bigCanvas); };
            section = juce::jlimit (0, (int) numSections - 1, (int) processor.getProperty (viewer::prop::layer, (int) secLooks));
            bigCanvas = (bool) processor.getProperty (viewer::prop::bigCanvas, false);
            chooseImage.setTooltip (pb::tr ("tip.chooseImage"));
            scopePick.setTooltip (pb::tr ("tip.scopePick"));
            textColourDot.setTooltip (pb::tr ("tip.textColour"));
            sceneInfo.key = VisualsBridge::available() ? "visuals.info" : "visuals.missing";
            setupGrids();
            styleField (lookName);
            lookName.setTextToShowWhenEmpty (pb::tr ("looks.name"), app::Theme::get().textLabel);
            lookName.onReturnKey = [this] { saveLook(); };

            //--- Export
            for (auto* c : std::initializer_list<juce::Component*> { &exportTitle, &exportSource, &capRes, &resSeg, &capFps, &fpsSeg, &capFolder,
                                                                     &folderInfo, &folderButton, &renderButton, &progressBar, &resultInfo, &revealButton,
                                                                     &exportHint })
                exportPage.addAndMakeVisible (*c);
            renderButton.textFn = [this]
            {
                auto& ex = processor.exporter;
                return ex.isRunning() ? pb::tr ("video.cancel") : pb::tr ("video.render");
            };
            renderButton.setTooltip (pb::tr ("tip.render"));
            processor.exporter.onFinished = [this] { exportFinished(); };

            //--- Einstellungen
            for (auto* c : std::initializer_list<juce::Component*> { &setTitleGeneral, &capLanguage, &languageSeg, &capAppearance, &appearanceSeg,
                                                                     &setTitleAudio, &sensSlider, &bypassToggle, &setTitleEdit, &capAb, &abSeg,
                                                                     &undoButton, &redoButton, &setTitleAbout, &aboutInfo })
                settingsPage.addAndMakeVisible (*c);

            loadBackground (juce::File (processor.getProperty (viewer::prop::bgImage).toString()), false);

            const bool demoMode = juce::SystemStats::getEnvironmentVariable ("PB_DEMO", {}).isNotEmpty();
            const auto demoView = juce::SystemStats::getEnvironmentVariable ("PB_DEMO_VIEW", {});
            const int demoPage = demoView == "video" ? pageVideo : demoView == "export" ? pageExport : demoView == "settings" ? pageSettings : -1;
            if (demoMode)
                loadDemo (demoPage == pageVideo || demoPage == pageExport);
            if (auto layer = juce::SystemStats::getEnvironmentVariable ("PB_DEMO_LAYER", {}); layer.isNotEmpty())
                section = juce::jlimit (0, (int) numSections - 1, layer.getIntValue());

            updateLook();
            setResizable (true, true);
            setResizeLimits (940, 620, 2560, 1600);
            const int w = juce::jlimit (940, 2560, (int) processor.getProperty (propW, 1180));
            const int h = juce::jlimit (620, 1600, (int) processor.getProperty (propH, 760));
            setPage (demoPage >= 0 ? demoPage : juce::jlimit (0, (int) numPages - 1, (int) processor.getProperty (viewer::prop::uiMode, 0)));
            setSize (demoMode ? 1180 : w, demoMode ? 760 : h);
            ready = true;
            timerCallback();
            if (auto zoom = juce::SystemStats::getEnvironmentVariable ("PB_DEMO_ZOOM", {}); zoom.isNotEmpty())
            {
                const double rate = processor.tap.captureSampleRate();
                capture.setView (zoom.upToFirstOccurrenceOf (",", false, false).getDoubleValue() * rate,
                                 zoom.fromFirstOccurrenceOf (",", false, false).getDoubleValue() * rate);
            }
            if (demoMode && (page == pageVideo || page == pageExport))
                renderDemoFrame();
            startTimerHz (30);
        }

        ~AppEditor() override
        {
            stopTimer();
            ds::Theme::get().removeChangeListener (this);
            processor.exporter.onFinished = nullptr;
            preview = nullptr;
            setLookAndFeel (nullptr);
        }

        void paint (juce::Graphics& g) override   { g.fillAll (app::Theme::get().contentBg); }

        void resized() override
        {
            root.setBounds (getLocalBounds());
            if (ready)
            {
                processor.setProperty (propW, getWidth());
                processor.setProperty (propH, getHeight());
            }
            layout();
        }

        //--- Dateien aufs Fenster ziehen ------------------------------------------------------
        static bool isImageFile (const juce::File& f)   { return f.hasFileExtension ("png;jpg;jpeg;gif"); }
        static bool isAudioFile (const juce::File& f)   { return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;wma;m4a"); }

        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            for (auto& f : files)
                if (isImageFile (juce::File (f)) || isAudioFile (juce::File (f)))
                    return true;
            return false;
        }
        void fileDragEnter (const juce::StringArray&, int, int) override  { canvas.dropHover = true; canvas.repaint(); }
        void fileDragExit (const juce::StringArray&) override              { canvas.dropHover = false; canvas.repaint(); }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            canvas.dropHover = false;
            for (auto& path : files)
            {
                const juce::File f (path);
                if (isImageFile (f))
                {
                    loadBackground (f, true);
                    break;
                }
                if (isAudioFile (f))
                {
                    loadAudio (f);
                    break;
                }
            }
        }

    private:
        //==========================================================================================
        /** Gibt den Profi-Bauteilen (Wellenform, Leinwand, Farbfelder) ihren Look. */
        struct Root : public juce::Component, public pro::LookHolder
        {
            void paint (juce::Graphics& g) override   { g.fillAll (app::Theme::get().contentBg); }
        };

        static const char* layerParam (int layer)
        {
            static const char* ids[] { "l_visual", "l_bg", "l_wave", "l_shapes", "l_text" };
            return ids[juce::jlimit (0, 4, layer)];
        }

        std::vector<juce::Component*> sectionControls()
        {
            return { &visualGrid, &sceneSelect, &sceneInfo, &schemeSelect2, &intensitySlider, &speedSlider, &densitySlider, &jumpSlider,
                     &gravitySlider, &sharpSlider, &scopePick, &scopeInfo,
                     &themeGrid, &chooseImage, &removeImage, &bgName, &bgDimSlider, &bgMotionSlider,
                     &capWaveStyle, &waveStyleSeg, &capWavePos, &wavePosSeg, &waveSizeSlider,
                     &capShape, &shapeSeg, &kickSlider, &sparkleSlider,
                     &capTitle, &titleField, &capArtist, &artistField, &textPosSelect, &capFont, &fontGrid, &capWeight, &weightSeg, &capFx, &fxSeg,
                     &textSizeSlider, &trackingSlider, &capTextColour, &textColourDot,
                     &lookGrid, &capSaveLook, &lookName, &saveLookButton, &lookHint };
        }

        //--- Kachel-Raster -------------------------------------------------------------------------
        /** Kleines Zeichen für ein Bild (Balken, Ring, Tunnel ...) in die dunkle Fläche einer Kachel. */
        static void drawVisualGlyph (juce::Graphics& g, int visual, juce::Rectangle<float> r, juce::Colour c)
        {
            const float cx = r.getCentreX(), cy = r.getCentreY(), s = juce::jmin (r.getWidth(), r.getHeight()) * 0.34f;
            juce::Random rnd (visual * 77 + 5);
            juce::Path p;
            g.setColour (c);
            switch (visual)
            {
                case viewer::visBars:
                    for (int i = 0; i < 11; ++i)
                    {
                        const float h = s * (0.35f + 1.3f * rnd.nextFloat() * (1.0f - std::abs ((float) i - 5.0f) / 9.0f));
                        g.fillRoundedRectangle (cx - s * 1.6f + (float) i * s * 0.3f, cy + s * 0.8f - h, s * 0.18f, h, 1.0f);
                    }
                    return;
                case viewer::visRing:
                    for (int i = 0; i < 40; ++i)
                    {
                        const float a = juce::MathConstants<float>::twoPi * (float) i / 40.0f, len = s * (0.12f + 0.4f * rnd.nextFloat());
                        p.startNewSubPath (cx + std::cos (a) * s * 0.7f, cy + std::sin (a) * s * 0.7f);
                        p.lineTo (cx + std::cos (a) * (s * 0.7f + len), cy + std::sin (a) * (s * 0.7f + len));
                    }
                    break;
                case viewer::visTunnel:
                    for (int i = 0; i < 4; ++i)
                        p.addEllipse (juce::Rectangle<float> (s * (0.4f + 0.55f * (float) i) * 2.0f, s * (0.25f + 0.34f * (float) i) * 2.0f).withCentre ({ cx, cy }));
                    break;
                case viewer::visTerrain:
                    for (int row = 0; row < 3; ++row)
                    {
                        for (int i = 0; i <= 12; ++i)
                        {
                            const float x = cx - s * 1.7f + (float) i * s * 3.4f / 12.0f;
                            const float y = cy + s * (0.1f + 0.35f * (float) row) - s * 0.7f * rnd.nextFloat() * (std::abs ((float) i - 6.0f) / 6.0f);
                            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                        }
                    }
                    break;
                case viewer::visScope:
                    for (int i = 0; i <= 80; ++i)
                    {
                        const float t = juce::MathConstants<float>::twoPi * (float) i / 80.0f;
                        const float x = cx + s * 1.2f * std::sin (3.0f * t + 0.6f), y = cy + s * 0.85f * std::sin (2.0f * t);
                        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    break;
                case viewer::visScene:
                    for (int i = 0; i < 3; ++i)
                    {
                        juce::Path blob;
                        blob.addStar ({ cx, cy }, 7, s * (0.35f + 0.28f * (float) i), s * (0.6f + 0.3f * (float) i), 0.4f * (float) i);
                        p.addPath (blob.createPathWithRoundedCorners (s * 0.3f));
                    }
                    break;
                default:   // Partikel, Partikelwolke
                    for (int i = 0; i < (visual == viewer::visCloud ? 60 : 44); ++i)
                    {
                        const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi, d = std::sqrt (rnd.nextFloat());
                        const float x = cx + std::cos (a) * d * s * 1.6f;
                        const float y = visual == viewer::visCloud ? cy + std::sin (a) * d * s : cy + s * 0.75f - rnd.nextFloat() * rnd.nextFloat() * s * 1.4f;
                        g.fillEllipse (x - 1.3f, y - 1.3f, 2.6f, 2.6f);
                    }
                    return;
            }
            g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const juce::Image& themeThumb (int theme)
        {
            auto& img = thumbs[(size_t) juce::jlimit (0, (int) themes::numThemes - 1, theme)];
            if (! img.isValid() && theme > 0)
                img = themes::render (theme, 320, 180);
            return img;
        }

        static void drawCover (juce::Graphics& g, const juce::Image& img, juce::Rectangle<float> r)
        {
            if (! img.isValid())
                return;
            g.setOpacity (1.0f);
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            g.drawImage (img, r, juce::RectanglePlacement::fillDestination);
        }

        static float presetValue (const pb::Preset& preset, const char* id, float fallback)
        {
            for (auto& v : preset.values)
                if (v.id == id)
                    return v.value;
            return fallback;
        }

        void setupGrids()
        {
            const auto setParam = [this] (const char* id, float plain)
            {
                pro::ParamRef (processor.params, id).setOncePlain (plain);
            };

            // Bilder
            visualGrid.minTileW = 96;
            visualGrid.imageH = 46;
            visualGrid.count = [] { return (int) viewer::numVisuals; };
            visualGrid.title = [this] (int i) { return pro::ParamRef (processor.params, "visual").choices()[i]; };
            visualGrid.isSelected = [this] (int i) { return (int) processor.param ("visual") == i; };
            visualGrid.onPick = [this, setParam] (int i) { setParam ("visual", (float) i); layout(); };
            visualGrid.drawImage = [] (juce::Graphics& g, int i, juce::Rectangle<float> r) { drawVisualGlyph (g, i, r, app::Theme::get().accent.brighter (0.2f)); };
            visualGrid.setTooltip (pb::tr ("tip.grains"));

            // Hintergründe: erste Kachel = eigenes Bild
            themeGrid.minTileW = 96;
            themeGrid.imageH = 54;
            themeGrid.count = [] { return (int) themes::numThemes; };
            themeGrid.title = [] (int i) { return pb::tr (themes::keys()[i]); };
            themeGrid.isSelected = [this] (int i) { return (int) processor.param ("bg_theme") == i; };
            themeGrid.onPick = [this, setParam] (int i)
            {
                if (i == 0 && ! bgImage.isValid())
                    chooseBackground();
                else
                    setParam ("bg_theme", (float) i);
            };
            themeGrid.drawImage = [this] (juce::Graphics& g, int i, juce::Rectangle<float> r)
            {
                if (i > 0)
                    drawCover (g, themeThumb (i), r);
                else if (bgImage.isValid())
                    drawCover (g, bgImage, r);
                else
                {
                    g.setColour (juce::Colour (0xFF8C949E));
                    g.fillRect (r.getCentreX() - 7.0f, r.getCentreY() - 0.75f, 14.0f, 1.5f);
                    g.fillRect (r.getCentreX() - 0.75f, r.getCentreY() - 7.0f, 1.5f, 14.0f);
                }
            };
            themeGrid.setTooltip (pb::tr ("tip.gallery"));

            // Schriften: Probe in der Schrift selbst
            fontGrid.minTileW = 96;
            fontGrid.imageH = 46;
            fontGrid.count = [] { return fonts::names().size(); };
            fontGrid.title = [] (int i) { return fonts::names()[i]; };
            fontGrid.isSelected = [this] (int i) { return (int) processor.param ("font") == i; };
            fontGrid.onPick = [setParam] (int i) { setParam ("font", (float) i); };
            fontGrid.drawImage = [this] (juce::Graphics& g, int i, juce::Rectangle<float> r)
            {
                g.setColour (juce::Colour (0xFFDDE2E7));
                g.setFont (fonts::make (i, processor.param ("font_weight") > 0.5f, 24.0f, 0.0f));
                g.drawText ("Aa", r, juce::Justification::centred, false);
            };

            // Looks: Werks-Presets und eigene
            lookGrid.minTileW = 140;
            lookGrid.imageH = 72;
            lookGrid.count = [this] { return (int) lookEntries.size(); };
            lookGrid.title = [this] (int i) { return pb::PresetManager::displayName (lookEntries[(size_t) i]); };
            lookGrid.isSelected = [this] (int i)
            {
                const auto& e = lookEntries[(size_t) i];
                auto& pm = processor.presets();
                return e.isUser() ? pm.getCurrentFile() == e.file : (! pm.currentIsUser() && pm.getCurrentName() == e.name && pm.getCurrentCategory() == e.category);
            };
            lookGrid.onPick = [this] (int i)
            {
                const auto e = lookEntries[(size_t) i];
                session.perform ([this, e] { processor.presets().load (e); });
                layout();
            };
            lookGrid.onContext = [this] (int i)
            {
                const auto e = lookEntries[(size_t) i];
                if (! e.isUser())
                    return;
                juce::PopupMenu menu;
                menu.setLookAndFeel (&menuLook);
                menu.addItem (1, pb::tr ("looks.delete"));
                const juce::Component::SafePointer<AppEditor> safe (this);
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (lookGrid),
                                    [safe, e] (int result)
                                    {
                                        if (safe != nullptr && result == 1)
                                        {
                                            safe->processor.presets().deleteUser (e.file);
                                            safe->refreshLooks();
                                        }
                                    });
            };
            lookGrid.drawImage = [this] (juce::Graphics& g, int i, juce::Rectangle<float> r)
            {
                const auto& e = lookEntries[(size_t) i];
                const auto& factory = processor.presets().getFactoryPresets();
                int visual = viewer::visBars, theme = 0;
                if (e.factoryIndex >= 0 && e.factoryIndex < (int) factory.size())
                {
                    visual = (int) presetValue (factory[(size_t) e.factoryIndex], "visual", (float) viewer::visBars);
                    theme = (int) presetValue (factory[(size_t) e.factoryIndex], "bg_theme", 0.0f);
                }
                else if (e.isUser())
                    visual = -1;
                if (theme > 0)
                {
                    drawCover (g, themeThumb (theme), r);
                    g.setColour (juce::Colours::black.withAlpha (0.25f));
                    g.fillRect (r);
                }
                if (visual >= 0)
                    drawVisualGlyph (g, visual, r, theme > 0 ? juce::Colours::white.withAlpha (0.9f) : app::Theme::get().accent.brighter (0.2f));
                else
                {
                    g.setColour (juce::Colour (0xFF8C949E));
                    g.setFont (app::uiFont (12.5f, pro::Weight::semiBold));
                    g.drawText (pb::tr ("looks.own"), r, juce::Justification::centred, false);
                }
            };
            refreshLooks();
        }

        void refreshLooks()
        {
            lookEntries.clear();
            for (auto& e : processor.presets().getEntries())
                if (! e.isDefault())
                    lookEntries.push_back (e);
            if (page == pageVideo && section == secLooks)
                layout();
            lookGrid.repaint();
        }

        void saveLook()
        {
            const auto name = juce::File::createLegalFileName (lookName.getText().trim());
            if (name.isEmpty())
                return;
            if (processor.presets().saveUser (name))
            {
                lookName.setText ({}, false);
                refreshLooks();
            }
        }

        void styleField (juce::TextEditor& f)
        {
            const auto& t = app::Theme::get();
            f.setColour (juce::TextEditor::backgroundColourId, t.fill);
            f.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
            f.setColour (juce::TextEditor::focusedOutlineColourId, t.accent);
            f.setColour (juce::TextEditor::textColourId, t.textTitle);
            f.setColour (juce::TextEditor::highlightColourId, t.accent.withAlpha (0.3f));
            f.setColour (juce::TextEditor::highlightedTextColourId, t.textTitle);
            f.setColour (juce::CaretComponent::caretColourId, t.accent);
            f.setFont (app::uiFont (14.0f));
            f.setIndents (10, 0);
            f.setOpaque (false);
            f.setJustification (juce::Justification::centredLeft);
            f.applyColourToAllText (t.textTitle);
            f.repaint();
        }

        void updateLook()
        {
            const bool dark = ds::isDark();
            root.look = pro::Look::make (dark, pro::Accent { viewer::accentDark(), viewer::accentLight(), viewer::accentTextLight() });
            menuLook.apply();
            arm.dot = app::Theme::get().accent;
            for (auto* f : std::initializer_list<juce::TextEditor*> { &titleField, &artistField, &lookName })
                styleField (*f);
            repaint();
        }

        void changeListenerCallback (juce::ChangeBroadcaster*) override   { updateLook(); }

        //--- Bereiche ------------------------------------------------------------------------------
        void setPage (int p)
        {
            page = juce::jlimit (0, (int) numPages - 1, p);
            sidebar.selected = page;
            sidebar.repaint();
            processor.setProperty (viewer::prop::uiMode, page);
            if ((page == pageVideo || page == pageExport) && preview == nullptr)
                preview = std::make_unique<PreviewRenderer>();
            wavePage.setVisible (page == pageWave);
            videoPage.setVisible (page == pageVideo);
            exportPage.setVisible (page == pageExport);
            settingsPage.setVisible (page == pageSettings);
            // eine Leinwand für Video und Export
            if (page == pageVideo)
                videoPage.addAndMakeVisible (canvas);
            else if (page == pageExport)
                exportPage.addAndMakeVisible (canvas);
            static const char* titles[] { "nav.wave", "nav.video", "nav.export", "nav.settings" };
            pageTitle.key = titles[page];
            pageTitle.repaint();
            layout();
        }

        void selectSection (int s)
        {
            section = juce::jlimit (0, (int) numSections - 1, s);
            processor.setProperty (viewer::prop::layer, section);
            sectionView.setViewPosition (0, 0);
            layout();
        }

        void setBigCanvas (bool b)
        {
            bigCanvas = b;
            processor.setProperty (viewer::prop::bigCanvas, b);
            layout();
        }

        //--- Anordnung -----------------------------------------------------------------------------
        void layout()
        {
            using namespace app::metrics;
            const int W = getWidth(), H = getHeight();
            if (W <= 0 || H <= 0)
                return;
            sidebar.setBounds (0, 0, sidebarW, H);
            const juce::Rectangle<int> content (sidebarW, 0, W - sidebarW, H);
            pageTitle.setBounds (content.getX() + pagePad, 16, 300, 30);
            int x = content.getRight() - pagePad;
            for (auto* b : { &clear, &arm, &rec })
            {
                const int w = b->preferredWidth();
                x -= w;
                b->setBounds (x, 15, w, ctlH);
                x -= 8;
            }
            const auto body = content.withTrimmedTop (headerH).reduced (pagePad, 0).withTrimmedBottom (pagePad);
            for (auto* pg : { &wavePage, &videoPage, &exportPage, &settingsPage })
                pg->setBounds (body);
            const auto area = body.withPosition (0, 0);

            if (page == pageWave)          layoutWave (area);
            else if (page == pageVideo)    layoutVideo (area);
            else if (page == pageExport)   layoutExport (area);
            else                           layoutSettings (area);
        }

        /** Hilfe zum Stapeln von Zeilen in einer Karte. */
        struct Flow
        {
            int x, y, w;
            void add (juce::Component& c, int h, int gapAfter = app::metrics::rowGap)
            {
                c.setBounds (x, y, w, h);
                c.setVisible (true);
                y += h + gapAfter;
            }
            void space (int px)   { y += px; }
        };

        void layoutWave (juce::Rectangle<int> a)
        {
            using namespace app::metrics;
            const int panelW = juce::jlimit (260, 320, a.getWidth() / 4);
            auto left = a.withTrimmedRight (panelW + gap);
            const auto card = a.withLeft (a.getRight() - panelW);
            const int liveH = juce::jmax (120, (left.getHeight() - gap) * 2 / 5);
            live.setBounds (left.removeFromTop (liveH));
            left.removeFromTop (gap);
            capture.setBounds (left);

            wavePage.cards = { card };
            Flow f { card.getX() + 16, card.getY() + 16, card.getWidth() - 32 };
            f.add (capWindow, labelH, 6);
            f.add (windowSeg, 34, 16);
            f.add (capChannels, labelH, 6);
            f.add (channelSeg, 34, 16);
            f.add (capColouring, labelH, 6);
            f.add (colouringSeg, 34, 16);
            f.add (schemeSelect, 36, 10);
            f.add (swatches, 32, 16);
            f.add (floorSlider, app::SliderRow::height);
            f.add (zoomSlider, app::SliderRow::height);
            waveHint.setBounds (f.x, f.y + 4, f.w, juce::jmax (0, card.getBottom() - f.y - 20));
        }

        void layoutVideo (juce::Rectangle<int> a)
        {
            using namespace app::metrics;
            const int panelW = bigCanvas ? 0 : juce::jlimit (330, 420, a.getWidth() / 3);
            auto left = a.withTrimmedRight (bigCanvas ? 0 : panelW + gap);
            // Leinwand 16:9, so groß wie Platz ist
            int cw = left.getWidth(), ch = cw * 9 / 16;
            const int maxH = left.getHeight() - 30;
            if (ch > maxH)
            {
                ch = maxH;
                cw = ch * 16 / 9;
            }
            canvas.setBounds (left.getX() + (left.getWidth() - cw) / 2, left.getY(), cw, ch);
            videoHint.setBounds (left.getX(), canvas.getBottom() + 8, left.getWidth(), 20);

            const bool panel = ! bigCanvas;
            chips.setVisible (panel);
            sectionView.setVisible (panel);
            videoPage.cards.clear();
            if (! panel)
                return;
            const auto card = a.withLeft (a.getRight() - panelW);
            videoPage.cards = { card };
            chips.selected = section;
            const int chipsH = chips.heightFor (card.getWidth() - 32);
            chips.setBounds (card.getX() + 16, card.getY() + 16, card.getWidth() - 32, chipsH);
            const auto view = card.withTrimmedTop (16 + chipsH + 14).withTrimmedBottom (10).withTrimmedLeft (16).withTrimmedRight (6);
            sectionView.setBounds (view);
            layoutSection (view.getWidth() - 10);
        }

        void layoutSection (int w)
        {
            for (auto* c : sectionControls())
                c->setVisible (false);
            Flow f { 0, 0, w };
            const auto grid = [&f] (app::TileGrid& g, int gapAfter = 16) { f.add (g, g.heightFor (f.w), gapAfter); };
            const auto buttons = [&f] (app::PillButton& a, app::PillButton* b)
            {
                a.setBounds (f.x, f.y, a.preferredWidth(), app::metrics::ctlH);
                a.setVisible (true);
                if (b != nullptr)
                {
                    b->setBounds (a.getRight() + 8, f.y, b->preferredWidth(), app::metrics::ctlH);
                    b->setVisible (true);
                }
                f.y += app::metrics::ctlH + app::metrics::rowGap;
            };

            if (section < secLooks)
            {
                showLayer = std::make_unique<app::ToggleRow> (processor.params, layerParam (section), "app.showLayer");
                sectionPanel.addAndMakeVisible (*showLayer);
                f.add (*showLayer, app::ToggleRow::height, 14);
            }
            else
                showLayer = nullptr;

            const int visual = (int) processor.param ("visual");
            switch (section)
            {
                case secVisual:
                    grid (visualGrid);
                    if (visual == viewer::visScene)
                    {
                        f.add (sceneSelect, 36, 6);
                        f.add (sceneInfo, 36, 10);
                    }
                    if (visual == viewer::visScope)
                    {
                        buttons (scopePick, nullptr);
                        f.add (scopeInfo, 36, 10);
                    }
                    f.add (schemeSelect2, 36, 14);
                    f.add (intensitySlider, app::SliderRow::height);
                    f.add (speedSlider, app::SliderRow::height);
                    if (visual != viewer::visScene && visual != viewer::visScope)
                        f.add (densitySlider, app::SliderRow::height);
                    if (visual == viewer::visParticles)
                    {
                        f.add (jumpSlider, app::SliderRow::height);
                        f.add (gravitySlider, app::SliderRow::height);
                    }
                    if (visual == viewer::visTerrain)
                        f.add (sharpSlider, app::SliderRow::height);
                    break;
                case secBackground:
                    grid (themeGrid, 12);
                    buttons (chooseImage, &removeImage);
                    f.add (bgName, 20, 14);
                    f.add (bgDimSlider, app::SliderRow::height);
                    f.add (bgMotionSlider, app::SliderRow::height);
                    break;
                case secWave:
                    f.add (capWaveStyle, app::metrics::labelH, 6);
                    f.add (waveStyleSeg, 34, 16);
                    f.add (capWavePos, app::metrics::labelH, 6);
                    f.add (wavePosSeg, 34, 16);
                    f.add (waveSizeSlider, app::SliderRow::height);
                    break;
                case secShapes:
                    f.add (capShape, app::metrics::labelH, 6);
                    f.add (shapeSeg, 34, 16);
                    f.add (kickSlider, app::SliderRow::height);
                    f.add (sparkleSlider, app::SliderRow::height);
                    break;
                case secText:
                    f.add (capTitle, app::metrics::labelH, 6);
                    f.add (titleField, 34);
                    f.add (capArtist, app::metrics::labelH, 6);
                    f.add (artistField, 34, 14);
                    f.add (textPosSelect, 36, 16);
                    f.add (capFont, app::metrics::labelH, 6);
                    grid (fontGrid);
                    f.add (capWeight, app::metrics::labelH, 6);
                    f.add (weightSeg, 34, 16);
                    f.add (capFx, app::metrics::labelH, 6);
                    f.add (fxSeg, 34, 16);
                    f.add (textSizeSlider, app::SliderRow::height);
                    f.add (trackingSlider, app::SliderRow::height);
                    capTextColour.setBounds (f.x, f.y + 4, f.w - 40, app::metrics::labelH);
                    capTextColour.setVisible (true);
                    textColourDot.setBounds (f.x + f.w - 28, f.y, 26, 26);
                    textColourDot.setVisible (true);
                    f.y += 36;
                    break;
                default:
                    grid (lookGrid, 18);
                    f.add (capSaveLook, app::metrics::labelH, 6);
                    lookName.setBounds (f.x, f.y, f.w - saveLookButton.preferredWidth() - 8, 34);
                    lookName.setVisible (true);
                    saveLookButton.setBounds (lookName.getRight() + 8, f.y + 1, saveLookButton.preferredWidth(), app::metrics::ctlH);
                    saveLookButton.setVisible (true);
                    f.y += 34 + 10;
                    f.add (lookHint, 36);
                    break;
            }
            sectionPanel.setSize (w, f.y + 4);
            shownVisual = visual;
        }

        void layoutExport (juce::Rectangle<int> a)
        {
            using namespace app::metrics;
            const int cardW = juce::jlimit (360, 460, a.getWidth() * 2 / 5);
            auto left = a.withTrimmedRight (cardW + gap);
            int cw = left.getWidth(), ch = cw * 9 / 16;
            if (ch > left.getHeight() - 30)
            {
                ch = left.getHeight() - 30;
                cw = ch * 16 / 9;
            }
            canvas.setBounds (left.getX() + (left.getWidth() - cw) / 2, left.getY(), cw, ch);
            exportHint.setBounds (left.getX(), canvas.getBottom() + 8, left.getWidth(), 20);

            const auto card = juce::Rectangle<int> (a.getRight() - cardW, a.getY(), cardW, juce::jmin (a.getHeight(), 470));
            exportPage.cards = { card };
            Flow f { card.getX() + 20, card.getY() + 18, card.getWidth() - 40 };
            f.add (exportTitle, 26, 4);
            f.add (exportSource, 20, 18);
            f.add (capRes, labelH, 6);
            f.add (resSeg, 34, 16);
            f.add (capFps, labelH, 6);
            f.add (fpsSeg, 34, 16);
            f.add (capFolder, labelH, 6);
            folderInfo.setBounds (f.x, f.y + 6, f.w - folderButton.preferredWidth() - 10, 20);
            folderButton.setBounds (f.x + f.w - folderButton.preferredWidth(), f.y, folderButton.preferredWidth(), ctlH);
            f.y += ctlH + 22;
            f.add (renderButton, 40, 14);
            f.add (progressBar, 6, 10);
            resultInfo.setBounds (f.x, f.y, f.w - revealButton.preferredWidth() - 10, 36);
            revealButton.setBounds (f.x + f.w - revealButton.preferredWidth(), f.y, revealButton.preferredWidth(), ctlH);
        }

        void layoutSettings (juce::Rectangle<int> a)
        {
            using namespace app::metrics;
            const int colW = juce::jmin (440, (a.getWidth() - gap) / 2);
            const juce::Rectangle<int> c1 (a.getX(), a.getY(), colW, 214), c2 (a.getX() + colW + gap, a.getY(), colW, 214);
            const juce::Rectangle<int> c3 (a.getX(), c1.getBottom() + gap, colW, 170), c4 (c2.getX(), c1.getBottom() + gap, colW, 170);
            settingsPage.cards = { c1, c2, c3, c4 };

            Flow f { c1.getX() + 20, c1.getY() + 18, c1.getWidth() - 40 };
            f.add (setTitleGeneral, 26, 12);
            f.add (capLanguage, labelH, 6);
            f.add (languageSeg, 34, 16);
            f.add (capAppearance, labelH, 6);
            f.add (appearanceSeg, 34);

            f = { c2.getX() + 20, c2.getY() + 18, c2.getWidth() - 40 };
            f.add (setTitleAudio, 26, 12);
            f.add (sensSlider, app::SliderRow::height, 18);
            f.add (bypassToggle, app::ToggleRow::height);

            f = { c3.getX() + 20, c3.getY() + 18, c3.getWidth() - 40 };
            f.add (setTitleEdit, 26, 12);
            f.add (capAb, labelH, 6);
            abSeg.setBounds (f.x, f.y, 120, 34);
            undoButton.setBounds (abSeg.getRight() + 16, f.y + 1, undoButton.preferredWidth(), ctlH);
            redoButton.setBounds (undoButton.getRight() + 8, f.y + 1, redoButton.preferredWidth(), ctlH);

            f = { c4.getX() + 20, c4.getY() + 18, c4.getWidth() - 40 };
            f.add (setTitleAbout, 26, 12);
            f.add (aboutInfo, 100);
        }

        //--- Takt ----------------------------------------------------------------------------------
        void timerCallback() override
        {
            // neues Audio holen (Ring des Audio-Threads): Live-Verlauf und Analyse-Fenster
            if (++scopePoll % 15 == 1)
                updateScopeChoice();
            if (scopePoll % 45 == 2)
                refreshLooksIfChanged();
            if (! demo)
            {
                const int n = processor.tap.pull (pullL.data(), pullR.data(), (int) pullL.size());
                lastPulled = n;
                if (n > 0)
                {
                    model.history.add (pullL.data(), pullR.data(), n);
                    for (int i = 0; i < n; ++i)
                    {
                        monoRing[(size_t) ringPos] = 0.5f * (pullL[(size_t) i] + pullR[(size_t) i]);
                        ringPos = (ringPos + 1) % FeatureAnalyzer::fftSize;
                    }
                }
                if (std::abs (model.liveRate - processor.tap.getSampleRate()) > 0.5)
                {
                    model.liveRate = processor.tap.getSampleRate();
                    analyzer.prepare (model.liveRate);
                }
            }

            // Aufnahme zusammenfassen (wächst während der Aufnahme)
            auto& tap = processor.tap;
            if (tap.captureGeneration() != model.summaryGeneration)
            {
                model.summary.clear();
                model.summaryGeneration = tap.captureGeneration();
            }
            model.summary.update (tap.captureData (0), tap.captureData (1), tap.captured());
            model.gradient = processor.gradient();

            // Aufnahme: Knöpfe und Zustand in der Seitenleiste
            arm.blink = tap.captureState() == AudioTap::CaptureState::armed;
            rec.repaint();
            arm.repaint();
            {
                const double rate = juce::jmax (1.0, tap.captureSampleRate());
                const auto state = tap.captureState();
                juce::String status;
                if (state == AudioTap::CaptureState::recording)   status = pb::tr ("app.status.recording", timeText (tap.captured() / rate));
                else if (state == AudioTap::CaptureState::armed)  status = pb::tr ("app.status.armed");
                else if (tap.captured() > 0)                      status = pb::tr ("app.status.recorded", timeText (tap.captured() / rate));
                else                                              status = pb::tr ("app.status.empty");
                const bool live = state == AudioTap::CaptureState::recording;
                if (status != sidebar.status || live != sidebar.statusLive)
                {
                    sidebar.status = status;
                    sidebar.statusLive = live;
                    sidebar.repaint();
                }
            }

            if (page == pageWave)
            {
                live.repaint();
                capture.update();
                wavePage.repaint();
            }
            else if (page == pageVideo || page == pageExport)
            {
                tickVideo();
                if (page == pageVideo)
                {
                    if ((int) processor.param ("visual") != shownVisual && section == secVisual)
                        layout();
                    sectionPanel.repaint();
                    chips.repaint();
                }
                else
                    exportPage.repaint();
            }
            else
            {
                undoButton.enabled = session.canUndo();
                redoButton.enabled = session.canRedo();
                settingsPage.repaint();
            }
        }

        void refreshLooksIfChanged()
        {
            int users = 0;
            for (auto& e : processor.presets().getEntries())
                users += e.isUser() ? 1 : 0;
            int shown = 0;
            for (auto& e : lookEntries)
                shown += e.isUser() ? 1 : 0;
            if (users != shown)
                refreshLooks();
        }

        void tickVideo()
        {
            titleField.refreshFromState();
            artistField.refreshFromState();
            updateBackground();
            const bool scopeVisual = (int) processor.param ("visual") == viewer::visScope;

            // Quelle und Fortschritt des Videos
            {
                const double rate = juce::jmax (1.0, processor.tap.captureSampleRate());
                const int n = processor.tap.captured();
                const auto sel = capture.selection();
                juce::String src;
                if (n <= 0)
                    src = pb::tr ("video.source.none");
                else if (capture.hasSelection())
                    src = pb::tr ("video.source.selection", timeText (sel.getStart() / rate), timeText (sel.getEnd() / rate));
                else
                    src = pb::tr ("video.source.recording", timeText (n / rate));
                exportSource.plain = src;
                videoHint.plain = src;
                auto& ex = processor.exporter;
                const bool running = ex.isRunning() && ex.getState() == VideoExporter::State::running;
                progressBar.running = running;
                progressBar.progress = running ? ex.getProgress() : (lastVideo.existsAsFile() && resultOk ? 1.0f : 0.0f);
                if (running)
                    resultInfo.plain = pb::tr ("video.rendering", juce::String (juce::roundToInt (ex.getProgress() * 100.0f)));
                renderButton.primary = ! running;
                renderButton.enabled = n > 0 || running;
                revealButton.setVisible (page == pageExport && lastVideo.existsAsFile() && ! running);
                auto dir = juce::File (processor.getProperty (viewer::prop::exportDir).toString());
                if (! dir.isDirectory())
                    dir = juce::File::getSpecialLocation (juce::File::userMoviesDirectory);
                folderInfo.plain = dir.getFullPathName();
                videoHint.repaint();
            }

            // Merkmale aus den letzten 2048 Samples
            std::vector<float> window ((size_t) FeatureAnalyzer::fftSize);
            for (int i = 0; i < FeatureAnalyzer::fftSize; ++i)
                window[(size_t) i] = monoRing[(size_t) ((ringPos + i) % FeatureAnalyzer::fftSize)];
            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
            const float dt = lastTick > 0.0 ? (float) juce::jlimit (0.005, 0.1, now - lastTick) : 1.0f / 30.0f;
            lastTick = now;
            analyzer.setSensitivity (processor.param ("sens"));
            const auto& feats = analyzer.update (window.data(), dt, demo ? -1 : lastPulled);

            if (preview == nullptr || demo)
                return;
            const auto err = preview->getError();
            canvas.message = err.isNotEmpty() ? pb::tr ("canvas.noGl") + "\n" + err : juce::String();

            PreviewRenderer::Job job;
            job.settings = SceneSettings::fromProcessor (processor);
            job.features = feats;
            job.wave = waveStrip (job.settings, -1.0f);
            job.background = shownBg;
            job.backgroundId = shownBgId;
            job.dt = dt;
            if (scopeVisual)
                fillScope (job);
            if (job.settings.visual == viewer::visScene && lastPulled > 0)
            {
                job.audioL.assign (pullL.begin(), pullL.begin() + lastPulled);
                job.audioR.assign (pullR.begin(), pullR.begin() + lastPulled);
                job.audioRate = model.liveRate;
            }
            job.width = juce::roundToInt ((float) canvas.getWidth() * canvas.pixelScale);
            job.height = juce::roundToInt ((float) canvas.getHeight() * canvas.pixelScale);
            preview->submit (std::move (job));

            if (preview->fetch (canvas.frame) || err.isNotEmpty())
                canvas.repaint();
        }

        //--- Video ---------------------------------------------------------------------------------
        /** Klick auf den Hauptknopf: läuft schon -> abbrechen, sonst Datei wählen und rendern. */
        void startRender()
        {
            auto& ex = processor.exporter;
            if (ex.isRunning())
            {
                ex.cancel();
                return;
            }
            if (processor.tap.captured() <= 0)
            {
                resultInfo.plain = pb::tr ("video.noSource");
                resultInfo.accent = false;
                return;
            }
            auto dir = juce::File (processor.getProperty (viewer::prop::exportDir).toString());
            if (! dir.isDirectory())
                dir = juce::File::getSpecialLocation (juce::File::userMoviesDirectory);
            auto title = processor.getProperty (viewer::prop::title).toString().trim();
            auto name = juce::File::createLegalFileName (title.isNotEmpty() ? title : juce::String ("FH Viewer"));
            chooser = std::make_unique<juce::FileChooser> (pb::tr ("video.saveTitle"), dir.getChildFile (name).withFileExtension (".mp4"), "*.mp4");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [safe = juce::Component::SafePointer<AppEditor> (this)] (const juce::FileChooser& fc)
                                  {
                                      auto f = fc.getResult();
                                      if (safe == nullptr || f == juce::File())
                                          return;
                                      if (! f.hasFileExtension (".mp4"))
                                          f = f.withFileExtension (".mp4");
                                      safe->beginExport (f);
                                  });
        }

        void chooseFolder()
        {
            auto dir = juce::File (processor.getProperty (viewer::prop::exportDir).toString());
            if (! dir.isDirectory())
                dir = juce::File::getSpecialLocation (juce::File::userMoviesDirectory);
            chooser = std::make_unique<juce::FileChooser> (pb::tr ("export.folder"), dir);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [safe = juce::Component::SafePointer<AppEditor> (this)] (const juce::FileChooser& fc)
                                  {
                                      if (safe != nullptr && fc.getResult().isDirectory())
                                          safe->processor.setProperty (viewer::prop::exportDir, fc.getResult().getFullPathName());
                                  });
        }

        /** Aufnahme (oder Auswahl) mit den aktuellen Einstellungen rendern. */
        void beginExport (const juce::File& file)
        {
            auto& tap = processor.tap;
            const auto range = capture.selection().getIntersectionWith ({ 0, tap.captured() });
            if (range.isEmpty())
                return;
            VideoExporter::Job job;
            job.audio.setSize (2, range.getLength());
            for (int ch = 0; ch < 2; ++ch)
                job.audio.copyFrom (ch, 0, tap.captureData (ch) + range.getStart(), range.getLength());
            job.sampleRate = tap.captureSampleRate();
            job.settings = SceneSettings::fromProcessor (processor);
            // Strahl des Oszilloskops aus derselben Aufnahme (gleicher Index wie das Audio)
            if (const int beam = processor.scope.captured (tap.captureGeneration()); beam > range.getStart())
            {
                const auto* d = processor.scope.data();
                job.beam.assign (d + range.getStart(), d + juce::jmin (beam, range.getEnd()));
                job.scopeParams = processor.scope.capturedParams();
            }
            updateBackground();
            job.background = shownBg;
            job.sensitivityDb = processor.param ("sens");
            job.output = file;
            job.fps = processor.param ("fps") > 0.5f ? 60 : 30;
            const bool hd = processor.param ("res") > 0.5f;
            job.width = hd ? 1920 : 1280;
            job.height = hd ? 1080 : 720;
            processor.setProperty (viewer::prop::exportDir, file.getParentDirectory().getFullPathName());
            if (processor.exporter.start (std::move (job)))
            {
                resultOk = false;
                resultInfo.plain = file.getFileName();
                resultInfo.accent = false;
            }
        }

        void exportFinished()
        {
            auto& ex = processor.exporter;
            resultOk = false;
            switch (ex.getState())
            {
                case VideoExporter::State::done:
                    lastVideo = ex.getOutput();
                    resultInfo.plain = pb::tr ("export.saved", lastVideo.getFileName());
                    resultInfo.accent = true;
                    resultOk = true;
                    break;
                case VideoExporter::State::cancelled:
                    resultInfo.plain = pb::tr ("video.cancelled");
                    resultInfo.accent = false;
                    break;
                default:
                    resultInfo.plain = pb::tr ("video.failed", ex.getMessage());
                    resultInfo.accent = false;
                    break;
            }
            exportPage.repaint();
        }

        //--- Hintergrund und Audio -----------------------------------------------------------------
        void loadBackground (const juce::File& f, bool select)
        {
            if (! f.existsAsFile())
            {
                bgImage = {};
                bgName.key = "label.noImage";
                bgName.plain = {};
                return;
            }
            auto img = scene::prepareImage (juce::ImageFileFormat::loadFrom (f));
            if (! img.isValid())
            {
                bgName.key = "label.imageError";
                bgName.plain = {};
                return;
            }
            bgImage = img;
            ++bgImageId;
            bgName.plain = f.getFileName();
            processor.setProperty (viewer::prop::bgImage, f.getFullPathName());
            if (select)
            {
                if (auto* prm = processor.params.getParameter ("bg_theme"))
                    prm->setValueNotifyingHost (0.0f);   // eigenes Bild statt Theme
                if (auto* prm = processor.params.getParameter ("l_bg"))
                    prm->setValueNotifyingHost (1.0f);
                if (page == pageVideo)
                    selectSection (secBackground);
            }
        }

        void removeBackground()
        {
            bgImage = {};
            ++bgImageId;
            processor.setProperty (viewer::prop::bgImage, juce::String());
            bgName.key = "label.noImage";
            bgName.plain = {};
        }

        void chooseBackground()
        {
            chooser = std::make_unique<juce::FileChooser> (pb::tr ("label.chooseImage"), juce::File(), "*.png;*.jpg;*.jpeg;*.gif");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safe = juce::Component::SafePointer<AppEditor> (this)] (const juce::FileChooser& fc)
                                  {
                                      if (safe != nullptr && fc.getResult().existsAsFile())
                                          safe->loadBackground (fc.getResult(), true);
                                  });
        }

        /** Audiodatei als Aufnahme laden (Hintergrund-Thread, höchstens 5 min). */
        void loadAudio (const juce::File& f)
        {
            juce::Thread::launch ([f, safe = juce::Component::SafePointer<AppEditor> (this)]
            {
                juce::AudioFormatManager fm;
                fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
                if (reader == nullptr)
                    return;
                const auto n = (int) juce::jmin ((juce::int64) (reader->sampleRate * AudioTap::maxCaptureSeconds), reader->lengthInSamples);
                auto buffer = std::make_shared<juce::AudioBuffer<float>> (2, juce::jmax (1, n));
                reader->read (buffer.get(), 0, n, 0, true, true);
                const double sr = reader->sampleRate;
                juce::MessageManager::callAsync ([safe, buffer, sr]
                {
                    if (safe != nullptr)
                        safe->processor.tap.loadIntoCapture (*buffer, sr);
                });
            });
        }

        /** Hintergrund, der gerade gilt: gewähltes Theme (im Code gezeichnet, 1920 x 1080) oder das eigene Bild. */
        void updateBackground()
        {
            const int theme = juce::jlimit (0, (int) themes::numThemes - 1, (int) processor.param ("bg_theme"));
            if (theme == shownTheme && bgImageId == shownOwnId)
                return;
            shownTheme = theme;
            shownOwnId = bgImageId;
            shownBg = theme > 0 ? themes::render (theme) : bgImage;
            ++shownBgId;
        }

        /** Wellenform-Ebene: laufend = die letzten 3 s, ganzer Track = die Aufnahme (Position progress, < 0 = keine). */
        WaveStrip waveStrip (const SceneSettings& s, float progress)
        {
            WaveStrip w;
            const int n = processor.tap.captured();
            if (s.waveStyle == viewer::waveTrack && n > 0)
            {
                model.summary.columns (processor.tap.captureData (0), processor.tap.captureData (1), 0.0, (double) n, 180, 2, w.columns);
                w.progress = progress;
            }
            else
                model.history.columns ((int) (3.0 * model.liveRate), 150, 2, w.columns);
            return w;
        }

        //--- FH Oscilloscope -------------------------------------------------------------------
        /** Welchem Oszilloskop gefolgt wird: das gewählte (nach Namen), sonst das erste laufende; -1 = keins. */
        int updateScopeChoice()
        {
            fh::scopelink::SlotInfo list[fh::scopelink::kMaxSlots];
            const int n = processor.scope.list (list, fh::scopelink::kMaxSlots);
            const auto wanted = processor.getProperty (viewer::prop::scopeName).toString();
            int slot = n > 0 ? list[0].slot : -1;
            juce::String name = n > 0 ? juce::String::fromUTF8 (list[0].name) : juce::String();
            for (int i = 0; i < n; ++i)
                if (wanted.isNotEmpty() && juce::String::fromUTF8 (list[i].name) == wanted)
                {
                    slot = list[i].slot;
                    name = wanted;
                }
            processor.scope.follow (slot);
            scopeInfo.plain = slot >= 0 ? pb::tr ("scope.following", name) : pb::tr ("scope.none");
            return slot;
        }

        /** Strahl für die Vorschau: vom Oszilloskop (eigener Lesezeiger), sonst das Stereosignal dieses Takts als X/Y. */
        void fillScope (PreviewRenderer::Job& job)
        {
            const int slot = processor.scope.getFollowed();
            if (slot >= 0 && uiReader.open())
            {
                if (slot != uiSlot)
                {
                    uiCursor = {};
                    uiSlot = slot;
                }
                uiBeam.resize (16384);
                const int got = uiReader.read (slot, uiCursor, uiBeam.data(), (int) uiBeam.size());
                job.beam.assign (uiBeam.begin(), uiBeam.begin() + got);
                uiReader.readParams (slot, job.scopeParams);
                return;
            }
            job.scopeParams = {};
            job.scopeParams.sampleRate = (float) model.liveRate;
            job.scopeParams.beamSigma = fh::scopelink::beamSigmaForFocus (job.scopeParams.focus);
            for (int i = 0; i < lastPulled; ++i)
                job.beam.push_back ({ pullL[(size_t) i], pullR[(size_t) i], 1.0f });
        }

        void showScopeMenu()
        {
            fh::scopelink::SlotInfo list[fh::scopelink::kMaxSlots];
            const int n = processor.scope.list (list, fh::scopelink::kMaxSlots);
            const auto wanted = processor.getProperty (viewer::prop::scopeName).toString();
            juce::PopupMenu menu;
            menu.setLookAndFeel (&menuLook);
            menu.addItem (1, pb::tr ("scope.auto"), true, wanted.isEmpty());
            juce::StringArray names;
            for (int i = 0; i < n; ++i)
            {
                names.add (juce::String::fromUTF8 (list[i].name));
                menu.addItem (10 + i, names[i], true, names[i] == wanted);
            }
            if (n == 0)
                menu.addItem (2, pb::tr ("scope.none"), false, false);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (scopePick).withStandardItemHeight (30),
                                [safe = juce::Component::SafePointer<AppEditor> (this), names] (int result)
                                {
                                    if (safe == nullptr || result == 0)
                                        return;
                                    safe->processor.setProperty (viewer::prop::scopeName, result >= 10 ? names[result - 10] : juce::String());
                                    safe->updateScopeChoice();
                                });
        }

        /** Vor REC/ARM: Speicher für den Strahl, wenn ein Oszilloskop läuft. */
        void prepareScopeCapture()
        {
            if (updateScopeChoice() >= 0)
                processor.scope.prepareCapture ((int) (processor.tap.getSampleRate() * AudioTap::maxCaptureSeconds));
        }

        //--- Editor-Bild ohne Host -------------------------------------------------------------
        void loadDemo (bool creative)
        {
            demo = true;
            const double sr = 48000.0;
            auto liveSig = demo::track (12.0, sr, 0.55f);
            model.history.add (liveSig.getReadPointer (0), liveSig.getReadPointer (1), liveSig.getNumSamples());
            model.liveRate = sr;
            demoTrack = demo::signal (juce::SystemStats::getEnvironmentVariable ("PB_DEMO_SIGNAL", {}), 32.0, sr, 0.6f);
            processor.tap.prepare (sr);
            processor.tap.loadIntoCapture (demoTrack, sr);
            model.summary.update (processor.tap.captureData (0), processor.tap.captureData (1), processor.tap.captured());
            model.summaryGeneration = processor.tap.captureGeneration();

            if (creative)
            {
                // Look: PB_DEMO_PRESET = Index der Werks-Presets (Standard 0 = YouTube-Musikvideo)
                processor.presets().loadFactory (juce::SystemStats::getEnvironmentVariable ("PB_DEMO_PRESET", "0").getIntValue());
                for (auto [env, id] : { std::pair<const char*, const char*> { "PB_DEMO_VISUAL", "visual" }, { "PB_DEMO_SCENE", "vis_scene" }, { "PB_DEMO_FONT", "font" } })
                    if (auto v = juce::SystemStats::getEnvironmentVariable (env, {}); v.isNotEmpty())
                        if (auto* prm = processor.params.getParameter (id))
                            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v.getIntValue()));
                processor.setProperty (viewer::prop::title, "Night Signals");
                processor.setProperty (viewer::prop::artist, "FH Viewer");
                bgImage = demo::background();
                ++bgImageId;
                bgName.plain = "demo.png";
                updateBackground();
                titleField.refreshFromState();
                artistField.refreshFromState();
            }
        }

        void renderDemoFrame()
        {
            if (preview == nullptr)
                return;
            FeatureAnalyzer a;
            a.prepare (48000.0);
            a.setSensitivity (processor.param ("sens"));
            std::vector<float> window ((size_t) FeatureAnalyzer::fftSize);
            const auto settings = SceneSettings::fromProcessor (processor);
            const double fps = 30.0, until = 12.3;
            const int frames = (int) (until * fps);
            std::vector<PreviewRenderer::Job> jobs;
            for (int k = 0; k <= frames; ++k)
            {
                const auto end = (juce::int64) ((k / fps) * 48000.0);
                FeatureAnalyzer::windowFrom (demoTrack.getReadPointer (0), demoTrack.getReadPointer (1), demoTrack.getNumSamples(), end, window.data());
                PreviewRenderer::Job job;
                job.settings = settings;
                job.features = a.update (window.data(), (float) (1.0 / fps));
                job.dt = (float) (1.0 / fps);
                job.background = shownBg;
                job.backgroundId = shownBgId;
                job.render = k == frames;
                const auto from = juce::jmax ((juce::int64) 0, (juce::int64) (((k - 1) / fps) * 48000.0));
                const auto to = juce::jmin (end, (juce::int64) demoTrack.getNumSamples());
                if (settings.visual == viewer::visScope)
                {
                    // ohne Oszilloskop: Stereosignal des Bildes als X/Y
                    job.scopeParams.beamSigma = fh::scopelink::beamSigmaForFocus (job.scopeParams.focus);
                    for (auto i = from; i < to; ++i)
                        job.beam.push_back ({ demoTrack.getSample (0, (int) i) * 1.4f, demoTrack.getSample (1, (int) i) * 1.4f, 1.0f });
                }
                if (settings.visual == viewer::visScene && to > from)
                {
                    job.audioL.assign (demoTrack.getReadPointer (0) + from, demoTrack.getReadPointer (0) + to);
                    job.audioR.assign (demoTrack.getReadPointer (1) + from, demoTrack.getReadPointer (1) + to);
                }
                job.width = juce::roundToInt ((float) canvas.getWidth() * 2.0f);
                job.height = juce::roundToInt ((float) canvas.getHeight() * 2.0f);
                if (job.render)
                    job.wave = waveStrip (settings, (float) (until / 32.0));
                jobs.push_back (std::move (job));
            }
            if (! preview->renderBlocking (std::move (jobs), canvas.frame, 60000))
                canvas.message = pb::tr ("canvas.noGl") + "\n" + preview->getError();
        }

        //==========================================================================================
        static inline const juce::Identifier propW { "appW" }, propH { "appH" };

        ViewerProcessor& processor;
        ViewModel model;
        pro::Session& session;
        app::MenuLook menuLook;
        juce::TooltipWindow tooltips { this, 600 };
        int page = 0, section = secLooks, shownVisual = -1;
        bool demo = false, bigCanvas = false, ready = false, resultOk = false;
        juce::AudioBuffer<float> demoTrack;
        std::vector<float> pullL = std::vector<float> ((size_t) AudioTap::ringFrames),
                           pullR = std::vector<float> ((size_t) AudioTap::ringFrames);
        std::vector<float> monoRing;
        int ringPos = 0;
        double lastTick = 0.0;
        FeatureAnalyzer analyzer;
        std::unique_ptr<PreviewRenderer> preview;
        juce::Image bgImage, shownBg;        // eigenes Bild / das, was gerade gilt (Theme oder eigenes)
        juce::int64 bgImageId = 0, shownOwnId = -1, shownBgId = 0;
        int shownTheme = -1;
        std::array<juce::Image, themes::numThemes> thumbs;
        std::vector<pb::PresetManager::Entry> lookEntries;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::File lastVideo;
        fh::scopelink::Reader uiReader;
        fh::scopelink::Cursor uiCursor;
        std::vector<fh::scopelink::BeamSample> uiBeam;
        int uiSlot = -1, lastPulled = 0, scopePoll = 0;

        // Rahmen
        Root root;
        app::Sidebar sidebar;
        app::Label pageTitle { "nav.wave", app::Label::Style::heading };
        app::PillButton rec { "label.rec", [this] {
                                  if (processor.tap.captureState() == AudioTap::CaptureState::recording) processor.tap.stopCapture();
                                  else { prepareScopeCapture(); processor.tap.startCapture(); } } };
        app::PillButton arm { "label.arm", [this] {
                                  if (processor.tap.captureState() == AudioTap::CaptureState::armed) processor.tap.stopCapture();
                                  else { prepareScopeCapture(); processor.tap.armCapture(); } } };
        app::PillButton clear { "label.clear", [this] { processor.tap.clearCapture(); } };
        app::Panel wavePage, videoPage, exportPage, settingsPage, sectionPanel;
        juce::Viewport sectionView;

        // Wellenform
        LiveWave live { model };
        CaptureView capture { model };
        app::Label capWindow { "param.window" }, capChannels { "param.channels" }, capColouring { "param.colouring" };
        app::Segmented windowSeg { processor.params, "window" }, channelSeg { processor.params, "channels" }, colouringSeg { processor.params, "colouring" };
        app::Select schemeSelect { processor.params, "scheme", menuLook };
        Swatches swatches { model };
        app::SliderRow floorSlider { processor.params, "floor" }, zoomSlider { processor.params, "zoom" };
        app::Label waveHint { "hint.view", app::Label::Style::body };

        // Video
        Canvas canvas;
        app::Chips chips;
        app::Label videoHint { "", app::Label::Style::body };
        std::unique_ptr<app::ToggleRow> showLayer;
        app::TileGrid visualGrid, themeGrid, fontGrid, lookGrid;
        app::Select sceneSelect { processor.params, "vis_scene", menuLook }, schemeSelect2 { processor.params, "scheme", menuLook },
                    textPosSelect { processor.params, "text_pos", menuLook };
        app::Label sceneInfo { "visuals.info", app::Label::Style::body }, scopeInfo { "", app::Label::Style::body },
                   bgName { "label.noImage", app::Label::Style::body }, lookHint { "looks.hint", app::Label::Style::body };
        app::SliderRow intensitySlider { processor.params, "intensity" }, speedSlider { processor.params, "speed" },
                       densitySlider { processor.params, "density" }, jumpSlider { processor.params, "jump" },
                       gravitySlider { processor.params, "gravity" }, sharpSlider { processor.params, "sharp" }, bgDimSlider { processor.params, "bg_dim" },
                       bgMotionSlider { processor.params, "bg_motion" }, waveSizeSlider { processor.params, "wave_size" },
                       kickSlider { processor.params, "kick_amt" }, sparkleSlider { processor.params, "sparkle_amt" },
                       textSizeSlider { processor.params, "text_size" }, trackingSlider { processor.params, "tracking" };
        app::PillButton scopePick { "label.scopePick", [this] { showScopeMenu(); } };
        app::PillButton chooseImage { "label.chooseImage", [this] { chooseBackground(); } };
        app::PillButton removeImage { "label.removeImage", [this] { removeBackground(); } };
        app::Label capWaveStyle { "param.wave_style" }, capWavePos { "param.wave_pos" }, capShape { "param.shape" },
                   capTitle { "label.title" }, capArtist { "label.artist" }, capFont { "param.font" }, capWeight { "param.font_weight" },
                   capFx { "param.text_fx" }, capTextColour { "label.textColour" }, capSaveLook { "looks.save" };
        app::Segmented waveStyleSeg { processor.params, "wave_style" }, wavePosSeg { processor.params, "wave_pos" },
                       shapeSeg { processor.params, "shape" }, weightSeg { processor.params, "font_weight" }, fxSeg { processor.params, "text_fx" };
        TextField titleField { processor, viewer::prop::title }, artistField { processor, viewer::prop::artist };
        ColourDot textColourDot { processor, viewer::prop::textColour, juce::Colours::white };
        juce::TextEditor lookName;
        app::PillButton saveLookButton { "looks.saveButton", [this] { saveLook(); } };

        // Export
        app::Label exportTitle { "export.title", app::Label::Style::heading }, exportSource { "", app::Label::Style::body },
                   capRes { "param.res" }, capFps { "param.fps" }, capFolder { "export.folder" }, folderInfo { "", app::Label::Style::body },
                   resultInfo { "", app::Label::Style::body }, exportHint { "export.hint", app::Label::Style::body };
        app::Segmented resSeg { processor.params, "res" }, fpsSeg { processor.params, "fps" };
        app::PillButton folderButton { "export.choose", [this] { chooseFolder(); } };
        app::PillButton renderButton { "video.render", [this] { startRender(); }, true };
        app::PillButton revealButton { "export.reveal", [this] { if (lastVideo.existsAsFile()) lastVideo.revealToUser(); } };
        app::ProgressBar progressBar;

        // Einstellungen
        app::Label setTitleGeneral { "settings.general", app::Label::Style::heading }, setTitleAudio { "settings.analysis", app::Label::Style::heading },
                   setTitleEdit { "settings.edit", app::Label::Style::heading }, setTitleAbout { "settings.about", app::Label::Style::heading },
                   capLanguage { "settings.language" }, capAppearance { "settings.appearance" }, capAb { "settings.ab" },
                   aboutInfo { "settings.aboutText", app::Label::Style::body };
        app::Segmented languageSeg { { "kit.language.english", "kit.language.german" },
                                     [] { return pb::i18n::current() == pb::Language::german ? 1 : 0; },
                                     [this] (int i) { pb::i18n::setLanguage (i == 1 ? pb::Language::german : pb::Language::english); layout(); repaint(); } };
        app::Segmented appearanceSeg { { "settings.mode.system", "settings.mode.light", "settings.mode.dark" },
                                       [] { return (int) ds::Theme::get().getMode(); },
                                       [] (int i) { ds::Theme::get().setMode ((ds::ThemeMode) i); } };
        app::SliderRow sensSlider { processor.params, "sens" };
        app::ToggleRow bypassToggle { "kit.bypass",
                                      [this] { auto* b = processor.getBypassParameter(); return b != nullptr && b->getValue() > 0.5f; },
                                      [this] (bool on)
                                      {
                                          if (auto* b = processor.getBypassParameter())
                                          {
                                              b->beginChangeGesture();
                                              b->setValueNotifyingHost (on ? 1.0f : 0.0f);
                                              b->endChangeGesture();
                                          }
                                      } };
        app::Segmented abSeg { { "settings.a", "settings.b" }, [this] { return session.activeSlot(); }, [this] (int i) { session.selectSlot (i); } };
        app::PillButton undoButton { "settings.undo", [this] { session.undo(); } };
        app::PillButton redoButton { "settings.redo", [this] { session.redo(); } };
    };
}
