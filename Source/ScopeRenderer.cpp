#include "ScopeRenderer.h"
#include <juce_opengl/juce_opengl.h>
#include "ScopeShaders.h"

using namespace juce::gl;
namespace sl = fh::scopelink;

struct ScopeRenderer::Gl
{
    GLuint beam = 0, flat = 0, show = 0, blur = 0, vbo = 0, fbo = 0, tex = 0, glowFbo[2] {}, glowTex[2] {};
    int w = 0, h = 0;
    std::vector<float> verts;   // je Ecke: pos2, local3, energy2

    static GLuint compile (GLenum type, const char* src, juce::String& error)
    {
        const GLuint s = glCreateShader (type);
        glShaderSource (s, 1, &src, nullptr);
        glCompileShader (s);
        GLint ok = 0;
        glGetShaderiv (s, GL_COMPILE_STATUS, &ok);
        if (! ok)
        {
            char log[2048] {};
            glGetShaderInfoLog (s, (GLsizei) sizeof (log), nullptr, log);
            error = juce::String ("Scope shader: ") + juce::String (log);
            glDeleteShader (s);
            return 0;
        }
        return s;
    }

    static GLuint link (const char* vs, const char* fs, juce::String& error)
    {
        const GLuint v = compile (GL_VERTEX_SHADER, vs, error), f = compile (GL_FRAGMENT_SHADER, fs, error);
        if (v == 0 || f == 0)
            return 0;
        const GLuint p = glCreateProgram();
        glAttachShader (p, v);
        glAttachShader (p, f);
        glBindAttribLocation (p, 0, "aPos");
        glBindAttribLocation (p, 1, "aLocal");
        glBindAttribLocation (p, 2, "aEnergy");
        glLinkProgram (p);
        glDeleteShader (v);
        glDeleteShader (f);
        GLint ok = 0;
        glGetProgramiv (p, GL_LINK_STATUS, &ok);
        if (! ok)
        {
            error = "Scope shader link";
            glDeleteProgram (p);
            return 0;
        }
        return p;
    }

    void vertex (float x, float y, float t, float d, float L, float e0, float e1)
    {
        const float v[] { x, y, t, d, L, e0, e1 };
        verts.insert (verts.end(), std::begin (v), std::end (v));
    }

    void flush()
    {
        if (verts.empty())
            return;
        constexpr GLsizei stride = 7 * sizeof (float);
        glBindBuffer (GL_ARRAY_BUFFER, vbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (verts.size() * sizeof (float)), verts.data(), GL_STREAM_DRAW);
        glEnableVertexAttribArray (0);
        glEnableVertexAttribArray (1);
        glEnableVertexAttribArray (2);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, stride, (const void*) 0);
        glVertexAttribPointer (1, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (2 * sizeof (float)));
        glVertexAttribPointer (2, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (5 * sizeof (float)));
        glDrawArrays (GL_TRIANGLES, 0, (GLsizei) (verts.size() / 7));
        verts.clear();
    }

    void quadFull (float x0, float y0, float x1, float y1)
    {
        // local.xy = uv (0..1, v = 0 unten wie die Textur)
        vertex (x0, y0, 0, 0, 0, 0, 0); vertex (x1, y0, 1, 0, 0, 0, 0); vertex (x1, y1, 1, 1, 0, 0, 0);
        vertex (x0, y0, 0, 0, 0, 0, 0); vertex (x1, y1, 1, 1, 0, 0, 0); vertex (x0, y1, 0, 1, 0, 0, 0);
    }
};

ScopeRenderer::ScopeRenderer() : gl (std::make_unique<Gl>()) {}
ScopeRenderer::~ScopeRenderer() = default;

bool ScopeRenderer::init (juce::String& error)
{
    gl->beam = Gl::link (shaders::scopeBeamVertex, shaders::scopeBeamFragment, error);
    gl->flat = Gl::link (shaders::scopeFlatVertex, shaders::scopeFlatFragment, error);
    gl->show = Gl::link (shaders::scopeFlatVertex, shaders::scopeShowFragment, error);
    gl->blur = Gl::link (shaders::scopeFlatVertex, shaders::scopeBlurFragment, error);
    if (gl->beam == 0 || gl->flat == 0 || gl->show == 0 || gl->blur == 0)
        return false;
    glGenBuffers (1, &gl->vbo);
    return true;
}

void ScopeRenderer::release()
{
    if (glDeleteProgram == nullptr)
        return;
    for (auto p : { gl->beam, gl->flat, gl->show, gl->blur })
        if (p != 0)
            glDeleteProgram (p);
    if (gl->vbo != 0) glDeleteBuffers (1, &gl->vbo);
    if (gl->fbo != 0) glDeleteFramebuffers (1, &gl->fbo);
    if (gl->tex != 0) glDeleteTextures (1, &gl->tex);
    for (int i = 0; i < 2; ++i)
    {
        if (gl->glowFbo[i] != 0) glDeleteFramebuffers (1, &gl->glowFbo[i]);
        if (gl->glowTex[i] != 0) glDeleteTextures (1, &gl->glowTex[i]);
    }
    *gl = Gl {};
}

void ScopeRenderer::reset()
{
    histCount = 0;
    if (gl->fbo == 0)
        return;
    GLint prev = 0;
    glGetIntegerv (GL_FRAMEBUFFER_BINDING, &prev);
    glBindFramebuffer (GL_FRAMEBUFFER, gl->fbo);
    glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
    glClear (GL_COLOR_BUFFER_BIT);
    glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) prev);
}

void ScopeRenderer::advance (const sl::BeamSample* samples, int n, const sl::DisplayParams& p, float dt, int height)
{
    if (gl->beam == 0)
        return;
    height = juce::jlimit (128, 1440, height);
    const int width = (int) std::lround (height * aspect);

    GLint prevFbo = 0, viewport[4] {};
    glGetIntegerv (GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv (GL_VIEWPORT, viewport);

    if (gl->fbo == 0 || gl->w != width || gl->h != height)
    {
        if (gl->fbo != 0) glDeleteFramebuffers (1, &gl->fbo);
        if (gl->tex != 0) glDeleteTextures (1, &gl->tex);
        glGenTextures (1, &gl->tex);
        glBindTexture (GL_TEXTURE_2D, gl->tex);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers (1, &gl->fbo);
        glBindFramebuffer (GL_FRAMEBUFFER, gl->fbo);
        glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gl->tex, 0);
        glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
        glClear (GL_COLOR_BUFFER_BIT);
        // zwei Zwischenbilder für den Glow (waagrecht, dann senkrecht)
        for (int i = 0; i < 2; ++i)
        {
            if (gl->glowFbo[i] != 0) glDeleteFramebuffers (1, &gl->glowFbo[i]);
            if (gl->glowTex[i] != 0) glDeleteTextures (1, &gl->glowTex[i]);
            glGenTextures (1, &gl->glowTex[i]);
            glBindTexture (GL_TEXTURE_2D, gl->glowTex[i]);
            glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glGenFramebuffers (1, &gl->glowFbo[i]);
            glBindFramebuffer (GL_FRAMEBUFFER, gl->glowFbo[i]);
            glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gl->glowTex[i], 0);
            glClear (GL_COLOR_BUFFER_BIT);
        }
        gl->w = width;
        gl->h = height;
        histCount = 0;
    }

    glBindFramebuffer (GL_FRAMEBUFFER, gl->fbo);
    glViewport (0, 0, width, height);
    glDisable (GL_DEPTH_TEST);
    glEnable (GL_BLEND);

    // abklingen: Puffer mit exp (-dt / tau) malnehmen (Kanal R Nachleuchten, G frische Spur)
    const float tauSlow = juce::jmax (0.005f, p.persistence);
    glBlendFunc (GL_ZERO, GL_SRC_COLOR);
    glUseProgram (gl->flat);
    glUniform4f (glGetUniformLocation (gl->flat, "uColour"), std::exp (-dt / tauSlow), std::exp (-dt / sl::kFlashSeconds), 1.0f, 1.0f);
    gl->quadFull (-1.0f, -1.0f, 1.0f, 1.0f);
    gl->flush();

    // Energiedeckel: beide Kanäle höchstens 24 (altes Licht türmt sich nicht zu einer hellen Fläche)
    glBlendEquation (GL_MIN);
    glUniform4f (glGetUniformLocation (gl->flat, "uColour"), 24.0f, 24.0f, 1.0f, 1.0f);
    gl->quadFull (-1.0f, -1.0f, 1.0f, 1.0f);
    gl->flush();
    glBlendEquation (GL_FUNC_ADD);

    // Strahl: je Segment ein Viereck um die Linie (4 sigma Rand), Licht additiv
    if (n > 0 && samples != nullptr)
    {
        // mindestens 0,45 px breit (Bild zeigt 2,2 x-Einheiten auf gl->w Pixeln)
        const float sigma = juce::jlimit (0.45f * 2.2f / (float) juce::jmax (1, gl->w), 0.05f, p.beamSigma);
        const float eSlow = sl::sampleEnergy (p, tauSlow), eFlash = sl::sampleEnergy (p, sl::kFlashSeconds);
        const float pad = 4.0f * sigma;
        // Bild zeigt x -1.1..1.1 und v = y * 0.8 von -0.88..0.88 (Raster 10 x 8, Divisionen quadratisch)
        const float sx = 1.0f / 1.1f, sy = 1.0f / 0.88f;
        glBlendFunc (GL_ONE, GL_ONE);
        glUseProgram (gl->beam);
        glUniform1f (glGetUniformLocation (gl->beam, "uSigma"), sigma);

        const auto segment = [&] (float x0, float y0, float x1, float y1, float z)
        {
            const float ax = x0, ay = y0 * 0.8f, bx = x1, by = y1 * 0.8f;
            float dx = bx - ax, dy = by - ay;
            const float L = std::sqrt (dx * dx + dy * dy);
            if (L > 1.0e-6f) { dx /= L; dy /= L; } else { dx = 1.0f; dy = 0.0f; }
            const float nx = -dy, ny = dx;
            const float e0 = z * eSlow, e1 = z * eFlash;
            const auto corner = [&] (float t, float d)
            {
                gl->vertex ((ax + dx * t + nx * d) * sx, (ay + dy * t + ny * d) * sy, t, d, L, e0, e1);
            };
            corner (-pad, -pad); corner (L + pad, -pad); corner (L + pad, pad);
            corner (-pad, -pad); corner (L + pad, pad);  corner (-pad, pad);
            if (gl->verts.size() > 7 * 6 * 4000)
                gl->flush();
        };

        // Zwischenpunkte wie beim Oszilloskop: 4 Schritte je Sample-Abstand, Lanczos 4 über 8 Samples (läuft durch
        // jeden Sample-Punkt, Ecken bleiben spitz). Jedes Sample bringt dieselbe Energie, verteilt auf die Schritte.
        static const auto weights = []
        {
            std::array<std::array<float, historySize>, interpSteps> w {};
            const auto sinc = [] (double x) { return std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x); };
            for (int k = 1; k < interpSteps; ++k)
            {
                const double t = (double) k / interpSteps;
                double sum = 0.0, tmp[historySize];
                for (int j = 0; j < historySize; ++j)
                {
                    const double x = t - (double) (j - 3);
                    tmp[j] = std::abs (x) < 4.0 ? sinc (x) * sinc (x / 4.0) : 0.0;
                    sum += tmp[j];
                }
                for (int j = 0; j < historySize; ++j)
                    w[(size_t) k][(size_t) j] = (float) (tmp[j] / sum);
            }
            return w;
        }();

        for (int i = 0; i < n; ++i)
        {
            if (histCount < historySize)
            {
                hist[histCount++] = samples[i];
                continue;
            }
            for (int j = 0; j < historySize - 1; ++j)
                hist[j] = hist[j + 1];
            hist[historySize - 1] = samples[i];

            const auto& a = hist[3];
            const auto& b = hist[4];
            if (a.z <= 0.0f || b.z <= 0.0f)
                continue;
            bool allLit = p.smooth != 0;
            for (int j = 0; allLit && j < historySize; ++j)
                allLit = hist[j].z > 0.0f;
            if (! allLit)
            {
                segment (a.x, a.y, b.x, b.y, b.z);
                continue;
            }
            float px = a.x, py = a.y;
            for (int k = 1; k <= interpSteps; ++k)
            {
                float qx = b.x, qy = b.y;
                if (k < interpSteps)
                {
                    qx = qy = 0.0f;
                    for (int j = 0; j < historySize; ++j)
                    {
                        qx += weights[(size_t) k][(size_t) j] * hist[j].x;
                        qy += weights[(size_t) k][(size_t) j] * hist[j].y;
                    }
                }
                segment (px, py, qx, qy, b.z / (float) interpSteps);
                px = qx;
                py = qy;
            }
        }
        gl->flush();
    }

    // Glow: schmaler Gauß (Sigma ~1,4 px im 1x-Fenster) des Linienlichts und 3,5-mal breiterer Hof heller Stellen
    glDisable (GL_BLEND);
    glUseProgram (gl->blur);
    glActiveTexture (GL_TEXTURE0);
    glUniform1i (glGetUniformLocation (gl->blur, "uTex"), 0);
    const float glowSigma = juce::jmax (1.2f, (float) height / 480.0f * 1.6f);
    glUniform1f (glGetUniformLocation (gl->blur, "uSigma"), glowSigma);
    glUniform1f (glGetUniformLocation (gl->blur, "uSigmaWide"), 3.5f * glowSigma);
    for (int pass = 0; pass < 2; ++pass)
    {
        glBindFramebuffer (GL_FRAMEBUFFER, gl->glowFbo[pass]);
        glBindTexture (GL_TEXTURE_2D, pass == 0 ? gl->tex : gl->glowTex[0]);
        glUniform1f (glGetUniformLocation (gl->blur, "uFromAccum"), pass == 0 ? 1.0f : 0.0f);
        glUniform2f (glGetUniformLocation (gl->blur, "uStep"), pass == 0 ? 1.0f / (float) width : 0.0f, pass == 0 ? 0.0f : 1.0f / (float) height);
        gl->quadFull (-1.0f, -1.0f, 1.0f, 1.0f);
        gl->flush();
    }
    glEnable (GL_BLEND);

    glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) prevFbo);
    glViewport (viewport[0], viewport[1], viewport[2], viewport[3]);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void ScopeRenderer::draw (float x0, float y0, float x1, float y1, const sl::DisplayParams& p, float alpha)
{
    if (gl->show == 0 || gl->tex == 0)
        return;
    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE);
    glUseProgram (gl->show);
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, gl->tex);
    glUniform1i (glGetUniformLocation (gl->show, "uTex"), 0);
    glActiveTexture (GL_TEXTURE1);
    glBindTexture (GL_TEXTURE_2D, gl->glowTex[1]);
    glUniform1i (glGetUniformLocation (gl->show, "uGlowTex"), 1);
    glActiveTexture (GL_TEXTURE0);
    glUniform3f (glGetUniformLocation (gl->show, "uGlow"), p.glowRgb[0], p.glowRgb[1], p.glowRgb[2]);
    glUniform3f (glGetUniformLocation (gl->show, "uTrace"), p.traceRgb[0], p.traceRgb[1], p.traceRgb[2]);
    glUniform1f (glGetUniformLocation (gl->show, "uGraticule"), p.graticule);
    glUniform1f (glGetUniformLocation (gl->show, "uAlpha"), alpha);
    glUniform1f (glGetUniformLocation (gl->show, "uHalo"), juce::jlimit (0.0f, 1.0f, p.glow));
    gl->quadFull (x0, y0, x1, y1);
    gl->flush();
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
