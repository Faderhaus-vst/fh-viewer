#pragma once

// FH Viewer: Abgriff des Audiosignals ohne Sperren.
//
//   Audio-Thread   push (L, R, n)        schreibt in einen SPSC-Ring (juce::AbstractFifo). Ist der Ring voll (Editor zu),
//                                        werden Samples verworfen - der Audio-Thread wartet nie.
//                  capture (...)         schreibt bei laufender Aufnahme in einen vorher angelegten Puffer.
//   Message-Thread pull (...)            liest, was seit dem letzten Mal kam (Anzeige, Analyse).
//                  startCapture / arm / stopCapture / captured()
//
// Der Aufnahmepuffer wird beim ersten Start auf dem Message-Thread angelegt und danach nie freigegeben, solange der
// Processor lebt (der Audio-Thread kann ihn sonst noch beschreiben). Ein neuer Samplerate (prepare) legt ihn neu an -
// prepare läuft nie gleichzeitig mit dem Audio-Thread.

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

class AudioTap
{
public:
    static constexpr int ringFrames = 1 << 17;          // ~2,7 s bei 48 kHz
    static constexpr double maxCaptureSeconds = 300.0;  // 5 min Aufnahme

    enum class CaptureState { idle, armed, recording };

    void prepare (double sampleRate);
    double getSampleRate() const noexcept               { return sampleRate.load(); }

    //--- Audio-Thread ------------------------------------------------------------------
    /** Ein Block (R darf nullptr sein = Mono). transportPlaying: Host spielt (für "Aufnahme folgt dem Transport"). */
    void push (const float* left, const float* right, int numSamples, bool transportPlaying) noexcept;

    //--- Leser (Message-Thread) -------------------------------------------------------------
    /** Holt bis zu maxFrames Samples; Rückgabe = Anzahl. */
    int pull (float* left, float* right, int maxFrames) noexcept;
    int available() const noexcept                      { return fifo.getNumReady(); }
    /** Altes verwerfen (Editor öffnet). */
    void discardPending() noexcept;
    /** Wie viele Samples seit dem Start verworfen wurden (Ring voll). */
    int64_t droppedFrames() const noexcept              { return dropped.load(); }

    //--- Aufnahme (Message-Thread) -----------------------------------------------------------
    /** Sofort aufnehmen (alte Aufnahme wird ersetzt). false, wenn kein Speicher. */
    bool startCapture();
    /** Bereit: Aufnahme startet, sobald der Host spielt, und endet, wenn er stoppt. */
    bool armCapture();
    void stopCapture() noexcept;
    void clearCapture() noexcept;
    CaptureState captureState() const noexcept          { return (CaptureState) state.load(); }

    /** Bisher aufgenommene Samples (wächst während der Aufnahme). Inhalt bis dahin ist fertig geschrieben. */
    int captured() const noexcept                       { return capturedFrames.load (std::memory_order_acquire); }
    int captureCapacity() const noexcept                { return captureBuffer.getNumSamples(); }
    /** Lesezugriff auf die Aufnahme (Kanal 0/1, Länge captured()). Nur bis captured() lesen. */
    const float* captureData (int channel) const noexcept
    {
        return captureBuffer.getNumSamples() > 0 ? captureBuffer.getReadPointer (juce::jlimit (0, 1, channel)) : nullptr;
    }
    double captureSampleRate() const noexcept           { return captureRate.load(); }

    /** Kopie der Aufnahme (für Export/Analyse; Message-Thread). */
    juce::AudioBuffer<float> copyCapture() const;

    /** Zählt bei jeder neuen Aufnahme hoch (Anzeigen verwerfen dann ihre Zusammenfassung). */
    int captureGeneration() const noexcept              { return generation.load (std::memory_order_acquire); }

    /** Audio (Datei, Editor-Bild) als Aufnahme übernehmen (Message-Thread, stoppt eine laufende Aufnahme).
        Länger als der Puffer: wird gekürzt. Rückgabe = übernommene Samples. */
    int loadIntoCapture (const juce::AudioBuffer<float>&, double sourceSampleRate);

private:
    bool ensureCaptureBuffer();

    std::atomic<double> sampleRate { 48000.0 }, captureRate { 48000.0 };
    juce::AbstractFifo fifo { ringFrames };
    juce::AudioBuffer<float> ring { 2, ringFrames };
    std::atomic<int64_t> dropped { 0 };

    juce::AudioBuffer<float> captureBuffer;
    std::atomic<int> state { (int) CaptureState::idle };
    std::atomic<int> capturedFrames { 0 }, generation { 0 };
    std::atomic<bool> followTransport { false };   // Aufnahme endet mit dem Transport (armCapture)
};
