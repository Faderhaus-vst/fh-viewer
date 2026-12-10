#pragma once

// FH Viewer: Merkmale des Audios für die Kreativ-Szene, je Bild einmal berechnet.
//
//   update (fenster, dt)   fenster = die letzten fftSize Samples (Mono), dt = Zeit seit dem letzten Bild.
//                          Live (30 Hz, Editor) und beim Video (30/60 fps, offline) dieselbe Rechnung - das Video sieht
//                          aus wie die Vorschau.
//
// Bänder (Energie 0..1, schnell hoch, ~250 ms runter): Bass 20-150 Hz, Mitten 150-2000 Hz, Höhen 2-16 kHz.
//
// Einsätze (Impacts) kommen nur vom Schlagzeug. Dazu wird der perkussive Anteil vom Rest getrennt:
//   - Zuwachs je Frequenz-Bin gegenüber dem Maximum der letzten zwei Bilder und der Nachbar-Bins. Gehaltene Töne,
//     Vibrato und langsames Anschwellen (Flächen, Gesang) ergeben so keinen Zuwachs.
//   - Ein Schlag füllt sein Band lückenlos (Rauschen, auch zwischen den Obertönen von Gesang), ein neuer Ton hebt
//     nur seine Obertöne (Kamm). Maß: Median / Mittel des Zuwachses über das Band, und der Zuwachs muss deutlich
//     über dem Grund zwischen den Tönen liegen (Median des vorigen Spektrums).
//   - Snare = breiter Zuwachs in Mitten und Höhen zugleich, Hi-Hat/Becken = nur in den Höhen (-> Funken).
//   - Kick = Tiefton-Hüllkurve (30-150 Hz) springt in wenigen Millisekunden über das Lauteste der letzten 90 ms
//     (auch über einem stehenden Basston). Ein Basston setzt auch so ein, klingt aber nicht ab: im Video wird
//     vorausgeschaut (setFuture) und nur gezählt, was in den nächsten 160 ms wieder zur Hälfte zurückfällt oder einen
//     Anschlag-Klick hat. Live geht das nicht; dort zählt ohne Anschlag nur ein Sprung auf das Doppelte, und ein
//     Einsatz, der sich als gehaltener Ton herausstellt, sperrt weitere klicklose Einsätze für 2,5 s.
//   - Setzt mit dem Tiefton ein Ton ein (Zuwachs in den Mitten als Kamm statt als Fläche), ist es ein Basston oder
//     Gesang und kein Kick. Dafür wird ein Kick ohne Anschlag ein Bild später gezeigt (33 ms bei 30 Bildern).
//   - Schwellen passen sich an (gleitender Mittelwert der Bandleistung), dazu ein Mindestabstand je Art.

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>

struct Features
{
    static constexpr int numBins = 64;

    float level = 0.0f;                 // RMS 0..1 (linear, mit Empfindlichkeit)
    float low = 0.0f, mid = 0.0f, high = 0.0f, energy = 0.0f;   // 0..1
    float kick = 0.0f, sparkle = 0.0f;  // Hüllkurven der Einsätze 0..1 (springen auf 1, fallen ab)
    bool kickHit = false, sparkleHit = false;   // in diesem Bild ausgelöst: Impact (Kick oder Snare) / Hi-Hat, Becken
    bool drumKick = false, drumSnare = false;   // welcher Schlag den Impact ausgelöst hat
    float attack = 0.0f;                // Anschlag in diesem Bild, Stärke 0..1 (sonst 0): ungeglättet und ohne Wartebild,
                                        // für Bilder, die sofort reagieren sollen (Partikel, Landschaft)
    std::array<float, numBins> spectrum {};     // 30 Hz .. 16 kHz logarithmisch, 0..1
    double time = 0.0;                  // Sekunden seit Beginn
};

class FeatureAnalyzer
{
public:
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder;   // 2048

    void prepare (double sampleRate);
    void reset();

    /** sensitivityDb: Verstärkung vor der Analyse (leise Mischungen). */
    void setSensitivity (float db)   { gain = juce::Decibels::decibelsToGain (db); }

    /** window: fftSize Samples Mono (älteste zuerst). newSamples = wie viele davon seit dem letzten Aufruf neu sind
        (am Ende des Fensters; < 0 = aus dt). */
    const Features& update (const float* window, float dtSeconds, int newSamples = -1);

    /** Nur offline (Video): die Samples direkt nach dem Fenster des nächsten update (Mono, ~150 ms). Damit wird
        geprüft, ob ein Tiefton-Einsatz abklingt (Kick) oder stehen bleibt (Bass). Gilt für einen Aufruf. */
    void setFuture (const float* mono, int numSamples);
    static constexpr double futureSeconds = 0.16;

    const Features& current() const  { return features; }

    /** Zwischenwerte der Schlagzeug-Erkennung aus dem letzten update (für Tests und Abstimmung). */
    struct Trace
    {
        bool lowJump = false, click = false, midPerc = false, highPerc = false, tonal = false, held = false, needsDecay = false;
        float lowPeak = 0.0f, lowBefore = 0.0f, midFlatness = 0.0f, highFlatness = 0.0f, midOverFloor = 0.0f, highOverFloor = 0.0f;
    };
    const Trace& trace() const       { return lastTrace; }

    /** Mono-Fenster der Länge fftSize, das bei endSample endet (davor Stille), aus Stereo. */
    static void windowFrom (const float* left, const float* right, int64_t numSamples, int64_t endSample, float* out);

private:
    double sampleRate = 48000.0;
    float gain = 1.0f;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> hann { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, 2 * fftSize> work {};
    std::array<int, Features::numBins + 1> binEdges {};
    float sinceKick = 1.0f, sinceSnare = 1.0f, sinceSparkle = 1.0f, sinceMidHit = 1.0f, sinceHighHit = 1.0f;

    // Schlagzeug-Trennung
    static constexpr int specBins = fftSize / 2;
    std::array<float, specBins> power {}, prev1 {}, prev2 {}, rise {};
    float avgMidPower = 0.0f, avgHighPower = 0.0f, avgAllPower = 0.0f;
    struct BandRise { float sum = 0.0f, total = 0.0f, flatness = 0.0f, overFloor = 0.0f; };
    BandRise bandRise (double fromHz, double toHz, float averagePower);
    std::vector<float> scratch;

    // Tiefton-Hüllkurve in 4-ms-Blöcken
    struct LowFilter
    {
        float lp1 = 0.0f, lp2 = 0.0f, lp3 = 0.0f, lp4 = 0.0f, hp = 0.0f, hpIn = 0.0f;
        float process (float x, float lpCoeff, float hpCoeff)
        {
            // vier Pole: Gesang und Mitten ab ~200 Hz bleiben draußen
            lp1 += lpCoeff * (x - lp1);
            lp2 += lpCoeff * (lp1 - lp2);
            lp3 += lpCoeff * (lp2 - lp3);
            lp4 += lpCoeff * (lp3 - lp4);
            hp = hpCoeff * (hp + lp4 - hpIn);
            hpIn = lp4;
            return hp;
        }
    };
    LowFilter lowFilter;
    float lpCoeff = 0.02f, hpCoeff = 0.996f;
    int blockSize = 192, blockFill = 0;
    float blockSum = 0.0f;
    static constexpr int numBlocks = 40;
    std::array<float, numBlocks> blocks {};   // RMS der letzten Blöcke, neuester zuletzt
    float pendingPeak = 0.0f, pendingBefore = 0.0f, pendingAge = -1.0f, bassPenalty = 0.0f, sinceWeakLow = 1.0f, weakPeak = 0.0f, weakBefore = 0.0f;
    Trace lastTrace;
    float sinceTonal = 1.0f;
    int heldKick = 0;   // klickloser Tiefton-Einsatz aus dem letzten Bild: 0 keiner, 1 gilt als Kick, wenn kein Ton einsetzt
    std::vector<float> future;

    // Anschlag: Hüllkurve der Höhen (> ~2 kHz) in 2-ms-Blöcken gegen das Mittel der 48 ms davor
    static constexpr int numFastBlocks = 24;
    std::array<float, numFastBlocks> fastBlocks {};
    float fastLp = 0.0f, fastCoeff = 0.23f, fastSum = 0.0f, sinceAttack = 1.0f;
    int fastSize = 96, fastFill = 0;
    /** true = die Tiefton-Hüllkurve springt in diesem Block (peak = Höhe, before = Pegel davor). */
    bool pushLowBlock (float rms, float& peak, float& before);
    Features features;
};
