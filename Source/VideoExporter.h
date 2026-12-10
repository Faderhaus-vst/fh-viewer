#pragma once

// FH Viewer: Video offline rendern (Bild für Bild, nicht in Echtzeit) und als MP4 (H.264 + AAC) schreiben.
//
// Quelle ist ein Stück Audio (Aufnahme, Auswahl daraus oder geladene Datei). Je Bild k (Zeit k / fps):
//   Merkmale aus dem Fenster bis zur Bildmitte -> Simulation ein Bild weiter -> Szene rendern (OpenGL, eigener
//   Kontext auf dem Export-Thread) -> Pixel lesen -> H.264; dazu das Audio dieses Bildes -> AAC.
// Samplerates außer 44,1/48 kHz werden vorher auf 48 kHz umgerechnet (AAC kann nur diese).

#include "Scene.h"
#include "Features.h"
#include "ScopeTap.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <functional>
#include <mutex>

class VideoExporter : private juce::Thread
{
public:
    struct Job
    {
        juce::AudioBuffer<float> audio;     // Stereo (Mono wird verdoppelt)
        double sampleRate = 48000.0;
        SceneSettings settings;
        juce::Image background;             // leer = keins
        float sensitivityDb = 0.0f;
        juce::File output;
        int width = 1920, height = 1080, fps = 30;
        juce::uint32 seed = 1;
        /** Oszilloskop: aufgenommener Strahl, Index = Index im Audio (bei job.sampleRate). Leer: das Stereosignal
            wird als X/Y gezeichnet (X = links, Y = rechts). */
        std::vector<ScopeTap::Packed> beam;
        fh::scopelink::DisplayParams scopeParams;
    };

    enum class State { idle, running, done, failed, cancelled };

    VideoExporter();
    ~VideoExporter() override;

    /** Im Hintergrund starten (false, wenn schon einer läuft). onFinished kommt auf dem Message-Thread. */
    bool start (Job);
    void cancel();
    bool isRunning() const                 { return isThreadRunning(); }
    float getProgress() const              { return progress.load(); }
    State getState() const                 { return state.load(); }
    juce::String getMessage() const;
    juce::File getOutput() const           { return output; }
    std::function<void()> onFinished;

    /** Dasselbe synchron auf dem aufrufenden Thread (Tests). progress (0..1) gibt false zurück = abbrechen.
        Rückgabe true = fertige Datei. */
    static bool render (const Job&, juce::String& error, const std::function<bool (float)>& progress = {});

    /** Anzahl Bilder für eine Länge (aufgerundet). */
    static int frameCount (int numSamples, double sampleRate, int fps);

private:
    void run() override;

    Job job;
    juce::File output;
    std::atomic<float> progress { 0.0f };
    std::atomic<State> state { State::idle };
    std::atomic<bool> cancelRequested { false };
    mutable std::mutex messageLock;
    juce::String message;

    JUCE_DECLARE_WEAK_REFERENCEABLE (VideoExporter)
};
