#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include "EglContext.h"
#endif
#include "GlOffscreen.h"
#include <juce_opengl/juce_opengl.h>
#include <mutex>

using namespace juce::gl;

#ifdef _WIN32
struct GlOffscreen::Native
{
    HWND hwnd = nullptr;
    HDC dc = nullptr;
    HGLRC rc = nullptr;
};
#else
struct GlOffscreen::Native
{
    EglContext rc;
};
#endif

namespace
{
   #ifdef _WIN32
    LRESULT CALLBACK glWindowProc (HWND h, UINT msg, WPARAM wp, LPARAM lp)   { return DefWindowProcW (h, msg, wp, lp); }

    const wchar_t* windowClass()
    {
        static const wchar_t* name = L"FhViewerOffscreenGL";
        static std::once_flag once;
        std::call_once (once, []
        {
            WNDCLASSEXW wc {};
            wc.cbSize = sizeof (wc);
            wc.style = CS_OWNDC;
            wc.lpfnWndProc = glWindowProc;
            wc.hInstance = (HINSTANCE) juce::Process::getCurrentModuleInstanceHandle();
            wc.lpszClassName = name;
            RegisterClassExW (&wc);   // gibt es schon (zweites Plugin im Prozess): auch gut
        });
        return name;
    }
   #endif

    std::once_flag functionsLoaded;
}

#ifdef _WIN32
bool GlOffscreen::hasContext() const    { return native->rc != nullptr; }
bool GlOffscreen::makeCurrent() const   { return wglMakeCurrent (native->dc, native->rc); }
#else
bool GlOffscreen::hasContext() const    { return native->rc.isValid(); }
bool GlOffscreen::makeCurrent() const   { return native->rc.makeCurrent(); }
#endif

GlOffscreen::GlOffscreen() : native (std::make_unique<Native>()) {}
GlOffscreen::~GlOffscreen()   { destroy(); }

bool GlOffscreen::isValid() const   { return hasContext(); }

bool GlOffscreen::create()
{
    destroy();
   #ifdef _WIN32
    native->hwnd = CreateWindowExW (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, windowClass(), L"", WS_POPUP, 0, 0, 16, 16,
                                    nullptr, nullptr, (HINSTANCE) juce::Process::getCurrentModuleInstanceHandle(), nullptr);
    if (native->hwnd == nullptr)
    {
        lastError = "CreateWindow failed";
        return false;
    }
    native->dc = GetDC (native->hwnd);

    PIXELFORMATDESCRIPTOR pfd {};
    pfd.nSize = sizeof (pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.iLayerType = PFD_MAIN_PLANE;
    const int format = ChoosePixelFormat (native->dc, &pfd);
    if (format == 0 || ! SetPixelFormat (native->dc, format, &pfd))
    {
        lastError = "SetPixelFormat failed";
        destroy();
        return false;
    }
    native->rc = wglCreateContext (native->dc);
    if (native->rc == nullptr || ! wglMakeCurrent (native->dc, native->rc))
    {
        lastError = "wglCreateContext failed";
        destroy();
        return false;
    }
   #else
    // 3.0 ohne Profil-Angabe wie unter Windows: Kompatibilität, sonst Core
    const EglContext::Version versions[] = { { 4, 6, false }, { 4, 3, false }, { 3, 3, false }, { 3, 3, true } };
    if (const auto* message = native->rc.create (versions, 4))
    {
        lastError = message;
        return false;
    }
   #endif

    std::call_once (functionsLoaded, [] { juce::gl::loadFunctions(); });

    if (glGenFramebuffers == nullptr || glBlitFramebuffer == nullptr || glCreateShader == nullptr
        || glRenderbufferStorageMultisample == nullptr || glGenBuffers == nullptr)
    {
        lastError = "OpenGL 3.0 is not available (" + renderer() + ")";
        destroy();
        return false;
    }
    lastError.clear();
    return true;
}

juce::String GlOffscreen::renderer() const
{
    if (! hasContext())
        return {};
    const auto* r = (const char*) glGetString (GL_RENDERER);
    const auto* v = (const char*) glGetString (GL_VERSION);
    return juce::String (r != nullptr ? r : "?") + ", OpenGL " + juce::String (v != nullptr ? v : "?");
}

void GlOffscreen::deleteBuffers()
{
    if (! hasContext() || glDeleteFramebuffers == nullptr)
        return;
    if (fbo != 0)        glDeleteFramebuffers (1, &fbo);
    if (resolveFbo != 0) glDeleteFramebuffers (1, &resolveFbo);
    if (colourRb != 0)   glDeleteRenderbuffers (1, &colourRb);
    if (depthRb != 0)    glDeleteRenderbuffers (1, &depthRb);
    if (resolveRb != 0)  glDeleteRenderbuffers (1, &resolveRb);
    fbo = resolveFbo = colourRb = depthRb = resolveRb = 0;
    w = h = 0;
}

void GlOffscreen::destroy()
{
    deleteBuffers();
   #ifdef _WIN32
    if (native->rc != nullptr)
    {
        wglMakeCurrent (nullptr, nullptr);
        wglDeleteContext (native->rc);
        native->rc = nullptr;
    }
    if (native->dc != nullptr)
    {
        ReleaseDC (native->hwnd, native->dc);
        native->dc = nullptr;
    }
    if (native->hwnd != nullptr)
    {
        DestroyWindow (native->hwnd);
        native->hwnd = nullptr;
    }
   #else
    native->rc.destroy();
   #endif
}

bool GlOffscreen::begin (int width, int height)
{
    if (! hasContext() || width <= 0 || height <= 0)
        return false;
    makeCurrent();

    if (width != w || height != h || fbo == 0)
    {
        deleteBuffers();
        GLint maxSamples = 0;
        glGetIntegerv (GL_MAX_SAMPLES, &maxSamples);
        samples = juce::jlimit (0, 4, (int) maxSamples);

        glGenRenderbuffers (1, &colourRb);
        glBindRenderbuffer (GL_RENDERBUFFER, colourRb);
        glRenderbufferStorageMultisample (GL_RENDERBUFFER, samples, GL_RGBA8, width, height);
        glGenRenderbuffers (1, &depthRb);
        glBindRenderbuffer (GL_RENDERBUFFER, depthRb);
        glRenderbufferStorageMultisample (GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, width, height);
        glGenFramebuffers (1, &fbo);
        glBindFramebuffer (GL_FRAMEBUFFER, fbo);
        glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colourRb);
        glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb);

        glGenRenderbuffers (1, &resolveRb);
        glBindRenderbuffer (GL_RENDERBUFFER, resolveRb);
        glRenderbufferStorage (GL_RENDERBUFFER, GL_RGBA8, width, height);
        glGenFramebuffers (1, &resolveFbo);
        glBindFramebuffer (GL_FRAMEBUFFER, resolveFbo);
        glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, resolveRb);

        const bool ok = glCheckFramebufferStatus (GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer (GL_FRAMEBUFFER, fbo);
        if (! ok || glCheckFramebufferStatus (GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            lastError = "Framebuffer incomplete";
            deleteBuffers();
            return false;
        }
        w = width;
        h = height;
    }
    glBindFramebuffer (GL_FRAMEBUFFER, fbo);
    glViewport (0, 0, w, h);
    return true;
}

bool GlOffscreen::read (std::vector<uint8_t>& out)
{
    if (fbo == 0)
        return false;
    glBindFramebuffer (GL_READ_FRAMEBUFFER, fbo);
    glBindFramebuffer (GL_DRAW_FRAMEBUFFER, resolveFbo);
    glBlitFramebuffer (0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer (GL_READ_FRAMEBUFFER, resolveFbo);
    glPixelStorei (GL_PACK_ALIGNMENT, 4);
    const size_t stride = (size_t) w * 4;
    scratch.resize (stride * (size_t) h);
    glReadPixels (0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, scratch.data());
    out.resize (scratch.size());
    for (int y = 0; y < h; ++y)   // GL: unten zuerst
        std::memcpy (out.data() + (size_t) y * stride, scratch.data() + (size_t) (h - 1 - y) * stride, stride);
    glBindFramebuffer (GL_FRAMEBUFFER, fbo);
    return glGetError() == GL_NO_ERROR;
}

bool GlOffscreen::read (juce::Image& image)
{
    std::vector<uint8_t> px;
    if (! read (px))
        return false;
    if (! image.isValid() || image.getWidth() != w || image.getHeight() != h || image.getFormat() != juce::Image::ARGB)
        image = juce::Image (juce::Image::ARGB, w, h, false);
    juce::Image::BitmapData bd (image, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
    {
        auto* dst = bd.getLinePointer (y);
        const auto* src = px.data() + (size_t) y * (size_t) w * 4;
        std::memcpy (dst, src, (size_t) w * 4);
        for (int x = 0; x < w; ++x)
            dst[x * 4 + 3] = 255;   // deckend
    }
    return true;
}

void GlOffscreen::pumpMessages()
{
   #ifdef _WIN32
    MSG msg;
    while (PeekMessageW (&msg, nullptr, 0, 0, PM_REMOVE))
    {
        TranslateMessage (&msg);
        DispatchMessageW (&msg);
    }
   #endif
}
