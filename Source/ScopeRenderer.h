#pragma once

// FH Viewer: zeichnet das Bild eines FH Oscilloscope nach (FH Scope Link): Strahl als Gauß-Linie in einen
// Float-Puffer, der mit der Nachleuchtzeit abklingt (zweiter Kanal: frische Spur), Anzeige mit Schein und Raster.
// Gleiche Rechnung wie im Oszilloskop (sampleEnergy / segmentLight aus dem Header) - das Bild stimmt überein und
// ist im Export in jedem Bild deterministisch. GL-Kontext muss aktuell sein.

#include <juce_graphics/juce_graphics.h>
#include "FhScopeLink.h"
#include <memory>

class ScopeRenderer
{
public:
    ScopeRenderer();
    ~ScopeRenderer();

    bool init (juce::String& error);
    void release();
    /** Leuchtschirm löschen. */
    void reset();

    /** Ein Bild weiter: abklingen lassen und die neuen Strahl-Samples einzeichnen. height = Höhe des Puffers in
        Pixeln (Breite = 5/4 davon). Bindet danach wieder den vorherigen Framebuffer. */
    void advance (const fh::scopelink::BeamSample* samples, int numSamples, const fh::scopelink::DisplayParams&,
                  float dtSeconds, int height);

    /** Leuchtschirm in den aktuellen Framebuffer: Rechteck in Clip-Koordinaten (-1..1), additiv. */
    void draw (float x0, float y0, float x1, float y1, const fh::scopelink::DisplayParams&, float alpha);

    /** Seitenverhältnis des Bildes (Breite / Höhe). */
    static constexpr float aspect = 1.25f;

private:
    struct Gl;
    std::unique_ptr<Gl> gl;
    // die letzten 8 Strahlpunkte: Segment hist[3] -> hist[4], Zwischenpunkte bandbegrenzt (Lanczos 4)
    static constexpr int historySize = 8, interpSteps = 4;
    fh::scopelink::BeamSample hist[historySize] {};
    int histCount = 0;
};
