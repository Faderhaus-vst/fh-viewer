#pragma once

// FH Viewer: rendert die Kreativ-Szene mit OpenGL in den gerade gebundenen Framebuffer (GlOffscreen).
//
//   advance (settings, features, dt)   Simulation ein Bild weiter (Partikel, Landschaft, Formen) - deterministisch:
//                                      gleicher Startwert + gleiche Merkmale = gleiches Bild (Video wie Vorschau).
//   render (settings, features, wave, w, h)
//
// Alles auf dem Thread, auf dem der GL-Kontext aktuell ist.

#include "Scene.h"
#include "Features.h"
#include "ScopeRenderer.h"
#include "VisualsBridge.h"
#include <deque>
#include <memory>

class SceneRenderer
{
public:
    SceneRenderer();
    ~SceneRenderer();

    /** Shader übersetzen (Kontext muss aktuell sein). */
    bool init (juce::String& error);
    void release();

    /** Simulation auf Anfang (Startwert für Zufall). */
    void reset (juce::uint32 seed = 1);

    /** Hintergrundbild (ARGB); id ändert sich, wenn ein anderes Bild kommt. Leeres Bild = keins. */
    void setBackground (const juce::Image&, juce::int64 id);
    /** Text-Ebene (ARGB, Ausgabegröße); key leer = keine. */
    void setText (const juce::Image&, const juce::String& key);

    /** Strahl-Samples des Oszilloskops für das nächste Bild (FH Scope Link) und dessen Anzeigeparameter. */
    void setScope (const fh::scopelink::BeamSample*, int numSamples, const fh::scopelink::DisplayParams&);

    /** Audio seit dem letzten Bild für das Bild "FH Visuals" (die Engine analysiert selbst). */
    void setVisualsAudio (const float* left, const float* right, int numSamples, double sampleRate);
    /** Ausgabegröße vorab (für Bilder, die schon in advance() gerechnet werden: Vorlauf ohne render()). */
    void setSizeHint (int width, int height);

    void advance (const SceneSettings&, const Features&, float dt);
    void render (const SceneSettings&, const Features&, const WaveStrip&, int width, int height);

private:
    struct Gl;
    std::unique_ptr<Gl> gl;

    struct Particle { float x, y, z, vx, vy, vz, age, life, size, t; };
    /** Korn auf der Membran: x/z auf der Platte (-1..1), y = Höhe. */
    struct Grain { float x, z, y, vx, vy, vz, tone; bool resting; };
    struct KickShape { float age, life, rot, strength; int sides; };
    struct Sparkle { float x, y, age, life, size, rot, t; };

    juce::Random rng { 1 };
    double time = 0.0, travel = 0.0;
    float camAngle = 0.0f, terrainScroll = 0.0f, ringRotation = 0.0f, bgDrift = 0.0f;
    float emitCarry = 0.0f;
    std::vector<Particle> particles;
    std::vector<Grain> grains;
    float modeN = 1.0f, modeM = 2.0f, plateGlow = 0.0f;   // Chladni-Muster der Platte (Knotenlinien)
    std::array<float, Features::numBins> terrainSpec {};   // zeitlich geglättetes Spektrum für die Landschaft
    std::vector<KickShape> kicks;
    std::vector<Sparkle> sparkles;
    std::deque<std::array<float, Features::numBins>> terrainRows;
    // Schlag in der Landschaft: Hüllkurve (klingt ab), der höchste Wert seit der letzten abgelegten Reihe, die
    // Zacken je Frequenz (bei jedem Schlag neu gewürfelt) und die vordere Kante samt Stoß
    float terrainHit = 0.0f, terrainHitPeak = 0.0f;
    std::array<float, Features::numBins> terrainJag {}, terrainFront {};
    std::array<float, 96> barPeaks {};

    juce::Image background, textImage;
    juce::int64 backgroundId = -1, uploadedBackgroundId = -2;
    juce::String textKey, uploadedTextKey = "-";

    void drawBackground (const SceneSettings&, const Features&, int w, int h);
    void drawGrains (const SceneSettings&, const Features&, int w, int h);
    void drawCloud (const SceneSettings&, const Features&, int w, int h);
    float plateField (float x, float z) const;
    void advanceGrains (const SceneSettings&, const Features&, float dt);
    void drawBars (const SceneSettings&, const Features&, int w, int h);
    void drawRing (const SceneSettings&, const Features&, int w, int h);
    void drawTunnel (const SceneSettings&, const Features&, int w, int h);
    void drawTerrain (const SceneSettings&, const Features&, int w, int h);
    void drawShapes (const SceneSettings&, const Features&, int w, int h);
    void drawVignette (int w, int h);
    void drawWave (const SceneSettings&, const WaveStrip&, int w, int h);
    void drawText (int w, int h);
    void drawScope (const SceneSettings&, int w, int h);

    ScopeRenderer scope;
    bool scopeOk = false;
    std::vector<fh::scopelink::BeamSample> scopeFrame;
    fh::scopelink::DisplayParams scopeParams;
    int lastHeight = 540;

    // FH Visuals Engine: ein Engine-Bild je advance(); gerechnet wird es in render() (Größe bekannt) oder, wenn
    // kein render() dazwischen kam, im nächsten advance() mit der Größe aus setSizeHint().
    VisualsBridge visuals;
    std::vector<float> visL, visR;
    double visRate = 48000.0;
    float visDt = 1.0f / 30.0f;
    int hintW = 960, hintH = 540;
    bool visPending = false, visHasFrame = false, visUploaded = false;
    void stepVisuals (const SceneSettings&, int w, int h);
};
