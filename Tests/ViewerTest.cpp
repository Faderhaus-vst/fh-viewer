// Messprogramm für FH Viewer (ohne Editor): Lautheitsfarben, Abgriff ohne Sperren, Wellenform-Daten.
#include "AudioTap.h"
#include "Loudness.h"
#include "Waveform.h"
#include "DemoSignal.h"
#include "Features.h"
#include "PbTest.h"

namespace
{
    bool sameColour (juce::Colour a, juce::Colour b, int tol = 1)
    {
        return std::abs ((int) a.getRed() - (int) b.getRed()) <= tol && std::abs ((int) a.getGreen() - (int) b.getGreen()) <= tol
            && std::abs ((int) a.getBlue() - (int) b.getBlue()) <= tol;
    }
}

int main()
{
    pbtest::Report r ("FH Viewer");
    constexpr double sr = 48000.0;

    //--- Lautheitsfarben ------------------------------------------------------------------
    {
        const auto custom = loudness::CustomColours { juce::Colour (0xff102030), juce::Colour (0xff808080), juce::Colour (0xfff0e0d0) };
        const auto g = loudness::gradientFor (loudness::faderhaus, juce::Colours::red, custom);
        const float floorDb = -42.0f;

        r.check (loudness::levelToT (-60.0f, floorDb) == 0.0f, "unter dem Bereich: 0");
        r.check (loudness::levelToT (0.0f, floorDb) == 1.0f, "0 dB: 1");
        r.check (std::abs (loudness::levelToT (-21.0f, floorDb) - 0.5f) < 1.0e-5f, "Mitte des Bereichs: 0,5");
        r.check (sameColour (loudness::colourForRms (g, 0.0f, floorDb), juce::Colour (0xff4aa8ff)), "Stille = leise Farbe (#4AA8FF)");
        r.check (sameColour (loudness::colourForRms (g, 0.7071f, floorDb), juce::Colour (0xffff3b30)),
                 "Sinus 0 dBFS (RMS -3 dB) = laute Farbe (#FF3B30)");

        // monoton: t steigt mit dem Pegel
        bool monotonic = true;
        float last = -1.0f;
        for (float db = -70.0f; db <= 3.0f; db += 0.5f)
        {
            const float t = loudness::rmsToT (juce::Decibels::decibelsToGain (db), floorDb);
            monotonic = monotonic && t >= last;
            last = t;
        }
        r.check (monotonic, "Abbildung steigt mit dem Pegel");

        // eigene Farben: Enden exakt, Mitte exakt, dazwischen gemischt
        const auto c = loudness::gradientFor (loudness::custom, juce::Colours::red, custom);
        r.check (sameColour (c.at (0.0f), custom[0], 0) && sameColour (c.at (1.0f), custom[2], 0) && sameColour (c.at (0.5f), custom[1], 0),
                 "eigene Farben: leise / mittel / laut exakt");
        const auto q = c.at (0.25f);
        r.check (sameColour (q, custom[0].interpolatedWith (custom[1], 0.5f), 1), "eigene Farben: Viertel = Mischung leise/mittel");

        // alle Vorlagen: Stopps aufsteigend, Enden bei 0 und 1
        bool ok = true;
        for (int s = 0; s < loudness::numSchemes; ++s)
        {
            const auto gs = loudness::gradientFor (s, juce::Colour (0xffe45bff), custom);
            ok = ok && gs.stops.size() >= 2 && gs.stops.front().first == 0.0f && gs.stops.back().first == 1.0f;
            for (size_t i = 1; i < gs.stops.size(); ++i)
                ok = ok && gs.stops[i].first > gs.stops[i - 1].first;
        }
        r.check (ok && loudness::schemeKeys().size() == loudness::numSchemes, "alle Vorlagen gültig (0..1, aufsteigend)");

        r.check (loudness::fromHex (loudness::toHex (juce::Colour (0xff12ab9c)), {}) == juce::Colour (0xff12ab9c)
                 && loudness::fromHex ("kaputt", juce::Colours::green) == juce::Colours::green,
                 "Farbe als #RRGGBB hin und zurück");
    }

    //--- Abgriff ---------------------------------------------------------------------------
    {
        AudioTap tap;
        tap.prepare (sr);
        auto x = demo::track (1.0, sr);
        const int block = 480;
        std::vector<float> l ((size_t) x.getNumSamples()), rr ((size_t) x.getNumSamples());
        int got = 0;
        for (int i = 0; i + block <= x.getNumSamples(); i += block)
        {
            tap.push (x.getReadPointer (0, i), x.getReadPointer (1, i), block, false);
            got += tap.pull (l.data() + got, rr.data() + got, (int) l.size() - got);
        }
        bool same = got == x.getNumSamples();
        for (int i = 0; same && i < got; ++i)
            same = l[(size_t) i] == x.getSample (0, i) && rr[(size_t) i] == x.getSample (1, i);
        r.check (same, "Abgriff liefert jedes Sample unverändert und in Reihenfolge");

        // voller Ring: Audio-Thread verwirft statt zu warten
        tap.discardPending();
        auto big = pbtest::noise (4.0, sr, 0.5f);
        for (int i = 0; i + block <= big.getNumSamples(); i += block)
            tap.push (big.getReadPointer (0, i), big.getReadPointer (1, i), block, false);
        r.check (tap.available() <= AudioTap::ringFrames && tap.droppedFrames() > 0, "voller Ring: verwirft, blockiert nicht");

        // Aufnahme sofort
        tap.startCapture();
        for (int i = 0; i + block <= x.getNumSamples(); i += block)
            tap.push (x.getReadPointer (0, i), x.getReadPointer (1, i), block, false);
        tap.stopCapture();
        bool capOk = tap.captured() == x.getNumSamples();
        for (int i = 0; capOk && i < tap.captured(); i += 97)
            capOk = tap.captureData (0)[i] == x.getSample (0, i) && tap.captureData (1)[i] == x.getSample (1, i);
        r.check (capOk, "Aufnahme: alle Samples bitgenau");

        // Bereit: startet mit dem Transport, endet mit dem Stopp
        const int gen = tap.captureGeneration();
        tap.armCapture();
        tap.push (x.getReadPointer (0), x.getReadPointer (1), block, false);
        const bool waited = tap.captured() == tap.captured() && tap.captureState() == AudioTap::CaptureState::armed;
        tap.push (x.getReadPointer (0), x.getReadPointer (1), block, true);
        tap.push (x.getReadPointer (0), x.getReadPointer (1), block, true);
        const bool recorded = tap.captureState() == AudioTap::CaptureState::recording && tap.captured() == 2 * block;
        tap.push (x.getReadPointer (0), x.getReadPointer (1), block, false);
        r.check (waited && recorded && tap.captureState() == AudioTap::CaptureState::idle && tap.captured() == 2 * block
                 && tap.captureGeneration() > gen,
                 "Bereit: Aufnahme folgt dem Transport");
    }

    //--- Wellenform-Daten ------------------------------------------------------------------
    {
        auto s = pbtest::sine (1000.0, 2.0, sr, 0.5f);
        WaveSummary sum;
        sum.update (s.getReadPointer (0), s.getReadPointer (1), s.getNumSamples());
        std::vector<WaveColumn> far, near;
        sum.columns (s.getReadPointer (0), s.getReadPointer (1), 0.0, s.getNumSamples(), 100, 2, far);
        sum.columns (s.getReadPointer (0), s.getReadPointer (1), 1000.0, 1000.0 + 4800.0, 100, 2, near);
        bool ok = true;
        for (auto& c : far)
            ok = ok && std::abs (c.hi - 0.5f) < 0.01f && std::abs (c.lo + 0.5f) < 0.01f && std::abs (c.rms - 0.3536f) < 0.01f;
        for (auto& c : near)
            ok = ok && std::abs (c.hi - 0.5f) < 0.01f && std::abs (c.rms - 0.3536f) < 0.02f;
        r.check (ok, "Spalten: Spitze 0,5 / RMS 0,354 bei Sinus (Blöcke und Samples)");

        WaveHistory hist;
        hist.add (s.getReadPointer (0), s.getReadPointer (1), s.getNumSamples());
        std::vector<WaveColumn> live;
        hist.columns ((int) sr, 50, 2, live);
        bool liveOk = live.size() == 50;
        for (auto& c : live)
            liveOk = liveOk && std::abs (c.hi - 0.5f) < 0.01f;
        r.check (liveOk, "Live-Verlauf: letzte Sekunde vollständig");
    }

    //--- Merkmale für die Kreativ-Szene ---------------------------------------------------
    {
        const auto run = [&] (const pbtest::Buffer& b, double seconds, int& kicks)
        {
            FeatureAnalyzer a;
            a.prepare (sr);
            std::vector<float> win ((size_t) FeatureAnalyzer::fftSize);
            Features f;
            kicks = 0;
            for (int k = 0; k < (int) (seconds * 30.0); ++k)
            {
                FeatureAnalyzer::windowFrom (b.getReadPointer (0), b.getReadPointer (1), b.getNumSamples(), (int64_t) (k / 30.0 * sr), win.data());
                f = a.update (win.data(), 1.0f / 30.0f);
                kicks += f.kickHit ? 1 : 0;
                if (f.kickHit && juce::SystemStats::getEnvironmentVariable ("PB_TRACE_DRUMS", {}) == "live")
                {
                    const auto& tr = a.trace();
                    std::printf ("      t %.3f %s low %d (%.3f / %.3f) click %d mid %d high %d tonal %d held %d decay %d" "\n",
                                 k / 30.0, f.drumKick ? "KICK " : "SNARE", (int) tr.lowJump, tr.lowPeak, tr.lowBefore, (int) tr.click,
                                 (int) tr.midPerc, (int) tr.highPerc, (int) tr.tonal, (int) tr.held, (int) tr.needsDecay);
                }
            }
            return f;
        };
        int kicks = 0;
        const auto bass = run (pbtest::sine (60.0, 2.0, sr, 0.5f), 2.0, kicks);
        const auto hiss = run (pbtest::sine (8000.0, 2.0, sr, 0.5f), 2.0, kicks);
        r.check (bass.low > 0.7f && bass.high < 0.2f && hiss.high > 0.6f && hiss.low < 0.2f,
                 "Bänder: 60 Hz = Bass, 8 kHz = Höhen");
        const auto silent = run (pbtest::silence (1.0, sr), 1.0, kicks);
        r.check (silent.energy == 0.0f && kicks == 0, "Stille: keine Energie, kein Kick");
        run (demo::track (8.0, sr), 8.0, kicks);   // 120 BPM: 16 Schläge in 8 s
        r.check (kicks >= 14 && kicks <= 17, "Impacts im Testsignal (120 BPM, 8 s, 16 Schläge): " + juce::String (kicks));
    }

    //--- Anschlag (Features::attack): sofort, höchstens ein Bild nach dem Schlag ----------
    {
        // live gerechnet (ohne Vorausschau); Latenz = Ende des Bildes, das den Anschlag meldet, minus Zeitpunkt des Schlags
        const auto measure = [&] (const pbtest::Buffer& b, const std::vector<double>& onsets, int fps, int& found, double& meanMs, double& maxMs, int& maxExtra, int& total)
        {
            FeatureAnalyzer a;
            a.prepare (sr);
            std::vector<float> win ((size_t) FeatureAnalyzer::fftSize);
            std::vector<double> hits;
            const int frames = (int) (b.getNumSamples() / sr * fps);
            int64_t prevEnd = 0;
            for (int k = 0; k < frames; ++k)
            {
                const auto end = (int64_t) std::llround ((k + 1) / (double) fps * sr);
                FeatureAnalyzer::windowFrom (b.getReadPointer (0), b.getReadPointer (1), b.getNumSamples(), end, win.data());
                const auto& f = a.update (win.data(), 1.0f / (float) fps, (int) (end - prevEnd));
                prevEnd = end;
                if (f.attack > 0.0f)
                    hits.push_back ((k + 1) / (double) fps);
            }
            total = (int) hits.size();
            found = maxExtra = 0;
            meanMs = maxMs = 0.0;
            for (double t0 : onsets)
            {
                const double frameEnd = std::ceil (t0 * fps + 1.0e-9) / fps;   // Ende des Bildes, in dem der Schlag liegt
                for (double h : hits)
                    if (h >= frameEnd - 1.0e-6 && h < t0 + 0.12)
                    {
                        ++found;
                        const double ms = (h - t0) * 1000.0;
                        meanMs += ms;
                        maxMs = juce::jmax (maxMs, ms);
                        maxExtra = juce::jmax (maxExtra, (int) std::llround ((h - frameEnd) * fps));
                        break;
                    }
            }
            if (found > 0)
                meanMs /= found;
        };
        // harte Drums: 140 BPM, Schläge auf den 16teln 0 3 4 6 10 12 13 15
        std::vector<double> drumOnsets, mixOnsets;
        const double step = 60.0 / 140.0 / 4.0;
        for (int s = 0; s * step < 7.8; ++s)
            for (int hitStep : { 0, 3, 4, 6, 10, 12, 13, 15 })
                if (s % 16 == hitStep && s > 0)
                    drumOnsets.push_back (s * step);
        for (double t = 0.5; t < 7.8; t += 0.5)
            mixOnsets.push_back (t);
        const auto drums = demo::hardDrums (8.0, sr), mix = demo::track (8.0, sr, 0.6f), quiet = demo::pad (8.0, sr);
        for (int fps : { 30, 60 })
        {
            int found = 0, extra = 0, total = 0;
            double meanMs = 0.0, maxMs = 0.0;
            measure (drums, drumOnsets, fps, found, meanMs, maxMs, extra, total);
            r.check (found >= (int) drumOnsets.size() - 1 && extra <= 1,
                     "Anschlag, harte Drums, " + juce::String (fps) + " fps: " + juce::String (found) + " von " + juce::String ((int) drumOnsets.size())
                         + ", im Mittel " + juce::String (meanMs, 1) + " ms, höchstens " + juce::String (maxMs, 1) + " ms (" + juce::String (extra) + " Bild zusätzlich)");
            measure (mix, mixOnsets, fps, found, meanMs, maxMs, extra, total);
            r.check (found >= (int) mixOnsets.size() - 1 && extra <= 1,
                     "Anschlag, voller Mix, " + juce::String (fps) + " fps: " + juce::String (found) + " von " + juce::String ((int) mixOnsets.size())
                         + ", im Mittel " + juce::String (meanMs, 1) + " ms, höchstens " + juce::String (maxMs, 1) + " ms (" + juce::String (extra) + " Bild zusätzlich)");
            measure (quiet, {}, fps, found, meanMs, maxMs, extra, total);
            r.check (total == 0, "Anschlag, ruhige Fläche, " + juce::String (fps) + " fps: " + juce::String (total) + " (soll 0)");
        }
    }

    //--- Impacts nur vom Schlagzeug -------------------------------------------------------
    {
        const double twoPi = juce::MathConstants<double>::twoPi;
        const int n = (int) (8.0 * sr);
        const auto make = [&] (bool drums, bool bass, bool vocal, bool pad, bool beaterClick = false)
        {
            pbtest::Buffer b (2, n);
            b.clear();
            juce::Random rng (99);
            auto* l = b.getWritePointer (0);
            double kickPhase = 0.0, bassPhase = 0.0, vocalPhase = 0.0, padPhase[3] {};
            float hatLp = 0.0f;
            const double bassNotes[] { 55.0, 82.41, 65.41, 98.0, 73.42, 55.0, 61.74, 49.0 };
            const double vocalNotes[] { 220.0, 246.94, 293.66, 261.63, 329.63, 196.0 };
            for (int i = 0; i < n; ++i)
            {
                const double t = i / sr;
                float x = 0.0f;
                if (drums)
                {
                    const double inBeat = std::fmod (t, 0.5);
                    const int beat = (int) (t / 0.5);
                    kickPhase += twoPi * (45.0 + 90.0 * std::exp (-inBeat * 30.0)) / sr;
                    x += (float) (0.5 * std::sin (kickPhase) * std::exp (-inBeat * 9.0));
                    if (beaterClick)   // Anschlag des Schlägels: 3 ms Rauschen
                        x += (rng.nextFloat() * 2.0f - 1.0f) * (float) (0.2 * std::exp (-inBeat * 700.0));
                    if (beat % 2 == 1)
                        x += (float) ((rng.nextFloat() * 2.0f - 1.0f) * 0.3 * std::exp (-inBeat * 18.0));
                    const float noise = rng.nextFloat() * 2.0f - 1.0f;
                    hatLp += 0.35f * (noise - hatLp);
                    x += (noise - hatLp) * (float) (0.12 * std::exp (-std::fmod (t, 0.25) * 60.0));
                }
                if (bass)
                {
                    // Bass mit Obertönen: abwechselnd gebunden und abgesetzt, Anschlag 12 ms, Ton bleibt stehen
                    const double inNote = std::fmod (t + 0.13, 0.4);
                    const int note = (int) ((t + 0.13) / 0.4);
                    bassPhase += twoPi * bassNotes[note % 8] / sr;
                    // gerade Töne: Anschlag, dann bis zum nächsten Ton gehalten; ungerade: gebunden begonnen, am Ende abgesetzt
                    const double env = note % 2 == 0 ? juce::jmin (1.0, inNote / 0.012) : (inNote > 0.33 ? juce::jmax (0.0, (0.4 - inNote) / 0.07) : 1.0);
                    x += (float) (0.4 * env * std::tanh (2.5 * std::sin (bassPhase)));
                }
                if (vocal)
                {
                    // Gesang ohne Zischlaute: Obertonreihe mit Vibrato, neue Töne alle 0,55 s, Anschlag 25 ms
                    const double inNote = std::fmod (t + 0.07, 0.55);
                    const int note = (int) ((t + 0.07) / 0.55);
                    const double f0 = vocalNotes[note % 6] * (1.0 + 0.012 * std::sin (twoPi * 5.5 * t));
                    vocalPhase += twoPi * f0 / sr;
                    const double env = juce::jmin (1.0, inNote / 0.025) * (inNote > 0.45 ? juce::jmax (0.0, (0.55 - inNote) / 0.1) : 1.0);
                    double v = 0.0;
                    for (int h = 1; h <= 16; ++h)
                        v += std::sin (vocalPhase * h) / h * (h == 3 || h == 4 || h == 11 ? 2.0 : 1.0);
                    x += (float) (0.18 * env * v);
                }
                if (pad)
                {
                    const double chord[] { 220.0, 277.18, 329.63 };
                    for (int k = 0; k < 3; ++k)
                    {
                        padPhase[k] += twoPi * chord[k] / sr;
                        x += (float) (0.12 * (0.5 + 0.5 * std::sin (twoPi * 0.4 * t + k)) * std::sin (padPhase[k]) );
                    }
                }
                l[i] = x * (float) juce::jmin (1.0, t / 0.3);   // einblenden: der Anfang soll kein Schlag sein
            }
            b.copyFrom (1, 0, b, 0, 0, n);
            return b;
        };
        bool traceBeats = false;
        // live = ohne Vorausschau (wie die Vorschau), sonst wie der Video-Export
        const auto impacts = [&] (const pbtest::Buffer& b, bool live, int& sparkles)
        {
            FeatureAnalyzer a;
            a.prepare (sr);
            std::vector<float> win ((size_t) FeatureAnalyzer::fftSize), fut;
            int hits = 0;
            sparkles = 0;
            const float* x = b.getReadPointer (0);
            for (int k = 0; k < 8 * 30; ++k)
            {
                const auto end = (int64_t) ((k + 1) / 30.0 * sr);
                FeatureAnalyzer::windowFrom (x, x, b.getNumSamples(), end, win.data());
                if (! live)
                {
                    const auto f1 = juce::jmin ((int64_t) b.getNumSamples(), end + (int64_t) (FeatureAnalyzer::futureSeconds * sr));
                    fut.assign (x + juce::jmin (end, f1), x + f1);
                    a.setFuture (fut.data(), (int) fut.size());
                }
                const auto& f = a.update (win.data(), 1.0f / 30.0f);
                hits += f.kickHit ? 1 : 0;
                sparkles += f.sparkleHit ? 1 : 0;
                if (traceBeats && ! live)
                {
                    const double t = (k + 1) / 30.0, inBeat = std::fmod (t, 0.5);
                    if (inBeat < 0.11 || f.kickHit)
                    {
                        const auto& tr = a.trace();
                        std::printf ("      t %.3f %s low %d (%.3f / %.3f) click %d mid %d (flat %.2f over %.1f) high %d (flat %.2f over %.1f) tonal %d held %d decay %d" "\n",
                                     t, f.drumKick ? "KICK " : f.drumSnare ? "SNARE" : "     ", (int) tr.lowJump, tr.lowPeak, tr.lowBefore, (int) tr.click,
                                     (int) tr.midPerc, tr.midFlatness, tr.midOverFloor, (int) tr.highPerc, tr.highFlatness, tr.highOverFloor, (int) tr.tonal, (int) tr.held, (int) tr.needsDecay);
                    }
                }
            }
            return hits;
        };
        int sp = 0;
        if (juce::SystemStats::getEnvironmentVariable ("PB_TRACE_DRUMS", {}).isNotEmpty())
        {
            traceBeats = true;
            const auto which = juce::SystemStats::getEnvironmentVariable ("PB_TRACE_DRUMS", {});
            impacts (which == "demo" ? demo::track (8.0, sr) : which == "bass" ? make (false, true, false, false) : make (true, true, true, true, true), false, sp);
            traceBeats = false;
            const int dv = impacts (demo::track (8.0, sr), false, sp), dl = impacts (demo::track (8.0, sr), true, sp);
            std::printf ("      Demo-Stueck: %d im Video, %d live" "\n", dv, dl);
        }
        const auto report = [&] (const char* name, const pbtest::Buffer& b, int lo, int hi, int liveLo, int liveHi)
        {
            const int video = impacts (b, false, sp), live = impacts (b, true, sp);
            r.check (video >= lo && video <= hi && live >= liveLo && live <= liveHi,
                     juce::String::fromUTF8 (name) + ": " + juce::String (video) + " Impacts im Video, " + juce::String (live) + " live");
        };
        // 8 s bei 120 BPM: 16 Kicks, die Snare fällt auf jeden zweiten davon -> 16 Impacts
        report ("Nur Schlagzeug (16 Schläge)", make (true, false, false, false), 15, 17, 15, 17);
        report ("Nur Bass, 20 Töne (soll 0)", make (false, true, false, false), 0, 0, 0, 2);
        report ("Nur Gesang mit Vibrato, 15 Töne (soll 0)", make (false, false, true, false), 0, 0, 0, 0);
        report ("Nur Fläche (soll 0)", make (false, false, false, true), 0, 0, 0, 0);
        report ("Bass + Gesang + Fläche ohne Schlagzeug (soll 0)", make (false, true, true, true), 0, 1, 0, 2);
        // Bass so laut wie der Kick, dazu Gesang und Fläche: nie mehr Impacts als Schläge, einzelne Lücken erlaubt
        // (wo sich Kick und Basston im Tiefton gerade auslöschen)
        report ("Alles zusammen, Kick mit Anschlag (16 Schläge, Lücken erlaubt)", make (true, true, true, true, true), 12, 16, 12, 16);
        report ("Alles zusammen, Kick ohne Anschlag (16 Schläge, Lücken erlaubt)", make (true, true, true, true), 10, 16, 10, 16);
        impacts (make (true, false, false, false), false, sp);
        r.check (sp >= 20 && sp <= 34, "Hi-Hats als Funken (32 Achtel): " + juce::String (sp));
        impacts (make (false, true, true, true), false, sp);
        r.check (sp <= 4, "Ohne Schlagzeug kaum Funken (8 s): " + juce::String (sp));
    }

    return r.finish();
}
