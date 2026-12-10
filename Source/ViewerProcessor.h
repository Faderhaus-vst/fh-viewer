#pragma once

// FH Viewer: Processor. Das Audio läuft unverändert durch (Latenz 0); der Audio-Thread legt nur eine Kopie in den
// AudioTap (ohne Sperren, verwirft bei vollem Ring). Alles andere (Analyse, Bilder, Video) passiert außerhalb.
//
// Zustand außer den Parametern (params.state, Eigenschaften): Ansicht, gewählte Ebene, Titel/Künstler, Textfarbe,
// Hintergrundbild, eigene Farben, letzter Exportordner.

#include "PbPlugin.h"
#include "AudioTap.h"
#include "Loudness.h"
#include "VideoExporter.h"
#include "ScopeTap.h"

namespace viewer
{
    /** Akzent (Laser-Violett), passend zu palette.json: dunkel / hell (Flächen) / hell (Text). */
    inline juce::Colour accentDark()      { return juce::Colour (0xffe45bff); }
    inline juce::Colour accentLight()     { return juce::Colour (0xffa02dbf); }
    inline juce::Colour accentTextLight() { return juce::Colour (0xff9a2ab8); }

    namespace prop
    {
        inline const juce::Identifier uiMode { "uiMode" }, layer { "layer" }, title { "title" }, artist { "artist" },
                                      textColour { "textColour" }, bgImage { "bgImage" }, custom0 { "custom0" },
                                      custom1 { "custom1" }, custom2 { "custom2" }, exportDir { "exportDir" },
                                      bigCanvas { "bigCanvas" }, scopeName { "scopeName" };
    }

    /** Auswahl-Indizes der Parameter. */
    enum Visual { visParticles, visBars, visRing, visTunnel, visTerrain, visCloud, visScope, visScene, numVisuals };
    enum WaveStyle { waveScrolling, waveTrack };
    enum Position { posBottom, posCentre, posTop };
    enum TextPosition { textBottomLeft, textCentre, textTopLeft, textBottomCentre };
    enum Shape { shapeRing, shapeHex, shapeTriangle, shapeSquare };
}

class ViewerProcessor : public pb::Processor
{
public:
    ViewerProcessor();

    static pb::Layout createLayout();

    juce::StringArray getEditorParameters() const override { return {}; }   // eigener Editor (createEditor)
    juce::Colour getPluginColour() const override          { return viewer::accentDark(); }
    juce::AudioProcessorEditor* createEditor() override;
    std::vector<pb::Preset> getFactoryPresets() const override;
    bool showsLatency() const override                     { return true; }

    void prepareDsp (double sampleRate, int maxBlockSize, int numChannels) override;
    void processDsp (juce::AudioBuffer<float>&) override;

    AudioTap tap;
    ScopeTap scope;           // FH Oscilloscope im selben Projekt (FH Scope Link)
    VideoExporter exporter;   // gehört dem Processor: rendert weiter, wenn das Fenster zugeht

    // Zustand (Message-Thread)
    juce::var getProperty (const juce::Identifier& id, const juce::var& fallback = {}) const
    {
        return params.state.getProperty (id, fallback);
    }
    void setProperty (const juce::Identifier& id, const juce::var& v) { params.state.setProperty (id, v, nullptr); }

    loudness::CustomColours customColours() const;
    void setCustomColour (int index, juce::Colour);
    loudness::Gradient gradient() const;   // aktuelles Schema
};
