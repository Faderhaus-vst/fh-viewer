#pragma once

// FH Viewer: Anschluss an FH Oscilloscope über FH Scope Link (kit/FhScopeLink.h, Shared Memory, ohne Sperren).
//
//   Message-Thread   list()            laufende Oszilloskope (Name = Spurname)
//                    follow (slot)     welchem gefolgt wird (-1 = keinem)
//                    prepareCapture()  Speicher für den Strahl der Aufnahme (vor REC/ARM)
//   Audio-Thread     process (...)     neue Strahl-Samples holen; während der Aufnahme zeitgleich zum Audio ablegen
//                                      (Index im Strahl = Index im Audio), damit der Export in jedem Bild stimmt
//
// Abgelegt wird gepackt (x, y als 16 bit, z als 8 bit: 6 Byte je Sample, 5 min bei 48 kHz = 86 MB).

#include <juce_core/juce_core.h>
#include "FhScopeLink.h"
#include <atomic>
#include <vector>

class ScopeTap
{
public:
    struct Packed
    {
        int16_t x, y;
        uint8_t z, pad;
    };

    static Packed pack (const fh::scopelink::BeamSample& s) noexcept
    {
        const auto q = [] (float v) { return (int16_t) juce::jlimit (-32767, 32767, (int) std::lrint (v * 20000.0f)); };
        return { q (s.x), q (s.y), (uint8_t) juce::jlimit (0, 255, (int) std::lrint (s.z * 255.0f)), 0 };
    }
    static fh::scopelink::BeamSample unpack (const Packed& p) noexcept
    {
        return { (float) p.x / 20000.0f, (float) p.y / 20000.0f, (float) p.z / 255.0f };
    }

    //--- Message-Thread ------------------------------------------------------------------
    /** Laufende Oszilloskope. */
    int list (fh::scopelink::SlotInfo* out, int maxCount)   { return reader.open() ? reader.list (out, maxCount) : 0; }
    void follow (int slot) noexcept                          { followed.store (slot); }
    int getFollowed() const noexcept                         { return followed.load(); }
    /** Speicher für die Aufnahme anlegen (einmal; false = kein Speicher). numFrames = Kapazität der Audio-Aufnahme. */
    bool prepareCapture (int numFrames);
    void releaseCapture();   // nur wenn der Audio-Thread nicht läuft (prepare)

    //--- Audio-Thread --------------------------------------------------------------------
    /** Nach AudioTap::push: recording und Position der Audio-Aufnahme (Samples nach diesem Block), Zähler der
        Aufnahme (neue Aufnahme = von vorn). */
    void process (bool recording, int audioCaptured, int generation) noexcept;

    //--- Leser (Message-Thread) ----------------------------------------------------------
    /** Strahl-Samples der Aufnahme mit diesem Zähler (0, wenn keiner aufgenommen wurde). */
    int captured (int generation) const noexcept
    {
        return capturedGeneration.load() == generation ? count.load (std::memory_order_acquire) : 0;
    }
    const Packed* data() const noexcept      { return buffer.data(); }
    /** Anzeigeparameter des Oszilloskops zur Zeit der Aufnahme (zuletzt gelesen). */
    fh::scopelink::DisplayParams capturedParams() const;

private:
    fh::scopelink::Reader reader;
    fh::scopelink::Cursor cursor;                 // nur Audio-Thread
    std::atomic<int> followed { -1 };
    std::vector<Packed> buffer;
    std::atomic<int> count { 0 }, capturedGeneration { -1 };
    std::vector<fh::scopelink::BeamSample> scratch = std::vector<fh::scopelink::BeamSample> (8192);
    int lastSlot = -1;                            // nur Audio-Thread
    mutable juce::SpinLock paramsLock;            // kurz, nur Message-Thread gegen try-Lock im Audio-Thread
    fh::scopelink::DisplayParams lastParams;
};
