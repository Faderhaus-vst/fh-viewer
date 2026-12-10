#pragma once

// FH Viewer: Vorschau der Kreativ-Szene auf einem eigenen Thread (eigener GL-Kontext ohne Bildschirm).
// Der Editor schickt je Takt einen Auftrag (Einstellungen, Merkmale, Wellenform, Größe) und holt das zuletzt fertige
// Bild ab. Kein Warten im Message-Thread (außer renderBlocking für Editor-Bilder ohne Message-Loop).

#include "SceneRenderer.h"
#include "GlOffscreen.h"
#include <juce_core/juce_core.h>
#include <mutex>

class PreviewRenderer : private juce::Thread
{
public:
    struct Job
    {
        SceneSettings settings;
        Features features;
        WaveStrip wave;
        juce::Image background;
        juce::int64 backgroundId = -1;
        std::vector<fh::scopelink::BeamSample> beam;      // Oszilloskop: Strahl seit dem letzten Bild
        fh::scopelink::DisplayParams scopeParams;
        std::vector<float> audioL, audioR;                // FH Visuals: Audio seit dem letzten Bild
        double audioRate = 48000.0;
        int width = 0, height = 0;
        float dt = 1.0f / 30.0f;
        bool render = true;   // false: nur Simulation (Vorlauf)
    };

    PreviewRenderer();
    ~PreviewRenderer() override;

    /** Neuer Auftrag (ersetzt einen noch nicht begonnenen). */
    void submit (Job);

    /** Neues Bild seit dem letzten Abruf? Dann in out. */
    bool fetch (juce::Image& out);

    /** Mehrere Aufträge nacheinander und auf das Bild warten (Editor-Bild, Tests). */
    bool renderBlocking (std::vector<Job> jobs, juce::Image& out, int timeoutMs = 10000);

    /** Fehler beim Anlegen des GL-Kontexts (leer = alles gut / noch nicht bereit). */
    juce::String getError() const;
    bool isReady() const   { return ready.load(); }

private:
    void run() override;
    void process (Job&);

    mutable std::mutex lock;
    std::vector<Job> pending;
    juce::Image latest;
    bool fresh = false;
    juce::String error;
    std::atomic<bool> ready { false };
    juce::WaitableEvent wake, done;
    std::atomic<int> blockingBatches { 0 };

    GlOffscreen context;
    SceneRenderer renderer;
    juce::String textKey;
    juce::Image textImage, frame;
};
