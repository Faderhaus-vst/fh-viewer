#pragma once

// FH Viewer: Brücke zur FH Visuals Engine (Szenen des Plugins FH Visuals als Bild im Video).
//
// Die Engine rendert in ihrem eigenen GL-Kontext (GL >= 3.3) und gibt das fertige Bild als BGRA zurück; der Viewer
// legt es als Fläche unter Wellenform, Formen und Text. step() macht den Engine-Kontext nur für die eigene Arbeit
// aktuell und stellt danach den vorigen wieder her. Alles auf dem Render-Thread (Vorschau bzw. Video).
//
// Gleiche Folge von reset/pushAudio/step = gleiche Bilder (Vorschau wie Video). Ohne die Engine im Build
// (VIEWER_WITH_FHVIS nicht gesetzt) liefert available() false und step() nichts.

#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

class VisualsBridge
{
public:
    struct Look
    {
        int scene = 0;
        float intensity = 0.7f, speed = 0.5f;   // 0..1 wie die Regler des Viewers
        juce::String text;                      // für Szenen, die Text formen
    };

    VisualsBridge();
    ~VisualsBridge();

    static bool available();
    static int numScenes();

    /** Simulationen, Analyse und Uhr auf Anfang (wirkt beim nächsten step). */
    void reset (juce::uint32 seed);
    /** Audio seit dem letzten Bild. */
    void pushAudio (const float* left, const float* right, int numSamples, double sampleRate);
    /** Ein Bild weiter. false: Engine nicht verfügbar (Text in error()). */
    bool step (const Look&, float dt, int width, int height);

    const std::vector<uint8_t>& pixels() const   { return bgra; }   // BGRA, oben = Zeile 0
    int width() const    { return w; }
    int height() const   { return h; }
    const juce::String& error() const   { return lastError; }

    /** GL-Objekte freigeben (auf dem Render-Thread). */
    void release();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    std::vector<uint8_t> bgra;
    int w = 0, h = 0;
    juce::String lastError;
    juce::uint32 seed = 1;
    bool resetPending = true, failed = false;
};
