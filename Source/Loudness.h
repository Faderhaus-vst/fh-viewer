#pragma once

// FH Viewer: Farbe nach Lautheit. Ein Verlauf von leise nach laut (Vorlagen oder drei eigene Farben); ein Pegel (RMS in
// dB) wird über den Bereich floorDb .. 0 dB auf 0..1 abgebildet und im Verlauf nachgeschlagen.
// Vorlage "Faderhaus" = Farben der Wellenformen im FH Mixer (blau -> türkis -> gelb -> orange -> rot).

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_graphics/juce_graphics.h>
#include <array>
#include <vector>

namespace loudness
{
    enum Scheme { faderhaus, heat, ocean, neon, accent, custom, numSchemes };

    /** Schlüssel der Vorlagen (Wörterbuch), Reihenfolge wie Scheme. */
    juce::StringArray schemeKeys();

    struct Gradient
    {
        std::vector<std::pair<float, juce::Colour>> stops;   // Position 0..1, aufsteigend

        /** Farbe bei t (0 = leise, 1 = laut), linear zwischen den Stopps. */
        juce::Colour at (float t) const;
        juce::Colour quiet() const   { return stops.empty() ? juce::Colours::white : stops.front().second; }
        juce::Colour loud() const    { return stops.empty() ? juce::Colours::white : stops.back().second; }
    };

    /** Eigene Farben: leise, mittel, laut. */
    using CustomColours = std::array<juce::Colour, 3>;
    CustomColours defaultCustom();

    /** Verlauf einer Vorlage. accentColour für "Accent", custom für "Custom". */
    Gradient gradientFor (int scheme, juce::Colour accentColour, const CustomColours& custom);

    /** Pegel in dB (RMS) -> 0..1 über floorDb .. 0 dB, außerhalb begrenzt. */
    float levelToT (float levelDb, float floorDb);

    /** Linearer RMS-Wert -> 0..1 (wie levelToT, mit +3 dB, damit ein Sinus mit Spitze 0 dBFS ganz oben landet). */
    float rmsToT (float rms, float floorDb);

    /** Farbe für einen linearen RMS-Wert. */
    juce::Colour colourForRms (const Gradient&, float rms, float floorDb);

    /** Farbe als "#RRGGBB" und zurück (Zustand). */
    juce::String toHex (juce::Colour);
    juce::Colour fromHex (const juce::String&, juce::Colour fallback);
}
