#pragma once

// FH Viewer: Schriften für Titel und Künstler.
//
//   eingebettet (SIL OFL 1.1, Lizenztexte in design/fonts und Resources/fonts): Source Sans 3, Manrope, Montserrat,
//   Bebas Neue, Playfair Display, Space Grotesk, Oswald (aus github.com/google/fonts, Ordner ofl/)
//   eingebettet (Apache 2.0, Lizenztext in Resources/fonts): Permanent Marker (Ordner apache/)
//   von Windows (auf jedem Windows 10/11 installiert, werden nicht mitgeliefert): Bahnschrift, Georgia, Impact,
//   Segoe Print, Ink Free, Consolas
//
// Weitere OFL-Schriften: TTF nach Resources/fonts legen, in CMakeLists.txt (PbViewerFonts) und in der Tabelle in
// Fonts.cpp eintragen - immer hinten anhängen, der Index steht in gespeicherten Projekten.

#include <juce_graphics/juce_graphics.h>

namespace fonts
{
    /** Namen in der Reihenfolge des Parameters "font". */
    juce::StringArray names();

    /** px = Schriftgröße in Pixeln (Versalhöhe etwa 0,7 px), trackingPercent = Laufweite in % der Schriftgröße. */
    juce::Font make (int index, bool bold, float px, float trackingPercent);
}
