// FH Viewer: Prüfung am ganzen Plugin (gegen den Plugin-Code gelinkt).
//   - Audio läuft bitgenau durch (Processor mit Bypass-Rahmen des Kits), Latenz 0
//   - der Abgriff bekommt genau dieselben Samples
//   - kurzer Offline-Render: gültige MP4 (H.264 + AAC), 1920 x 1080, 30 fps, erwartete Länge
//
// Beispielvideo: PluginTest.exe --sample <datei.mp4> [sekunden] [preset-index] rendert das Testsignal mit einem Look.

#include <juce_audio_processors/juce_audio_processors.h>
#include "ViewerProcessor.h"
#include "DemoSignal.h"
#include "DemoImage.h"
#include "VideoExporter.h"
#include "Mp4Writer.h"
#include "Scene.h"
#include "Themes.h"
#include "Fonts.h"
#include "VisualsBridge.h"
#include "GlOffscreen.h"
#include "ScopeRenderer.h"
#include <cstdio>

#ifdef _WIN32
extern "C" __declspec (dllimport) int __stdcall SetConsoleOutputCP (unsigned int);
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
    int failures = 0;
    bool check (bool ok, const char* what)
    {
        std::printf ("  [%s] %s\n", ok ? " OK " : "FAIL", what);
        failures += ok ? 0 : 1;
        return ok;
    }
}

int main (int argc, char** argv)
{
   #ifdef _WIN32
    SetConsoleOutputCP (65001);
   #endif
    std::printf ("FH Viewer - Plugin-Test\n\n");
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));

    constexpr double sr = 48000.0;
    constexpr int block = 512;
    std::unique_ptr<juce::AudioProcessor> plugin (createPluginFilter());
    auto& vp = dynamic_cast<ViewerProcessor&> (*plugin);
    plugin->setPlayConfigDetails (2, 2, sr, block);
    plugin->prepareToPlay (sr, block);

    //--- Durchlauf bitgenau --------------------------------------------------------------
    {
        auto input = demo::track (3.0, sr, 0.9f);
        // auch Extremwerte und Denormale dürfen nicht verändert werden
        input.setSample (0, 100, 1.0e-39f);
        input.setSample (1, 200, -1.0f);
        input.setSample (0, 300, 4.0f);
        auto output = input;
        juce::MidiBuffer midi;
        vp.tap.discardPending();
        std::vector<float> l ((size_t) input.getNumSamples()), r ((size_t) input.getNumSamples());
        int got = 0;
        for (int i = 0; i < output.getNumSamples(); i += block)
        {
            const int n = juce::jmin (block, output.getNumSamples() - i);
            juce::AudioBuffer<float> view (output.getArrayOfWritePointers(), 2, i, n);
            plugin->processBlock (view, midi);
            got += vp.tap.pull (l.data() + got, r.data() + got, (int) l.size() - got);
        }
        bool exact = true;
        for (int ch = 0; ch < 2 && exact; ++ch)
            exact = std::memcmp (input.getReadPointer (ch), output.getReadPointer (ch), sizeof (float) * (size_t) input.getNumSamples()) == 0;
        check (exact, "Audio läuft bitgenau durch (3 s Testsignal, Block 512)");
        check (plugin->getLatencySamples() == 0, "Latenz 0");

        // ScopedNoDenormals im Rahmen darf das Signal selbst nicht anfassen: Vergleich oben ist bitweise (memcmp)
        bool tapSame = got == input.getNumSamples();
        for (int i = 0; tapSame && i < got; ++i)
            tapSame = l[(size_t) i] == input.getSample (0, i) && r[(size_t) i] == input.getSample (1, i);
        check (tapSame, "Abgriff bekommt dieselben Samples");
    }

    //--- Themes und Schriften ---------------------------------------------------------------
    {
        bool ok = themes::keys().size() == themes::numThemes;
        juce::int64 last = 0;
        for (int t = 1; t < themes::numThemes; ++t)
        {
            const auto img = themes::render (t, 480, 270);
            juce::int64 sum = 0;
            for (int y = 0; y < 270; y += 9)
                for (int x = 0; x < 480; x += 7)
                    sum += img.getPixelAt (x, y).getRed() * 3 + img.getPixelAt (x, y).getGreen() * 5 + img.getPixelAt (x, y).getBlue() * 7;
            ok = ok && img.isValid() && sum > 0 && sum != last && img.getPixelAt (240, 135).getAlpha() == 255;
            last = sum;
        }
        const auto full = themes::render (themes::synthwave);
        check (ok && full.getWidth() == 1920 && full.getHeight() == 1080, "Hintergrund-Themes: 8 Bilder, deckend, verschieden, 1920 x 1080");

        bool fontsOk = fonts::names().size() >= 14 && fonts::names()[12] == "Oswald" && fonts::names()[13] == "Permanent Marker";
        for (int i = 0; i < fonts::names().size(); ++i)
        {
            const auto f = fonts::make (i, true, 72.0f, 10.0f);
            juce::GlyphArrangement ga;
            ga.addLineOfText (f, "Night Signals", 0.0f, 0.0f);
            fontsOk = fontsOk && ga.getBoundingBox (0, -1, true).getWidth() > 150.0f;
        }
        check (fontsOk, "Schriften: jede liefert Text in der gewünschten Größe");

        // Textbild wie im Export: jede Schrift zeichnet etwas, und jede sieht anders aus
        {
            SceneSettings ts;
            ts.title = "Night Signals";
            ts.artist = "Faderhaus";
            std::vector<juce::int64> sums;
            bool drawn = true;
            for (int i = 0; i < fonts::names().size(); ++i)
            {
                ts.font = i;
                const auto img = scene::renderText (ts, 1920, 1080);
                juce::int64 sum = 0, weight = 1;
                const juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
                for (int y = 0; y < img.getHeight(); y += 2)
                    for (int x = 0; x < img.getWidth(); x += 2)
                        sum += (juce::int64) bd.getPixelColour (x, y).getAlpha() * (weight = weight % 1009 + 1);
                drawn = drawn && sum > 0;
                sums.push_back (sum);
            }
            bool distinct = true;
           #ifdef _WIN32   // sonst ersetzen eingebettete Schriften die von Windows
            for (size_t i = 0; i < sums.size(); ++i)
                for (size_t j = i + 1; j < sums.size(); ++j)
                    distinct = distinct && sums[i] != sums[j];
           #endif
            check (drawn && distinct, "Schriften im Export-Textbild: alle zeichnen, keine fällt auf eine andere zurück");
        }

        // Wellenform wächst um ihren Mittelpunkt, Seitenverhältnis bleibt
        SceneSettings a, b;
        a.waveSize = 0.2f; b.waveSize = 0.9f;
        bool waveOk = true;
        for (int pos = 0; pos < 3; ++pos)
        {
            a.wavePos = b.wavePos = pos;
            const auto wa = scene::waveBox (a, 1920.0f, 1080.0f), wb = scene::waveBox (b, 1920.0f, 1080.0f);
            const float ra = (wa.x1 - wa.x0) / wa.half, rb = (wb.x1 - wb.x0) / wb.half;
            waveOk = waveOk && wa.yc == wb.yc && std::abs ((wa.x0 + wa.x1) - (wb.x0 + wb.x1)) < 0.01f && std::abs (ra - rb) < 0.01f
                  && wb.yc - wb.half > 0.0f && wb.yc + wb.half < 1080.0f && wb.half > wa.half;
        }
        check (waveOk, "Wellenform: Größe ändert sich um die Mitte, gleiches Seitenverhältnis, bleibt im Bild");
    }

    //--- FH Scope Link: Strahl eines Oszilloskops zeitgleich zum Audio aufnehmen ------------
    {
        namespace sl = fh::scopelink;
        sl::Writer writer;
        const bool opened = writer.open();
        writer.setIdentity ("Test Scope", 0xff3dff8au);
        sl::DisplayParams dp;
        dp.persistence = 0.2f;
        writer.setParams (dp);
        writer.heartbeat();

        sl::SlotInfo list[sl::kMaxSlots];
        const int found = vp.scope.list (list, sl::kMaxSlots);
        int slot = -1;
        for (int i = 0; i < found; ++i)
            if (juce::String::fromUTF8 (list[i].name) == "Test Scope")
                slot = list[i].slot;
        check (opened && slot >= 0, "Scope Link: laufendes Oszilloskop wird gefunden (Name)");

        vp.scope.follow (slot);
        vp.scope.prepareCapture ((int) (sr * AudioTap::maxCaptureSeconds));
        auto audio = demo::track (1.0, sr);
        juce::MidiBuffer midi;
        // erster Block: Lesezeiger setzt sich auf "jetzt"
        {
            juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), 2, 0, block);
            plugin->processBlock (view, midi);
        }
        vp.tap.startCapture();
        std::vector<sl::BeamSample> beam ((size_t) block);
        int written = 0;
        for (int i = 0; i + block <= audio.getNumSamples(); i += block)
        {
            for (int k = 0; k < block; ++k)   // Kreis: x = cos, y = sin, Index im z-losen Winkel wiedererkennbar
            {
                const float a = (float) (written + k) * 0.01f;
                beam[(size_t) k] = { 0.8f * std::cos (a), 0.8f * std::sin (a), 1.0f };
            }
            writer.write (beam.data(), block);
            written += block;
            juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), 2, i, block);
            plugin->processBlock (view, midi);
        }
        vp.tap.stopCapture();
        const int gen = vp.tap.captureGeneration();
        const int got = vp.scope.captured (gen);
        bool aligned = got == vp.tap.captured() && got == written;
        for (int i = 0; aligned && i < got; i += 37)
        {
            const auto s = ScopeTap::unpack (vp.scope.data()[i]);
            aligned = std::abs (s.x - 0.8f * std::cos ((float) i * 0.01f)) < 0.001f && std::abs (s.y - 0.8f * std::sin ((float) i * 0.01f)) < 0.001f
                   && s.z > 0.99f;
        }
        check (aligned, "Scope Link: Strahl zeitgleich zum Audio aufgenommen (gleicher Index, Werte stimmen)");

        // Video mit dem Oszilloskop als Bild: aufgenommener Strahl, und ohne Oszilloskop das Stereosignal als X/Y
        vp.presets().loadDefault();
        if (auto* prm = vp.params.getParameter ("visual"))
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) viewer::visScope));
        VideoExporter::Job job;
        job.audio = vp.tap.copyCapture();
        job.sampleRate = sr;
        job.settings = SceneSettings::fromProcessor (vp);
        job.beam.assign (vp.scope.data(), vp.scope.data() + got);
        job.scopeParams = vp.scope.capturedParams();
        job.output = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fh-viewer-scope.mp4");
        job.width = 1280;
        job.height = 720;
        juce::String error;
        const bool ok = VideoExporter::render (job, error);
        const auto pr = Mp4Writer::probe (job.output);
        job.beam.clear();
        juce::String error2;
        const bool ok2 = VideoExporter::render (job, error2);
        check (ok && pr.ok && ok2 && std::abs (pr.seconds - (double) got / sr) < 0.1, "Scope Link: Video mit Oszilloskop-Bild (Strahl und X/Y-Ersatz)");
        job.output.deleteFile();
        vp.scope.follow (-1);
        vp.tap.clearCapture();
    }

    //--- Oszilloskop-Shader übersetzen (ein Fehler dort ließe das Bild still leer) -----------------
    {
        GlOffscreen context;
        juce::String scopeError;
        bool shadersOk = false;
        if (context.create())
        {
            ScopeRenderer scopeRenderer;
            shadersOk = scopeRenderer.init (scopeError);
            scopeRenderer.release();
            context.destroy();
        }
        else
            scopeError = context.error();
        if (! shadersOk)
            std::printf ("    %s" "\n", scopeError.toRawUTF8());
        check (shadersOk, "Oszilloskop: Shader werden übersetzt");
    }

    //--- FH Visuals Engine: Szenen als Bild ------------------------------------------------------
    if (VisualsBridge::available())
    {
        const auto track = demo::track (1.0, sr, 0.6f);
        const auto run = [&] (int scene, std::vector<uint8_t>& out)
        {
            VisualsBridge bridge;
            bridge.reset (7);
            VisualsBridge::Look look;
            look.scene = scene;
            look.text = "FH";
            bool ok = true;
            const int per = (int) (sr / 30.0);
            for (int k = 0; k < 12 && ok; ++k)
            {
                bridge.pushAudio (track.getReadPointer (0) + k * per, track.getReadPointer (1) + k * per, per, sr);
                ok = bridge.step (look, 1.0f / 30.0f, 320, 180);
            }
            if (! ok)
                std::printf ("    Szene %d: %s\n", scene, bridge.error().toRawUTF8());
            out = bridge.pixels();
            ok = ok && bridge.width() == 320 && bridge.height() == 180;
            bridge.release();
            return ok;
        };
        bool all = VisualsBridge::numScenes() >= 3, lit = true, same = true;   // die eingebauten Szenen; Pakete zum Laden gehören nicht dazu
        for (int scene = 0; scene < VisualsBridge::numScenes(); ++scene)
        {
            std::vector<uint8_t> a, b;
            all = run (scene, a) && all;
            int lo = 255, hi = 0;
            for (size_t i = 0; i + 3 < a.size(); i += 4 * 37)
            {
                const int v = (a[i] + a[i + 1] + a[i + 2]) / 3;
                lo = juce::jmin (lo, v);
                hi = juce::jmax (hi, v);
            }
            if (hi - lo < 24)
            {
                std::printf ("    Szene %d: Bild fast einfarbig (%d..%d)\n", scene, lo, hi);
                lit = false;
            }
            if (scene == 1)
                same = run (scene, b) && a == b;
        }
        check (all, "FH Visuals: alle Szenen rendern (320 x 180, 12 Bilder)");
        check (lit, "FH Visuals: jede Szene zeigt ein Bild (nicht einfarbig)");
        check (same, "FH Visuals: gleiche Folge = gleiche Pixel (Szene Tintensturm)");

        vp.presets().loadDefault();
        for (auto [id, value] : { std::pair<const char*, float> { "visual", (float) viewer::visScene }, { "vis_scene", 1.0f } })
            if (auto* prm = vp.params.getParameter (id))
                prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        VideoExporter::Job job;
        job.audio = demo::track (1.0, sr, 0.6f);
        job.sampleRate = sr;
        job.settings = SceneSettings::fromProcessor (vp);
        job.output = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fh-viewer-visuals.mp4");
        job.width = 1280;
        job.height = 720;
        juce::String error;
        const bool ok = VideoExporter::render (job, error);
        const auto pr = Mp4Writer::probe (job.output);
        if (! ok)
            std::printf ("    Fehler: %s\n", error.toRawUTF8());
        check (ok && pr.ok && std::abs (pr.seconds - 1.0) < 0.1, "FH Visuals: Video mit Szene als Bild (1 s, 720p)");
        job.output.deleteFile();
        vp.presets().loadDefault();
    }
    else
        std::printf ("  [ -- ] FH Visuals Engine nicht im Build\n");

    //--- Video: kurzer Offline-Render ----------------------------------------------------------
    const auto renderLook = [&] (int preset, double seconds, const juce::File& out, int fps, juce::String& error)
    {
        if (preset >= 0)
            vp.presets().loadFactory (preset);
        vp.setProperty (viewer::prop::title, "FH Viewer");
        vp.setProperty (viewer::prop::artist, "Test signal");
        for (auto [env, id] : { std::pair<const char*, const char*> { "PB_DEMO_FONT", "font" }, { "PB_DEMO_VISUAL", "visual" }, { "PB_DEMO_SCENE", "vis_scene" } })
            if (auto v = juce::SystemStats::getEnvironmentVariable (env, {}); v.isNotEmpty())
                if (auto* prm = vp.params.getParameter (id))
                    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v.getIntValue()));
        VideoExporter::Job job;
        job.audio = demo::signal (juce::SystemStats::getEnvironmentVariable ("PB_DEMO_SIGNAL", {}), seconds, sr, 0.6f);
        job.sampleRate = sr;
        job.settings = SceneSettings::fromProcessor (vp);
        const int theme = (int) vp.param ("bg_theme");
        job.background = theme > 0 ? themes::render (theme) : scene::prepareImage (demo::background (1920, 1080));
        job.output = out;
        job.fps = fps;
        int lastPct = -1;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const bool ok = VideoExporter::render (job, error, [&] (float p)
        {
            const int pct = (int) (p * 100.0f);
            if (pct / 10 != lastPct / 10)
                std::printf ("    %d %%\r", pct);
            lastPct = pct;
            return true;
        });
        const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001;
        std::printf ("    %.1f s Video in %.1f s gerendert (%.1f Bilder/s)\n", seconds, secs, seconds * fps / juce::jmax (0.001, secs));
        return ok;
    };

    if (args.size() >= 2 && args[0] == "--sample")
    {
        const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (args[1]);
        const double seconds = args.size() > 2 ? args[2].getDoubleValue() : 12.0;
        const int preset = args.size() > 3 ? args[3].getIntValue() : 0;
        juce::String error;
        const bool ok = renderLook (preset, seconds, out, 30, error);
        const auto pr = Mp4Writer::probe (out);
        std::printf ("  Beispiel: %s  %s  %.2f s  %dx%d  %s/%s\n", out.getFullPathName().toRawUTF8(), ok ? "ok" : error.toRawUTF8(),
                     pr.seconds, pr.width, pr.height, pr.videoCodec.toRawUTF8(), pr.audioCodec.toRawUTF8());
        plugin->releaseResources();
        plugin = nullptr;
        return ok && pr.ok ? 0 : 1;
    }

    {
        const auto out = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fh-viewer-test.mp4");
        juce::String error;
        const double seconds = 2.0;
        const bool ok = renderLook (0, seconds, out, 30, error);
        if (! ok)
            std::printf ("    Fehler: %s\n", error.toRawUTF8());
        check (ok && out.existsAsFile() && out.getSize() > 20000, "Offline-Render: MP4-Datei geschrieben (2 s, 1080p, 30 fps)");
        const auto pr = Mp4Writer::probe (out);
        std::printf ("    Datei: %s, %lld Bytes, Länge %.3f s, %dx%d, %.2f fps, Video %s, Audio %s\n", out.getFullPathName().toRawUTF8(),
                     (long long) out.getSize(), pr.seconds, pr.width, pr.height, pr.fps, pr.videoCodec.toRawUTF8(), pr.audioCodec.toRawUTF8());
        check (pr.ok && pr.videoCodec == "H.264" && pr.audioCodec == "AAC", "MP4 lesbar: H.264-Video und AAC-Ton");
        check (pr.width == 1920 && pr.height == 1080 && std::abs (pr.fps - 30.0) < 0.01, "1920 x 1080, 30 fps");
        check (std::abs (pr.seconds - seconds) < 0.1, "Länge wie erwartet (2,0 s ± 0,1 s)");
        check (VideoExporter::frameCount (96000, 48000.0, 30) == 60 && VideoExporter::frameCount (96001, 48000.0, 30) == 61,
               "Bildanzahl: 2 s bei 30 fps = 60 Bilder, angefangenes Bild zählt");

        // Abbrechen löscht die halbe Datei
        VideoExporter::Job job;
        job.audio = demo::track (2.0, sr);
        job.sampleRate = sr;
        job.settings = SceneSettings::fromProcessor (vp);
        job.output = out.getSiblingFile ("fh-viewer-cancel.mp4");
        job.width = 640;
        job.height = 360;
        int calls = 0;
        juce::String cancelError;
        const bool cancelled = ! VideoExporter::render (job, cancelError, [&] (float) { return ++calls < 5; });
        check (cancelled && ! job.output.existsAsFile(), "Abbrechen: keine halbe Datei");

        // andere Samplerate (96 kHz) wird für AAC umgerechnet, Länge bleibt
        job.audio = demo::track (1.0, 96000.0);
        job.sampleRate = 96000.0;
        job.output = out.getSiblingFile ("fh-viewer-96k.mp4");
        juce::String err96;
        const bool ok96 = VideoExporter::render (job, err96);
        const auto p96 = Mp4Writer::probe (job.output);
        check (ok96 && p96.ok && std::abs (p96.seconds - 1.0) < 0.1, "96 kHz: auf 48 kHz umgerechnet, Länge 1,0 s");
        job.output.deleteFile();
    }

    plugin->releaseResources();
    plugin = nullptr;
    std::printf ("\n%s\n", failures == 0 ? "ALLE PRUEFUNGEN BESTANDEN" : "PRUEFUNG(EN) FEHLGESCHLAGEN");
    return failures == 0 ? 0 : 1;
}
