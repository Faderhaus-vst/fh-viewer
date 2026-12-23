#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif
#include "VisualsBridge.h"

#if VIEWER_WITH_FHVIS
#ifndef _WIN32
 #include <EGL/egl.h>
#endif
#include "GlContext.h"
#include "Engine.h"

struct VisualsBridge::Impl
{
    fhvis::GlContext context;
    fhvis::Engine engine;
    fhvis::FeatureExtractor extractor;
    fhvis::BeatClock clock;
    double sampleRate = 0.0, time = 0.0;
    int scene = -1;
    juce::String text;
    bool ready = false;
};

namespace
{
    /** Merkt den aktuellen GL-Kontext des Threads und stellt ihn am Ende wieder her. */
    struct RestoreContext
    {
       #ifdef _WIN32
        HDC dc = wglGetCurrentDC();
        HGLRC rc = wglGetCurrentContext();
        ~RestoreContext()   { wglMakeCurrent (dc, rc); }
       #else
        EGLDisplay display = eglGetCurrentDisplay();
        EGLContext context = eglGetCurrentContext();
        EGLSurface draw = eglGetCurrentSurface (EGL_DRAW), readSurface = eglGetCurrentSurface (EGL_READ);
        ~RestoreContext()
        {
            if (context != EGL_NO_CONTEXT)
                eglMakeCurrent (display, draw, readSurface, context);
            else if (eglGetCurrentContext() != EGL_NO_CONTEXT)
                eglMakeCurrent (eglGetCurrentDisplay(), EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        }
       #endif
    };
}

VisualsBridge::VisualsBridge() : impl (std::make_unique<Impl>()) {}
VisualsBridge::~VisualsBridge() = default;

// Die Szenen des Viewers in der Reihenfolge des Parameters "vis_scene", als Ids der Engine. Gesucht wird über die
// Id: die Engine darf ihre Liste umstellen oder um Pakete erweitern, ohne dass sich hier etwas verschiebt.
static const char* const viewerScenes[] { "fractal", "fluid", "lotus" };   // Deep Fold, Ink Storm, Lotus Engine

bool VisualsBridge::available()   { return true; }
int VisualsBridge::numScenes()    { return (int) std::size (viewerScenes); }

void VisualsBridge::reset (juce::uint32 s)
{
    seed = s;
    resetPending = true;   // die Engine selbst erst im nächsten step (braucht den Kontext)
    impl->extractor.reset();
    impl->clock.reset();
    impl->time = 0.0;
}

void VisualsBridge::pushAudio (const float* left, const float* right, int numSamples, double sampleRate)
{
    if (numSamples <= 0 || sampleRate <= 0.0)
        return;
    if (std::abs (sampleRate - impl->sampleRate) > 0.5)
    {
        impl->sampleRate = sampleRate;
        impl->extractor.prepare (sampleRate);
    }
    impl->extractor.push (left, right, numSamples);
}

bool VisualsBridge::step (const Look& look, float dt, int width, int height)
{
    if (failed || width <= 0 || height <= 0)
        return false;
    const RestoreContext restore;

    if (! impl->ready)
    {
        if (! impl->context.create())
        {
            lastError = impl->context.error();
            failed = true;
            return false;
        }
        fhvis::Engine::Options options;
        options.seed = seed;
        if (! impl->engine.init (options, lastError))
        {
            impl->context.destroy();
            failed = true;
            return false;
        }
        impl->ready = true;
    }
    if (! impl->context.makeCurrent())
        return false;

    const int scene = juce::jlimit (0, numScenes() - 1, look.scene);
    if (scene != impl->scene)
    {
        impl->scene = scene;
        const int index = fhvis::Engine::sceneIndex (viewerScenes[scene]);
        if (index < 0)
        {
            lastError = juce::String ("FH Visuals: scene not built in: ") + viewerScenes[scene];
            return false;
        }
        impl->engine.setScene (index, 0.0f);
    }
    if (look.text != impl->text)
    {
        impl->text = look.text;
        if (look.text.isNotEmpty())
            impl->engine.media().setText (look.text);
    }
    if (resetPending)
    {
        resetPending = false;
        impl->engine.reset (seed);
    }

    fhvis::Globals globals;
    globals.intensity = 2.0f * juce::jlimit (0.0f, 1.0f, look.intensity);
    globals.speed = 2.0f * juce::jlimit (0.0f, 1.0f, look.speed);
    impl->engine.setGlobals (globals);

    auto features = impl->extractor.current();
    impl->clock.fill (features, impl->time);
    impl->engine.setFeatures (features);
    impl->engine.render (impl->time, width, height);
    impl->time += (double) dt;

    if (! impl->engine.readPixels (bgra))
    {
        lastError = impl->engine.lastError();
        return false;
    }
    w = impl->engine.outputWidth();
    h = impl->engine.outputHeight();
    return true;
}

void VisualsBridge::release()
{
    if (impl->ready)
    {
        const RestoreContext restore;
        if (impl->context.makeCurrent())
            impl->engine.shutdown();
        impl->context.destroy();
        impl->ready = false;
    }
    impl->scene = -1;
    failed = false;
    resetPending = true;
}

#else

struct VisualsBridge::Impl {};
VisualsBridge::VisualsBridge() : impl (std::make_unique<Impl>()) {}
VisualsBridge::~VisualsBridge() = default;
bool VisualsBridge::available()   { return false; }
int VisualsBridge::numScenes()    { return 0; }
void VisualsBridge::reset (juce::uint32)   {}
void VisualsBridge::pushAudio (const float*, const float*, int, double)   {}
bool VisualsBridge::step (const Look&, float, int, int)   { return false; }
void VisualsBridge::release()   {}

#endif
