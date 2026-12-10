#pragma once

// FH Viewer: Beschreibung der Kreativ-Szene (was gezeigt wird) - unabhängig davon, ob für die Vorschau oder das Video
// gerendert wird. Alle Größen relativ zur Bildhöhe, damit Vorschau (klein) und Video (1080p) gleich aussehen.
//
// Ebenen von hinten nach vorn: Hintergrund (Bild oder Verlauf) -> Bild (Partikel, Spektrum-Balken, -Ring, Tunnel,
// Landschaft) -> Formen (Kick-Formen aus dem Bassband, Funken aus den Höhen) -> Vignette -> Wellenform -> Text.

#include <juce_graphics/juce_graphics.h>
#include "Loudness.h"
#include "Waveform.h"

class ViewerProcessor;

struct SceneSettings
{
    int visual = 1;
    int visScene = 1;                       // Szene der FH Visuals Engine (Bild "FH Visuals")
    bool layerBg = true, layerVisual = true, layerWave = true, layerShapes = true, layerText = true;
    float intensity = 0.7f, speed = 0.5f, density = 0.6f;
    float jump = 0.6f, gravity = 0.5f;      // Partikel auf der Membran: Sprungkraft, Schwerkraft
    float sharp = 0.7f;                     // Landschaft: Härte (weniger Glättung, Zacken bei Schlägen)
    float bgDim = 0.45f, bgMotion = 0.3f;
    int waveStyle = 0, wavePos = 0;
    float waveSize = 0.3f;
    int shape = 0;
    float kickAmount = 0.7f, sparkleAmount = 0.6f;
    int textPos = 0;
    float textSize = 72.0f;                 // px bei 1080p
    juce::String title, artist;
    int font = 0;                           // Index in fonts::list()
    bool fontBold = true;
    float tracking = 0.0f;                  // Laufweite in % der Schriftgröße
    int textFx = 1;                         // 0 ohne, 1 Schatten, 2 Leuchten
    juce::Colour textColour { 0xffffffff };
    loudness::Gradient gradient;
    float floorDb = -42.0f;

    /** Aus Parametern und Zustand des Processors (Message-Thread). */
    static SceneSettings fromProcessor (const ViewerProcessor&);
};

/** Wellenform-Ebene: Spalten (laufend: die letzten Sekunden, Jetzt rechts; ganzer Track: alles) und die Abspielposition
    (0..1, nur ganzer Track, < 0 = keine). */
struct WaveStrip
{
    std::vector<WaveColumn> columns;
    float progress = -1.0f;
};

namespace scene
{
    /** Fläche der Wellenform-Ebene: wächst und schrumpft um ihren Mittelpunkt (Position oben / Mitte / unten bleibt
        stehen), Breite und Höhe im selben Verhältnis. Vorschau, Video und Textplatzierung benutzen dieselbe Rechnung. */
    struct WaveBox { float x0, x1, yc, half; };
    WaveBox waveBox (const SceneSettings&, float width, float height);

    /** Text-Ebene (Titel, Künstler) als Bild in Ausgabegröße, transparent. Leer, wenn es nichts zu zeigen gibt. */
    juce::Image renderText (const SceneSettings&, int width, int height);

    /** Schlüssel, der sich ändert, wenn sich das Text-Bild ändern würde. */
    juce::String textKey (const SceneSettings&, int width, int height);

    /** Bild auf höchstens maxSide verkleinern, als ARGB. */
    juce::Image prepareImage (const juce::Image&, int maxSide = 2560);
}
