#pragma once

// FH Viewer, Ansicht "View": Bauteile der Profi-Linie (kit/FhPro.h) für die Wellenformen.
//
//   LiveWave      laufende Wellenform (Jetzt rechts), eingefärbt nach Lautheit
//   CaptureView   aufgenommener Abschnitt: Mausrad = Zoom um die Maus, Ziehen = Scrollen, Shift-Ziehen = Auswahl,
//                 Doppelklick = alles; Übersicht unten (Fenster ziehen)
//   TagButton     Leucht-Schild ohne Parameter (REC, ARM, CLEAR ...)
//   ModeTabs      VIEW | CREATIVE
//   Swatches      drei eigene Farben (Klick = Farbwähler) und die Legende des Verlaufs

#include "FhPro.h"
#include "ViewerProcessor.h"
#include "Waveform.h"
#include "Loudness.h"
#include <functional>

namespace viewerui
{
    namespace pro = pb::pro;
    using juce::Colour;
    using juce::Point;
    using juce::Rectangle;

    inline float paramValue (juce::AudioProcessorValueTreeState& p, const juce::String& id)
    {
        auto* v = p.getRawParameterValue (id);
        return v != nullptr ? v->load() : 0.0f;
    }

    inline juce::String timeText (double seconds, bool tenths = true)
    {
        seconds = juce::jmax (0.0, seconds);
        const int m = (int) (seconds / 60.0);
        const double s = seconds - m * 60.0;
        auto t = juce::String (m) + ":" + juce::String ((int) s).paddedLeft ('0', 2);
        if (tenths)
            t << pro::fmt::number (s - std::floor (s), 1).fromFirstOccurrenceOf (pro::fmt::german() ? "," : ".", true, false);
        return t;
    }

    //==============================================================================
    /** Echte Wellenform aus Min/Max je Pixelspalte: durchgehende, gefüllte Kontur (benachbarte Spalten werden
        verbunden, es bleiben keine Lücken oder Blöcke), eingefärbt nach Lautheit (RMS über smoothCols Spalten
        geglättet, damit die Farbe nicht mit jeder Schwingung flackert); innen dezent heller der RMS-Kern.
        amplitudeMode: senkrechter Verlauf (leise in der Mitte, laut am Rand) über die ganze Kontur. */
    inline void drawColumns (juce::Graphics& g, Rectangle<float> area, const std::vector<WaveColumn>& cols,
                             const loudness::Gradient& grad, float floorDb, float gain, bool amplitudeMode,
                             float alpha = 1.0f, int smoothCols = 0)
    {
        if (cols.empty() || area.isEmpty())
            return;
        const int n = (int) cols.size();
        const float half = area.getHeight() * 0.5f, yc = area.getCentreY();
        const float w = area.getWidth() / (float) n;
        const float minH = juce::jmin (1.0f, w);
        const auto yOf = [&] (float v) { return yc - juce::jlimit (-1.0f, 1.0f, v * gain) * half; };
        // Spalte i mit der nächsten verbinden: Kontur ohne Sprünge
        const auto span = [&] (int i, float& top, float& bottom)
        {
            float hi = cols[(size_t) i].hi, lo = cols[(size_t) i].lo;
            if (i + 1 < n)
            {
                hi = juce::jmax (hi, cols[(size_t) i + 1].lo);
                lo = juce::jmin (lo, cols[(size_t) i + 1].hi);
            }
            top = yOf (hi);
            bottom = yOf (lo);
            if (bottom - top < minH)
            {
                const float m = 0.5f * (top + bottom);
                top = m - 0.5f * minH;
                bottom = m + 0.5f * minH;
            }
        };

        if (amplitudeMode)
        {
            juce::ColourGradient cg;
            cg.point1 = { 0.0f, yc - half };
            cg.point2 = { 0.0f, yc + half };
            cg.isRadial = false;
            std::vector<std::pair<double, Colour>> stops;
            for (int i = 0; i <= 24; ++i)
            {
                const float t = (float) i / 24.0f;
                const float a = juce::Decibels::decibelsToGain (floorDb * (1.0f - t) - 3.0f) * gain;
                const double off = juce::jlimit (0.0, 0.5, (double) a * 0.5);
                const auto c = grad.at (t).withMultipliedAlpha (alpha);
                stops.emplace_back (0.5 - off, c);
                stops.emplace_back (0.5 + off, c);
            }
            std::sort (stops.begin(), stops.end(), [] (auto& x, auto& y) { return x.first < y.first; });
            for (auto& [pos, c] : stops)
                cg.addColour (pos, c);
            juce::Path p;
            std::vector<float> bottoms ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                float t, b;
                span (i, t, b);
                bottoms[(size_t) i] = b;
                const float x = area.getX() + ((float) i + 0.5f) * w;
                if (i == 0) p.startNewSubPath (x, t); else p.lineTo (x, t);
            }
            for (int i = n - 1; i >= 0; --i)
                p.lineTo (area.getX() + ((float) i + 0.5f) * w, bottoms[(size_t) i]);
            p.closeSubPath();
            g.setGradientFill (cg);
            g.fillPath (p);
            return;
        }

        // Lautheit je Spalte, über ein Fenster gemittelt (Vorsummen der Leistung)
        std::vector<double> prefix ((size_t) n + 1, 0.0);
        for (int i = 0; i < n; ++i)
            prefix[(size_t) i + 1] = prefix[(size_t) i] + (double) cols[(size_t) i].rms * cols[(size_t) i].rms;
        for (int i = 0; i < n; ++i)
        {
            const int a0 = juce::jmax (0, i - smoothCols), a1 = juce::jmin (n, i + smoothCols + 1);
            const float rms = (float) std::sqrt ((prefix[(size_t) a1] - prefix[(size_t) a0]) / (double) (a1 - a0));
            const auto col = loudness::colourForRms (grad, rms, floorDb);
            float t, b;
            span (i, t, b);
            const float x = area.getX() + (float) i * w;
            g.setColour (col.withAlpha (0.82f * alpha));
            g.fillRect (x, t, w * 1.06f, b - t);
            const float r = rms * gain * half;
            if (r > 0.75f && yc - r >= t && yc + r <= b)   // nur wo die Kontur den Kern ganz umschließt
            {
                g.setColour (col.brighter (0.55f).withAlpha (0.5f * alpha));
                g.fillRect (x, yc - r, w * 1.06f, 2.0f * r);
            }
        }
    }

    /** Stark hineingezoomt (weniger als ein Sample je Pixel): die echte Kurve, Samples verbunden, ab ~6 px Abstand
        mit Punkten; Fläche zur Nulllinie dezent gefüllt. Farbe aus der Lautheit um den sichtbaren Ausschnitt. */
    inline void drawSamples (juce::Graphics& g, Rectangle<float> area, const float* left, const float* right, int numSamples,
                             int channel, double viewStart, double viewEnd, double sampleRate,
                             const loudness::Gradient& grad, float floorDb, float gain)
    {
        if (left == nullptr || numSamples <= 0 || viewEnd <= viewStart)
            return;
        if (right == nullptr)
            right = left;
        const float half = area.getHeight() * 0.5f, yc = area.getCentreY();
        const auto value = [&] (juce::int64 i)
        {
            return channel == 0 ? left[i] : channel == 1 ? right[i] : 0.5f * (left[i] + right[i]);
        };
        const auto xOf = [&] (double s) { return area.getX() + (float) ((s - viewStart) / (viewEnd - viewStart)) * area.getWidth(); };
        const auto yOf = [&] (float v) { return yc - juce::jlimit (-1.0f, 1.0f, v * gain) * half; };
        const auto first = juce::jmax ((juce::int64) 0, (juce::int64) std::floor (viewStart) - 1);
        const auto last = juce::jmin ((juce::int64) numSamples - 1, (juce::int64) std::ceil (viewEnd) + 1);
        if (last <= first)
            return;

        // Lautheit: RMS über ±10 ms um die Mitte des Ausschnitts (hier ändert sie sich über die Breite kaum)
        const auto centre = (first + last) / 2;
        const auto reach = (juce::int64) juce::jmax (64.0, sampleRate * 0.01);
        double sumSq = 0.0;
        juce::int64 count = 0;
        for (auto i = juce::jmax ((juce::int64) 0, centre - reach); i < juce::jmin ((juce::int64) numSamples, centre + reach); ++i, ++count)
            sumSq += (double) value (i) * value (i);
        const auto col = loudness::colourForRms (grad, (float) std::sqrt (sumSq / (double) juce::jmax ((juce::int64) 1, count)), floorDb);

        juce::Path line, fill;
        for (auto i = first; i <= last; ++i)
        {
            const float x = xOf ((double) i), y = yOf (value (i));
            if (i == first) { line.startNewSubPath (x, y); fill.startNewSubPath (x, yc); }
            else            line.lineTo (x, y);
            fill.lineTo (x, y);
        }
        fill.lineTo (xOf ((double) last), yc);
        fill.closeSubPath();
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (area.toNearestInt());
        g.setColour (col.withAlpha (0.2f));
        g.fillPath (fill);
        g.setColour (col);
        g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float pxPerSample = area.getWidth() / (float) (viewEnd - viewStart);
        if (pxPerSample >= 6.0f)
        {
            const float r = juce::jlimit (2.2f, 3.6f, 1.6f + pxPerSample * 0.08f);
            for (auto i = first; i <= last; ++i)
                g.fillEllipse (xOf ((double) i) - r, yOf (value (i)) - r, 2.0f * r, 2.0f * r);
        }
    }

    //==============================================================================
    /** Bildschirm für Wellenformen: in beiden Modi dunkel (wie im FH Mixer), Rand line2 des Modus.
        Gibt die dunklen Tokens zurück, mit denen darauf beschriftet wird. */
    inline const pro::Tokens& drawScreen (juce::Graphics& g, Rectangle<float> b, const pro::Look& look, float radius = 10.0f)
    {
        g.setColour (look.dark ? Colour (0xff0c0e10).withAlpha (0.75f) : Colour (0xff16181c));
        g.fillRoundedRectangle (b, radius);
        g.setColour (look.tokens().line2);
        g.drawRoundedRectangle (b.reduced (0.5f), radius, 1.0f);
        return pro::Tokens::get (true);
    }

    //==============================================================================
    /** Gemeinsame Daten der Ansicht (gehören dem Editor). */
    struct ViewModel
    {
        ViewerProcessor& processor;
        WaveHistory history;
        WaveSummary summary;
        int summaryGeneration = -1;
        loudness::Gradient gradient;
        double liveRate = 48000.0;
        float pixelScale = 1.0f;   // Gerätepixel je Design-Pixel (aus dem letzten paint)

        /** Eine Spalte je Gerätepixel. */
        int columnsFor (float width) const   { return juce::jlimit (8, 4096, juce::roundToInt (width * pixelScale)); }
        /** Spalten, über die die Lautheitsfarbe gemittelt wird (~15 ms). */
        static int smoothFor (double samplesPerColumn, double rate)
        {
            return juce::jlimit (0, 96, (int) std::round (0.015 * rate / juce::jmax (1.0, samplesPerColumn)));
        }

        juce::AudioProcessorValueTreeState& params() { return processor.params; }
        float floorDb()     { return paramValue (params(), "floor"); }
        float gain()        { return juce::Decibels::decibelsToGain (paramValue (params(), "zoom")); }
        bool amplitude()    { return paramValue (params(), "colouring") > 0.5f; }
        bool split()        { return paramValue (params(), "channels") > 0.5f; }
        double windowSeconds()
        {
            const double w[] { 2.0, 5.0, 10.0, 20.0 };
            return w[juce::jlimit (0, 3, (int) paramValue (params(), "window"))];
        }
    };

    //==============================================================================
    class LiveWave : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit LiveWave (ViewModel& m) : model (m) {}

        void paint (juce::Graphics& g) override
        {
            const auto& outer = pro::lookOf (*this);
            const auto look = pro::Look::make (true, outer.accent, outer.bypassed);   // auf dem dunklen Bildschirm
            auto b = getLocalBounds().toFloat();
            const auto& T = drawScreen (g, b, outer);
            auto plot = b.reduced (12.0f, 10.0f).withTrimmedBottom (14.0f);

            // Raster: Sekunden
            const double win = model.windowSeconds();
            const double step = win <= 2.0 ? 0.5 : win <= 5.0 ? 1.0 : win <= 10.0 ? 2.0 : 5.0;
            for (double s = 0.0; s <= win + 1.0e-6; s += step)
            {
                const float x = plot.getRight() - (float) (s / win) * plot.getWidth();
                g.setColour (T.grid);
                g.fillRect (Rectangle<float> (x - 0.5f, plot.getY(), 1.0f, plot.getHeight()));
                const auto label = s == 0.0 ? pb::tr ("label.now") : pro::fmt::realMinus ("-" + pro::fmt::number (s, step < 1.0 ? 1 : 0) + " s");
                const bool atLeft = x - 60.0f < plot.getX();
                pro::drawText (g, label, { atLeft ? x + 3.0f : x - 60.0f, plot.getBottom() + 2.0f, 56.0f, 12.0f },
                               pro::font (10.0f, pro::Weight::semiBold, 0.0f, true), T.faint,
                               atLeft ? juce::Justification::centredLeft : juce::Justification::centredRight);
            }
            g.setColour (T.grid);

            model.pixelScale = juce::jmax (0.5f, g.getInternalContext().getPhysicalPixelScaleFactor());
            const int samples = (int) (win * model.liveRate);
            // nicht feiner als die Blöcke des Verlaufs (sonst blieben Spalten leer)
            const int cols = juce::jmin (model.columnsFor (plot.getWidth()), juce::jmax (8, samples / WaveHistory::blockSize));
            const int sm = ViewModel::smoothFor ((double) samples / cols, model.liveRate);
            const float gain = model.gain(), floorDb = model.floorDb();
            const bool amp = model.amplitude();
            if (model.split())
            {
                auto top = plot.withHeight (plot.getHeight() * 0.5f - 2.0f);
                auto bottom = plot.withTrimmedTop (plot.getHeight() * 0.5f + 2.0f);
                model.history.columns (samples, cols, 0, buffer);
                drawColumns (g, top, buffer, model.gradient, floorDb, gain, amp, 1.0f, sm);
                model.history.columns (samples, cols, 1, buffer);
                drawColumns (g, bottom, buffer, model.gradient, floorDb, gain, amp, 1.0f, sm);
                g.setColour (T.line);
                g.fillRect (Rectangle<float> (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f));
                pro::drawText (g, "L", { plot.getX() + 2.0f, top.getY(), 14.0f, 14.0f }, pro::font (10.0f, pro::Weight::bold), T.faint);
                pro::drawText (g, "R", { plot.getX() + 2.0f, bottom.getY(), 14.0f, 14.0f }, pro::font (10.0f, pro::Weight::bold), T.faint);
            }
            else
            {
                model.history.columns (samples, cols, 2, buffer);
                drawColumns (g, plot, buffer, model.gradient, floorDb, gain, amp, 1.0f, sm);
            }

            pro::drawText (g, pro::upper (pb::tr ("label.live")), { b.getX() + 14.0f, b.getY() + 8.0f, 120.0f, 14.0f },
                           pro::font (10.5f, pro::Weight::bold, 0.14f), T.muted, juce::Justification::centredLeft);
        }

    private:
        ViewModel& model;
        std::vector<WaveColumn> buffer;
    };

    //==============================================================================
    class CaptureView : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit CaptureView (ViewModel& m) : model (m)
        {
            setTooltip (pb::tr ("tip.capture"));
        }

        static constexpr float overviewH = 20.0f;

        /** Vom Takt: Ansicht nachführen (folgt dem Ende während der Aufnahme). */
        void update()
        {
            const int n = model.processor.tap.captured();
            if (n != lastLength)
            {
                if (n < lastLength || lastLength == 0 || followEnd)
                {
                    viewStart = 0.0;
                    viewEnd = juce::jmax (1.0, (double) n);
                    if (n < lastLength)
                        selStart = selEnd = -1.0;
                }
                lastLength = n;
            }
            followEnd = model.processor.tap.captureState() == AudioTap::CaptureState::recording && (viewStart <= 0.0);
            repaint();
        }

        /** Sichtbaren Ausschnitt setzen (Samples). */
        void setView (double start, double end)
        {
            lastLength = model.processor.tap.captured();
            viewStart = juce::jlimit (0.0, (double) lastLength, start);
            viewEnd = juce::jlimit (viewStart + 8.0, juce::jmax (viewStart + 8.0, (double) lastLength), end);
            followEnd = false;
            repaint();
        }

        /** Auswahl in Samples (leer: ganze Aufnahme). */
        juce::Range<int> selection() const
        {
            if (selStart < 0.0 || selEnd - selStart < 1.0)
                return { 0, lastLength };
            return { (int) selStart, juce::jmin (lastLength, (int) selEnd) };
        }
        bool hasSelection() const   { return selStart >= 0.0 && selEnd - selStart >= 1.0; }

        void paint (juce::Graphics& g) override
        {
            const auto& outer = pro::lookOf (*this);
            const auto look = pro::Look::make (true, outer.accent, outer.bypassed);   // auf dem dunklen Bildschirm
            auto b = getLocalBounds().toFloat();
            const auto& T = drawScreen (g, b, outer);
            const auto main = mainArea(), over = overviewArea();
            auto& tap = model.processor.tap;
            const double rate = juce::jmax (1.0, tap.captureSampleRate());
            const int n = lastLength;

            const auto state = tap.captureState();
            juce::String title = pro::upper (pb::tr ("label.capture"));
            pro::drawText (g, title, { b.getX() + 14.0f, b.getY() + 8.0f, 200.0f, 14.0f },
                           pro::font (10.5f, pro::Weight::bold, 0.14f), T.muted, juce::Justification::centredLeft);

            if (n <= 0)
            {
                const auto key = state == AudioTap::CaptureState::armed ? "capture.waiting" : "capture.empty";
                pro::drawText (g, pb::tr (key), main, pro::font (13.0f, pro::Weight::semiBold), T.faint);
                return;
            }

            // Zeitachse
            const double span = juce::jmax (1.0, viewEnd - viewStart);
            const double secs = span / rate;
            const double steps[] { 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0 };
            double step = 60.0;
            for (auto s : steps)
                if (secs / s <= 10.0) { step = s; break; }
            for (double s = std::ceil (viewStart / rate / step) * step; s * rate <= viewEnd; s += step)
            {
                const float x = xForSample (s * rate);
                g.setColour (T.grid);
                g.fillRect (Rectangle<float> (x - 0.5f, main.getY(), 1.0f, main.getHeight()));
                const auto label = step < 0.1 ? pro::fmt::number (s, step < 0.001 ? 4 : 3) + " s" : timeText (s, step < 1.0);
                pro::drawText (g, label, { x + 3.0f, main.getBottom() + 1.0f, 70.0f, 12.0f },
                               pro::font (10.0f, pro::Weight::semiBold, 0.0f, true), T.faint, juce::Justification::centredLeft);
            }

            // Auswahl
            if (hasSelection())
            {
                const float x0 = xForSample (selStart), x1 = xForSample (selEnd);
                g.setColour (look.A (T.dark ? 0.14f : 0.10f));
                g.fillRect (Rectangle<float> (x0, main.getY(), x1 - x0, main.getHeight()).getIntersection (main));
                g.setColour (look.acc());
                for (float x : { x0, x1 })
                    if (x >= main.getX() && x <= main.getRight())
                        g.fillRect (Rectangle<float> (x - 0.75f, main.getY(), 1.5f, main.getHeight()));
            }

            model.pixelScale = juce::jmax (0.5f, g.getInternalContext().getPhysicalPixelScaleFactor());
            const int cols = model.columnsFor (main.getWidth());
            const float gain = model.gain(), floorDb = model.floorDb();
            const bool amp = model.amplitude();
            const float* l = tap.captureData (0);
            const float* r = tap.captureData (1);
            const double perCol = span / cols;
            const int sm = ViewModel::smoothFor (perCol, rate);
            // unter einem Sample je Pixel: die Kurve selbst statt der Hüllkurve
            const auto drawPart = [&] (Rectangle<float> area, int channel)
            {
                if (perCol < 1.0)
                    drawSamples (g, area, l, r, n, channel, viewStart, viewEnd, rate, model.gradient, floorDb, gain);
                else
                {
                    model.summary.columns (l, r, viewStart, viewEnd, cols, channel, buffer);
                    drawColumns (g, area, buffer, model.gradient, floorDb, gain, amp, 1.0f, sm);
                }
            };
            if (model.split())
            {
                drawPart (main.withHeight (main.getHeight() * 0.5f - 2.0f), 0);
                drawPart (main.withTrimmedTop (main.getHeight() * 0.5f + 2.0f), 1);
            }
            else
                drawPart (main, 2);

            // Übersicht
            g.setColour (T.ctrl);
            g.fillRoundedRectangle (over, 4.0f);
            const int overCols = model.columnsFor (over.getWidth());
            model.summary.columns (l, r, 0.0, (double) n, overCols, 2, buffer);
            drawColumns (g, over.reduced (0.0f, 1.0f), buffer, model.gradient, floorDb, 1.0f, false, 0.85f,
                         ViewModel::smoothFor ((double) n / overCols, rate));
            const float vx0 = over.getX() + (float) (viewStart / n) * over.getWidth();
            const float vx1 = over.getX() + (float) (viewEnd / n) * over.getWidth();
            g.setColour (look.A (0.18f));
            g.fillRoundedRectangle (Rectangle<float> (vx0, over.getY(), juce::jmax (3.0f, vx1 - vx0), over.getHeight()), 3.0f);
            g.setColour (look.acc());
            g.drawRoundedRectangle (Rectangle<float> (vx0, over.getY(), juce::jmax (3.0f, vx1 - vx0), over.getHeight()).reduced (0.5f), 3.0f, 1.0f);

            // Chip: Länge, Zoom-Bereich, Auswahl
            juce::String chip = timeText (n / rate);
            if (hasSelection())
                chip = pb::tr ("label.selection") + " " + timeText (selStart / rate) + " – " + timeText (selEnd / rate);
            const auto cb = pro::chipBounds ({ 0.0f, 0.0f }, chip, pro::ChipStyle::plain);
            pro::drawChip (g, { b.getRight() - 12.0f - cb.getWidth(), b.getY() + 6.0f }, chip, look,
                           hasSelection() ? pro::ChipStyle::accent : pro::ChipStyle::plain);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragStartView = { viewStart, viewEnd };
            dragInOverview = overviewArea().contains (e.position);
            selecting = e.mods.isShiftDown() && ! dragInOverview;
            if (selecting)
                selStart = selEnd = sampleForX (e.position.x);
            if (dragInOverview)
                centreOverviewAt (e.position.x);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (lastLength <= 0)
                return;
            if (selecting)
            {
                const double a = sampleForX ((float) e.getMouseDownX()), c = sampleForX (e.position.x);
                selStart = juce::jmax (0.0, juce::jmin (a, c));
                selEnd = juce::jmin ((double) lastLength, juce::jmax (a, c));
            }
            else if (dragInOverview)
                centreOverviewAt (e.position.x);
            else
            {
                const double perPx = (dragStartView.getLength()) / mainArea().getWidth();
                shiftTo (dragStartView.getStart() - e.getDistanceFromDragStartX() * perPx);
            }
            followEnd = false;
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            viewStart = 0.0;
            viewEnd = juce::jmax (1.0, (double) lastLength);
            selStart = selEnd = -1.0;
            repaint();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (lastLength <= 0)
                return;
            if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
            {
                const float d = std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY;
                shiftTo (viewStart - d * (viewEnd - viewStart) * 0.5);
            }
            else
            {
                const double anchor = sampleForX (e.position.x);
                const double factor = std::pow (0.8, w.deltaY / 0.23);
                const double minSpan = 24.0, maxSpan = (double) lastLength;
                const double span = juce::jlimit (minSpan, juce::jmax (minSpan, maxSpan), (viewEnd - viewStart) * factor);
                const double frac = (anchor - viewStart) / juce::jmax (1.0, viewEnd - viewStart);
                viewStart = anchor - frac * span;
                viewEnd = viewStart + span;
                shiftTo (viewStart);
            }
            followEnd = false;
            repaint();
        }

    private:
        Rectangle<float> mainArea() const
        {
            return getLocalBounds().toFloat().reduced (12.0f, 0.0f).withTrimmedTop (28.0f).withTrimmedBottom (overviewH + 22.0f);
        }
        Rectangle<float> overviewArea() const
        {
            auto b = getLocalBounds().toFloat().reduced (12.0f, 0.0f);
            return b.withTop (b.getBottom() - overviewH - 6.0f).withHeight (overviewH);
        }
        float xForSample (double s) const
        {
            const auto m = mainArea();
            return m.getX() + (float) ((s - viewStart) / juce::jmax (1.0, viewEnd - viewStart)) * m.getWidth();
        }
        double sampleForX (float x) const
        {
            const auto m = mainArea();
            return juce::jlimit (0.0, (double) lastLength, viewStart + (x - m.getX()) / m.getWidth() * (viewEnd - viewStart));
        }
        void shiftTo (double start)
        {
            const double span = viewEnd - viewStart;
            viewStart = juce::jlimit (0.0, juce::jmax (0.0, (double) lastLength - span), start);
            viewEnd = viewStart + span;
        }
        void centreOverviewAt (float x)
        {
            const auto o = overviewArea();
            const double centre = (x - o.getX()) / o.getWidth() * lastLength;
            shiftTo (centre - (viewEnd - viewStart) * 0.5);
            repaint();
        }

        ViewModel& model;
        std::vector<WaveColumn> buffer;
        double viewStart = 0.0, viewEnd = 1.0, selStart = -1.0, selEnd = -1.0;
        juce::Range<double> dragStartView;
        int lastLength = 0;
        bool followEnd = true, selecting = false, dragInOverview = false;
    };

    //==============================================================================
    /** Leucht-Schild ohne Parameter (HANDOFF §4.5). */
    class TagButton : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        TagButton (juce::String key, std::function<void()> click, std::function<bool()> isLit = {})
            : textKey (std::move (key)), onClick (std::move (click)), lit (std::move (isLit))
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void setTextKey (const juce::String& k)   { textKey = k; repaint(); }
        /** Blinken (z.B. ARM wartet auf den Transport). */
        bool blink = false;
        Colour dotColour;   // leer = Akzent

        int preferredWidth() const
        {
            const auto f = pro::font (10.0f, pro::Weight::bold, 0.14f);
            return (int) std::ceil (24.0f + 6.0f + 6.0f + pro::textWidth (f, pro::upper (pb::tr (textKey)))) + 2;
        }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const bool on = lit != nullptr && lit();
            auto b = getLocalBounds().toFloat().reduced (0.5f);
            const float rr = b.getHeight() * 0.5f;
            if (on)
            {
                g.setColour (look.A (T.dark ? 0.16f : 0.12f));
                g.fillRoundedRectangle (b, rr);
            }
            else if (isMouseOver())
            {
                g.setColour (T.ctrlHi);
                g.fillRoundedRectangle (b, rr);
            }
            g.setColour (on ? look.acc() : T.line2);
            g.drawRoundedRectangle (b, rr, 1.0f);

            const auto dotC = dotColour.isTransparent() ? look.acc() : dotColour;
            const auto dot = Rectangle<float> (b.getX() + 12.0f, b.getCentreY() - 3.0f, 6.0f, 6.0f);
            const bool dotLit = on && (! blink || (juce::Time::getMillisecondCounter() / 400) % 2 == 0);
            if (dotLit)
            {
                g.setColour (dotC.withAlpha (0.35f));
                g.fillEllipse (dot.expanded (3.0f));
                g.setColour (dotC);
                g.fillEllipse (dot);
            }
            else
            {
                g.setColour (T.faint);
                g.drawEllipse (dot.reduced (0.5f), 1.0f);
            }
            pro::drawText (g, pro::upper (pb::tr (textKey)), b.withTrimmedLeft (24.0f).withTrimmedRight (10.0f),
                           pro::font (10.0f, pro::Weight::bold, 0.14f), on ? (T.dark ? look.accText() : T.text) : T.muted,
                           juce::Justification::centredLeft);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasClicked() && onClick != nullptr)
                onClick();
            repaint();
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }

    private:
        juce::String textKey;
        std::function<void()> onClick;
        std::function<bool()> lit;
    };

    //==============================================================================
    /** Reiter VIEW | CREATIVE (Pillen ohne Parameter). */
    class ModeTabs : public juce::Component
    {
    public:
        std::function<void (int)> onSelect;
        int selected = 0;

        juce::StringArray items() const   { return { pb::tr ("mode.view"), pb::tr ("mode.creative") }; }

        int preferredWidth() const
        {
            float w = 0.0f;
            for (auto& s : items())
                w += pro::Pills::itemWidth (s, 14, 12.5f) + 2.0f;
            return (int) std::ceil (w);
        }

        void paint (juce::Graphics& g) override
        {
            widths = pro::Pills::draw (g, getLocalBounds().toFloat(), items(), selected, getHeight(), 14, 12.5f, 2.0f,
                                       pro::lookOf (*this));
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            float x = 0.0f;
            for (int i = 0; i < (int) widths.size(); ++i)
            {
                if (e.position.x >= x && e.position.x < x + widths[(size_t) i] + 2.0f)
                {
                    selected = i;
                    if (onSelect != nullptr)
                        onSelect (i);
                    repaint();
                    return;
                }
                x += widths[(size_t) i] + 2.0f;
            }
        }

    private:
        std::vector<float> widths;
    };

    //==============================================================================
    /** Beschriftung über einem Bauteil (10,5 px/700, Großbuchstaben, muted). */
    class Caption : public juce::Component
    {
    public:
        explicit Caption (juce::String key) : textKey (std::move (key))   { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override
        {
            const auto& T = pro::lookOf (*this).tokens();
            pro::drawText (g, pro::upper (pb::tr (textKey)), getLocalBounds().toFloat(), pro::font (10.5f, pro::Weight::bold, 0.14f),
                           T.muted, juce::Justification::centredLeft);
        }
    private:
        juce::String textKey;
    };

    //==============================================================================
    /** Drei eigene Farben (leise, mittel, laut) als Kreise; Klick öffnet den Farbwähler und schaltet auf "Custom".
        Daneben die Legende des aktuellen Verlaufs mit dem Bereich in dB. */
    class Swatches : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Swatches (ViewModel& m) : model (m)  { setTooltip (pb::tr ("tip.swatches")); }

        static constexpr float dot = 20.0f, gap = 8.0f, legendW = 150.0f;

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const auto custom = model.processor.customColours();
            for (int i = 0; i < 3; ++i)
            {
                const auto r = dotArea (i);
                g.setColour (custom[(size_t) i]);
                g.fillEllipse (r);
                g.setColour (hover == i ? T.text : T.line2);
                g.drawEllipse (r.reduced (0.5f), hover == i ? 1.5f : 1.0f);
            }

            auto legend = Rectangle<float> (3.0f * (dot + gap) + 6.0f, 4.0f, legendW, 10.0f);
            juce::ColourGradient cg (model.gradient.quiet(), legend.getX(), 0.0f, model.gradient.loud(), legend.getRight(), 0.0f, false);
            for (auto& [p, c] : model.gradient.stops)
                cg.addColour (juce::jlimit (0.0, 1.0, (double) p), c);
            g.setGradientFill (cg);
            g.fillRoundedRectangle (legend, 5.0f);
            const auto f = pro::font (10.0f, pro::Weight::semiBold, 0.0f, true);
            pro::drawText (g, pro::fmt::db (model.floorDb()), { legend.getX(), legend.getBottom() + 3.0f, 70.0f, 12.0f }, f, T.faint,
                           juce::Justification::centredLeft);
            pro::drawText (g, "0 dB", { legend.getRight() - 50.0f, legend.getBottom() + 3.0f, 50.0f, 12.0f }, f, T.faint,
                           juce::Justification::centredRight);
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            int h = -1;
            for (int i = 0; i < 3; ++i)
                if (dotArea (i).expanded (2.0f).contains (e.position))
                    h = i;
            if (h != hover) { hover = h; repaint(); }
        }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

        void mouseUp (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < 3; ++i)
                if (dotArea (i).expanded (2.0f).contains (e.position))
                    openPicker (i);
        }

        std::function<void()> onChange;

    private:
        Rectangle<float> dotArea (int i) const   { return { (float) i * (dot + gap), 0.0f, dot, dot }; }

        class Picker : public juce::Component, private juce::ChangeListener
        {
        public:
            Picker (Swatches& s, int idx) : owner (s), index (idx)
            {
                selector.setCurrentColour (owner.model.processor.customColours()[(size_t) index]);
                selector.addChangeListener (this);
                addAndMakeVisible (selector);
                setSize (260, 240);
            }
            ~Picker() override   { selector.removeChangeListener (this); }
            void resized() override   { selector.setBounds (getLocalBounds()); }

        private:
            void changeListenerCallback (juce::ChangeBroadcaster*) override
            {
                auto& p = owner.model.processor;
                p.setCustomColour (index, selector.getCurrentColour().withAlpha (1.0f));
                if (auto* prm = p.params.getParameter ("scheme"))
                    if ((int) paramValue (p.params, "scheme") != loudness::custom)
                        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) loudness::custom));
                owner.repaint();
                if (owner.onChange != nullptr)
                    owner.onChange();
            }
            Swatches& owner;
            int index;
            juce::ColourSelector selector { juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders };
        };

        void openPicker (int index)
        {
            auto picker = std::make_unique<Picker> (*this, index);
            auto area = localAreaToGlobal (dotArea (index).toNearestInt());
            juce::CallOutBox::launchAsynchronously (std::move (picker), area, nullptr);
        }

        ViewModel& model;
        int hover = -1;
    };
}
