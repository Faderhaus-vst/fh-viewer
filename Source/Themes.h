#pragma once

// FH Viewer: mitgelieferte Hintergründe für Musikvideos. Alle im Code gezeichnet (juce::Graphics, fester Zufallswert),
// keine fremden Bilder. Gezeichnet wird in 1920 x 1080 Einheiten und auf die gewünschte Größe skaliert - dieselbe
// Funktion liefert das Bild fürs Video und die Vorschaukachel.
//
// Index wie der Parameter "bg_theme": 0 = eigenes Bild (kein Theme), 1.. = Themes in dieser Reihenfolge.

#include <juce_graphics/juce_graphics.h>

namespace themes
{
    enum Theme { own, synthwave, lofiRoom, neonCity, space, abstract, forest, beach, vaporwave, numThemes };

    /** Schlüssel der Namen (Wörterbuch), Reihenfolge wie Theme. */
    juce::StringArray keys();

    /** Bild eines Themes (1..numThemes-1), deckend. Für "own" ein leeres Bild. */
    juce::Image render (int theme, int width = 1920, int height = 1080);
}
