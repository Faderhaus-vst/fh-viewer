#pragma once

// FH Viewer: OpenGL-Kontext ohne Bildschirm (Windows/WGL) mit Framebuffer (4x Multisampling) und Rücklesen ins RAM.
//
// Vorschau und Video rendern beide hier hinein, jeweils auf einem eigenen Thread: create() und alle weiteren Aufrufe
// auf demselben Thread. Das Fenster ist unsichtbar und klein; gezeichnet wird nur in den Framebuffer. GL-Funktionen
// kommen aus juce_opengl (juce::gl, nach dem ersten create() geladen).

#include <juce_graphics/juce_graphics.h>
#include <memory>

class GlOffscreen
{
public:
    GlOffscreen();
    ~GlOffscreen();

    /** Kontext anlegen und aktuell machen. false: kein OpenGL 3 (Fehlertext in error()). */
    bool create();
    void destroy();
    bool isValid() const;
    const juce::String& error() const   { return lastError; }
    juce::String renderer() const;     // GPU/Treiber (für Meldungen)

    /** Framebuffer der Größe anlegen (nur bei Änderung) und binden; Viewport = ganze Fläche. */
    bool begin (int width, int height);

    /** Bild auflösen und lesen: BGRA, Zeilen von oben nach unten, stride = width * 4. */
    bool read (std::vector<uint8_t>& bgraTopDown);

    /** Bild auflösen und als juce::Image (ARGB, deckend). */
    bool read (juce::Image& out);

    int width() const   { return w; }
    int height() const  { return h; }

    /** Fenster-Nachrichten des Threads abholen (unsichtbares Fenster; hält Systemnachrichten nicht auf). */
    static void pumpMessages();

private:
    struct Native;
    std::unique_ptr<Native> native;
    juce::String lastError;
    int w = 0, h = 0, samples = 4;
    unsigned int fbo = 0, colourRb = 0, depthRb = 0, resolveFbo = 0, resolveRb = 0;
    std::vector<uint8_t> scratch;
    void deleteBuffers();
    bool hasContext() const;
    bool makeCurrent() const;
};
