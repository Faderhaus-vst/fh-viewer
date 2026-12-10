#pragma once

// FH Viewer: Wellenform-Daten für Anzeige und Video. Eine Spalte = Minimum, Maximum und RMS über einen Abschnitt.
//
//   WaveHistory   laufend (Live-Ansicht): Ring aus Blöcken zu 32 Samples, ~43 s bei 48 kHz.
//   WaveSummary   fester Abschnitt (Aufnahme, Datei): Blöcke zu 256 Samples, wird stückweise ergänzt; beim Zoomen
//                 werden ab 256 Samples je Spalte die Blöcke benutzt, darunter die Samples selbst.
//
// Kanal: 0 = links, 1 = rechts, 2 = Summe (L + R) / 2.

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

struct WaveColumn
{
    float lo = 0.0f, hi = 0.0f, rms = 0.0f;
};

struct WaveBlock
{
    float lo = 0.0f, hi = 0.0f, sumSq = 0.0f;
    int count = 0;

    void add (float x) noexcept
    {
        if (count == 0) { lo = hi = x; }
        else            { lo = juce::jmin (lo, x); hi = juce::jmax (hi, x); }
        sumSq += x * x;
        ++count;
    }
    void merge (const WaveBlock& b) noexcept
    {
        if (b.count == 0) return;
        if (count == 0) { *this = b; return; }
        lo = juce::jmin (lo, b.lo); hi = juce::jmax (hi, b.hi); sumSq += b.sumSq; count += b.count;
    }
    WaveColumn column() const noexcept
    {
        return { lo, hi, count > 0 ? std::sqrt (sumSq / (float) count) : 0.0f };
    }
};

//==============================================================================
class WaveHistory
{
public:
    static constexpr int blockSize = 32;
    static constexpr int capacity = 1 << 16;   // Blöcke

    WaveHistory();
    void reset();
    void add (const float* left, const float* right, int numSamples);

    /** Spalten über die letzten 'samples' Samples (das Jetzt ist rechts). Ohne Daten: Nullspalten. */
    void columns (int samples, int numColumns, int channel, std::vector<WaveColumn>& out) const;

    int64_t blocksWritten() const noexcept   { return written; }

private:
    std::vector<WaveBlock> blocks[3];
    WaveBlock pending[3];
    int64_t written = 0;
};

//==============================================================================
class WaveSummary
{
public:
    static constexpr int blockSize = 256, coarseFactor = 16;   // Min/Max-Pyramide: 256 und 4096 Samples

    void clear();
    /** Ergänzt die Blöcke bis numSamples (Daten davor müssen unverändert sein). */
    void update (const float* left, const float* right, int numSamples);
    int numSamples() const noexcept           { return covered; }

    /** Spalten für [startSample, endSample) (Bruchteile erlaubt), Samples aus left/right. */
    void columns (const float* left, const float* right, double startSample, double endSample, int numColumns,
                  int channel, std::vector<WaveColumn>& out) const;

private:
    std::vector<WaveBlock> blocks[3], coarse[3];
    int covered = 0;   // Samples in vollständigen + letztem Teilblock
};

/** Spalten direkt aus Samples (ohne Zusammenfassung). */
void waveColumnsFromSamples (const float* left, const float* right, int64_t start, int64_t end, int numColumns,
                             int channel, std::vector<WaveColumn>& out);
