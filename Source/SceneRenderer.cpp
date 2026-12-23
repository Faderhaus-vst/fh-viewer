#include "SceneRenderer.h"
#include "ViewerProcessor.h"
#include <juce_opengl/juce_opengl.h>
#include "ViewerShaders.h"

using namespace juce::gl;

namespace
{
    //==============================================================================
    // 4x4-Matrizen (spaltenweise, wie OpenGL)
    struct Mat4
    {
        float m[16] {};

        static Mat4 identity()
        {
            Mat4 r;
            r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
            return r;
        }
        static Mat4 ortho (float l, float r, float b, float t, float n = -1.0f, float f = 1.0f)
        {
            Mat4 o = identity();
            o.m[0] = 2.0f / (r - l);
            o.m[5] = 2.0f / (t - b);
            o.m[10] = -2.0f / (f - n);
            o.m[12] = -(r + l) / (r - l);
            o.m[13] = -(t + b) / (t - b);
            o.m[14] = -(f + n) / (f - n);
            return o;
        }
        static Mat4 perspective (float fovyDeg, float aspect, float n, float f)
        {
            const float k = 1.0f / std::tan (juce::degreesToRadians (fovyDeg) * 0.5f);
            Mat4 p;
            p.m[0] = k / aspect;
            p.m[5] = k;
            p.m[10] = (f + n) / (n - f);
            p.m[11] = -1.0f;
            p.m[14] = 2.0f * f * n / (n - f);
            return p;
        }
        static Mat4 lookAt (juce::Vector3D<float> eye, juce::Vector3D<float> centre, juce::Vector3D<float> up)
        {
            auto f = (centre - eye).normalised();
            auto s = (f ^ up).normalised();
            auto u = s ^ f;
            Mat4 v = identity();
            v.m[0] = s.x; v.m[4] = s.y; v.m[8] = s.z;
            v.m[1] = u.x; v.m[5] = u.y; v.m[9] = u.z;
            v.m[2] = -f.x; v.m[6] = -f.y; v.m[10] = -f.z;
            v.m[12] = -(s * eye);
            v.m[13] = -(u * eye);
            v.m[14] = (f * eye);
            return v;
        }
        Mat4 operator* (const Mat4& b) const
        {
            Mat4 r;
            for (int c = 0; c < 4; ++c)
                for (int rr = 0; rr < 4; ++rr)
                {
                    float s = 0.0f;
                    for (int k = 0; k < 4; ++k)
                        s += m[k * 4 + rr] * b.m[c * 4 + k];
                    r.m[c * 4 + rr] = s;
                }
            return r;
        }
    };

    struct Vertex
    {
        float x, y, z, r, g, b, a, u, v;
    };

    inline float smooth (float e0, float e1, float x)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    }

    inline float spectrumAt (const Features& f, float pos01)
    {
        const float x = juce::jlimit (0.0f, 1.0f, pos01) * (Features::numBins - 1);
        const int i = (int) x;
        const int j = juce::jmin (Features::numBins - 1, i + 1);
        return f.spectrum[(size_t) i] + (f.spectrum[(size_t) j] - f.spectrum[(size_t) i]) * (x - (float) i);
    }
}

//==============================================================================
struct SceneRenderer::Gl
{
    GLuint geometry = 0, texture = 0, tunnel = 0, vbo = 0;
    GLuint bgTex = 0, textTex = 0, visTex = 0;
    int bgW = 0, bgH = 0;
    std::vector<Vertex> verts;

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
            error = juce::String ("Shader: ") + juce::String (log);
            glDeleteShader (s);
            return 0;
        }
        return s;
    }

    static GLuint link (const char* vs, const char* fs, juce::String& error)
    {
        const GLuint v = compile (GL_VERTEX_SHADER, vs, error);
        const GLuint f = compile (GL_FRAGMENT_SHADER, fs, error);
        if (v == 0 || f == 0)
            return 0;
        const GLuint p = glCreateProgram();
        glAttachShader (p, v);
        glAttachShader (p, f);
        glBindAttribLocation (p, 0, "aPos");
        glBindAttribLocation (p, 1, "aCol");
        glBindAttribLocation (p, 2, "aUv");
        glLinkProgram (p);
        glDeleteShader (v);
        glDeleteShader (f);
        GLint ok = 0;
        glGetProgramiv (p, GL_LINK_STATUS, &ok);
        if (! ok)
        {
            char log[2048] {};
            glGetProgramInfoLog (p, (GLsizei) sizeof (log), nullptr, log);
            error = juce::String ("Link: ") + juce::String (log);
            glDeleteProgram (p);
            return 0;
        }
        return p;
    }

    void use (GLuint program, const Mat4& mvp, float softPow = 1.0f)
    {
        glUseProgram (program);
        glUniformMatrix4fv (glGetUniformLocation (program, "uMvp"), 1, GL_FALSE, mvp.m);
        const GLint sp = glGetUniformLocation (program, "uSoftPow");
        if (sp >= 0)
            glUniform1f (sp, softPow);
    }

    void flush (GLenum mode)
    {
        if (verts.empty())
            return;
        glBindBuffer (GL_ARRAY_BUFFER, vbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (verts.size() * sizeof (Vertex)), verts.data(), GL_STREAM_DRAW);
        glEnableVertexAttribArray (0);
        glEnableVertexAttribArray (1);
        glEnableVertexAttribArray (2);
        glVertexAttribPointer (0, 3, GL_FLOAT, GL_FALSE, sizeof (Vertex), (const void*) 0);
        glVertexAttribPointer (1, 4, GL_FLOAT, GL_FALSE, sizeof (Vertex), (const void*) (3 * sizeof (float)));
        glVertexAttribPointer (2, 2, GL_FLOAT, GL_FALSE, sizeof (Vertex), (const void*) (7 * sizeof (float)));
        glDrawArrays (mode, 0, (GLsizei) verts.size());
        verts.clear();
    }

    void vertex (float x, float y, float z, juce::Colour c, float a, float u = 0.0f, float v = 0.0f)
    {
        verts.push_back ({ x, y, z, c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue(), a, u, v });
    }

    /** Viereck (2 Dreiecke) aus 4 Ecken mit uv je Ecke. */
    void quad (juce::Point<float> p0, juce::Point<float> p1, juce::Point<float> p2, juce::Point<float> p3,
               juce::Colour c, float a0, float a1, float a2, float a3,
               juce::Point<float> uv0 = {}, juce::Point<float> uv1 = {}, juce::Point<float> uv2 = {}, juce::Point<float> uv3 = {})
    {
        vertex (p0.x, p0.y, 0.0f, c, a0, uv0.x, uv0.y);
        vertex (p1.x, p1.y, 0.0f, c, a1, uv1.x, uv1.y);
        vertex (p2.x, p2.y, 0.0f, c, a2, uv2.x, uv2.y);
        vertex (p0.x, p0.y, 0.0f, c, a0, uv0.x, uv0.y);
        vertex (p2.x, p2.y, 0.0f, c, a2, uv2.x, uv2.y);
        vertex (p3.x, p3.y, 0.0f, c, a3, uv3.x, uv3.y);
    }

    void rect (juce::Rectangle<float> r, juce::Colour c, float a)
    {
        quad (r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), c, a, a, a, a);
    }

    /** Weicher Punkt (Kreis mit Abfall nach außen). */
    void glowDot (float x, float y, float radius, juce::Colour c, float a)
    {
        quad ({ x - radius, y - radius }, { x + radius, y - radius }, { x + radius, y + radius }, { x - radius, y + radius },
              c, a, a, a, a, { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f });
    }

    /** Ring als Streifen (weich quer zur Linie), n Ecken. */
    void ring (float cx, float cy, float radius, float width, int sides, float rot, juce::Colour c, float a)
    {
        sides = juce::jmax (3, sides);
        for (int i = 0; i < sides; ++i)
        {
            const float a0 = rot + juce::MathConstants<float>::twoPi * (float) i / (float) sides;
            const float a1 = rot + juce::MathConstants<float>::twoPi * (float) (i + 1) / (float) sides;
            const auto at = [&] (float ang, float r) { return juce::Point<float> (cx + r * std::sin (ang), cy - r * std::cos (ang)); };
            const float ri = radius - width * 0.5f, ro = radius + width * 0.5f;
            quad (at (a0, ri), at (a0, ro), at (a1, ro), at (a1, ri), c, a, a, a, a,
                  { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 0.0f }, { -1.0f, 0.0f });
        }
    }

    void uploadTexture (GLuint& tex, const juce::Image& img, bool mipmaps)
    {
        if (tex == 0)
            glGenTextures (1, &tex);
        glBindTexture (GL_TEXTURE_2D, tex);
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei (GL_UNPACK_ROW_LENGTH, bd.lineStride / 4);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, img.getWidth(), img.getHeight(), 0, GL_BGRA, GL_UNSIGNED_BYTE, bd.data);
        glPixelStorei (GL_UNPACK_ROW_LENGTH, 0);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (mipmaps && glGenerateMipmap != nullptr)
        {
            glGenerateMipmap (GL_TEXTURE_2D);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        }
        else
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }

    /** Bild als Rechteck (uv 0..1, oben = Zeile 0). */
    void drawTexture (GLuint tex, juce::Rectangle<float> r, const Mat4& mvp, juce::Colour tint, float alpha)
    {
        glUseProgram (texture);
        glUniformMatrix4fv (glGetUniformLocation (texture, "uMvp"), 1, GL_FALSE, mvp.m);
        glUniform1i (glGetUniformLocation (texture, "uTex"), 0);
        glUniform4f (glGetUniformLocation (texture, "uTint"), tint.getFloatRed() * alpha, tint.getFloatGreen() * alpha,
                     tint.getFloatBlue() * alpha, alpha);
        glActiveTexture (GL_TEXTURE0);
        glBindTexture (GL_TEXTURE_2D, tex);
        quad (r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), juce::Colours::white, 1, 1, 1, 1,
              { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f });
        flush (GL_TRIANGLES);
    }
};

//==============================================================================
SceneRenderer::SceneRenderer() : gl (std::make_unique<Gl>()) {}
SceneRenderer::~SceneRenderer() = default;

bool SceneRenderer::init (juce::String& error)
{
    gl->geometry = Gl::link (shaders::geometryVertex, shaders::geometryFragment, error);
    gl->texture = Gl::link (shaders::textureVertex, shaders::textureFragment, error);
    gl->tunnel = Gl::link (shaders::geometryVertex, shaders::tunnelFragment, error);
    if (gl->geometry == 0 || gl->texture == 0 || gl->tunnel == 0)
        return false;
    glGenBuffers (1, &gl->vbo);
    gl->verts.reserve (1 << 16);
    juce::String scopeError;
    scopeOk = scope.init (scopeError);
    reset();
    return true;
}

void SceneRenderer::release()
{
    if (glDeleteProgram == nullptr)
        return;
    scope.release();
    scopeOk = false;
    for (auto p : { gl->geometry, gl->texture, gl->tunnel })
        if (p != 0)
            glDeleteProgram (p);
    if (gl->vbo != 0)     glDeleteBuffers (1, &gl->vbo);
    if (gl->bgTex != 0)   glDeleteTextures (1, &gl->bgTex);
    if (gl->textTex != 0) glDeleteTextures (1, &gl->textTex);
    if (gl->visTex != 0)  glDeleteTextures (1, &gl->visTex);
    visuals.release();
    visPending = visHasFrame = false;
    *gl = Gl {};
}

void SceneRenderer::reset (juce::uint32 seed)
{
    rng.setSeed ((juce::int64) seed);
    visuals.reset (seed);
    visPending = visHasFrame = false;
    visL.clear();
    visR.clear();
    time = travel = 0.0;
    camAngle = terrainScroll = ringRotation = bgDrift = emitCarry = 0.0f;
    particles.clear();
    kicks.clear();
    sparkles.clear();
    terrainRows.clear();
    if (scopeOk)
        scope.reset();
    terrainSpec.fill (0.0f);
    terrainFront.fill (0.0f);
    terrainJag.fill (0.0f);
    terrainHit = terrainHitPeak = 0.0f;
    grains.clear();
    modeN = 1.0f; modeM = 2.0f; plateGlow = 0.0f;
    barPeaks.fill (0.0f);
}

void SceneRenderer::setBackground (const juce::Image& img, juce::int64 id)
{
    background = img;
    backgroundId = img.isValid() ? id : -1;
}

void SceneRenderer::setScope (const fh::scopelink::BeamSample* samples, int n, const fh::scopelink::DisplayParams& p)
{
    scopeFrame.assign (samples, samples + juce::jmax (0, n));
    scopeParams = p;
}

void SceneRenderer::setVisualsAudio (const float* left, const float* right, int n, double sampleRate)
{
    if (n <= 0)
        return;
    visRate = sampleRate;
    visL.insert (visL.end(), left, left + n);
    visR.insert (visR.end(), right, right + n);
}

void SceneRenderer::setSizeHint (int width, int height)
{
    hintW = juce::jmax (16, width);
    hintH = juce::jmax (16, height);
}

void SceneRenderer::stepVisuals (const SceneSettings& s, int w, int h)
{
    VisualsBridge::Look look;
    look.scene = s.visScene;
    look.intensity = s.intensity;
    look.speed = s.speed;
    look.text = s.title;
    visHasFrame = visuals.step (look, visDt, w, h) || visHasFrame;
    visUploaded = false;
    visPending = false;
}

void SceneRenderer::setText (const juce::Image& img, const juce::String& key)
{
    textImage = img;
    textKey = img.isValid() ? key : juce::String();
}

//==============================================================================
void SceneRenderer::advance (const SceneSettings& s, const Features& f, float dt)
{
    time += dt;
    const float speed = 0.25f + 1.75f * s.speed;
    travel += dt * speed * (0.55 + 0.9 * f.energy + 0.5 * f.kick);
    camAngle += dt * (0.04f + 0.35f * s.speed) * (0.7f + 0.6f * f.energy);
    ringRotation += dt * (0.02f + 0.25f * s.speed);
    bgDrift += dt * 0.05f * (0.3f + s.speed);

    if (s.layerVisual && s.visual == viewer::visParticles)
        advanceGrains (s, f, dt);

    // FH Visuals: das noch offene Engine-Bild rechnen (Vorlauf ohne render()), dann das Audio dieses Bildes übergeben
    if (s.layerVisual && s.visual == viewer::visScene)
    {
        if (visPending)
            stepVisuals (s, hintW, hintH);
        if (! visL.empty())
            visuals.pushAudio (visL.data(), visR.data(), (int) visL.size(), visRate);
        visDt = dt;
        visPending = true;
    }
    visL.clear();
    visR.clear();

    // Oszilloskop: Leuchtschirm ein Bild weiter (klingt ab, neue Strahl-Samples dazu)
    if (scopeOk && s.layerVisual && s.visual == viewer::visScope)
        scope.advance (scopeFrame.data(), (int) scopeFrame.size(), scopeParams, dt, juce::roundToInt ((float) lastHeight * 0.86f));
    scopeFrame.clear();

    // Partikelwolke (nur wenn sichtbar, sonst wächst nichts)
    const bool particlesOn = s.layerVisual && s.visual == viewer::visCloud;
    if (particlesOn)
    {
        const float rate = s.density * (120.0f + 2400.0f * f.energy * (0.35f + s.intensity));
        emitCarry += rate * dt;
        // Schlag: vorhandene Partikel schlagartig nach außen, dazu ein Schwall neuer
        const float hit = juce::jmax (f.kickHit ? 1.0f : 0.0f, f.attack);
        if (hit > 0.0f)
            for (auto& p : particles)
            {
                const float len = std::sqrt (p.x * p.x + p.y * p.y + p.z * p.z) + 1.0e-4f;
                const float push = 1.3f * hit * (0.3f + s.intensity) / (1.0f + len);
                p.vx += p.x / len * push; p.vy += p.y / len * push; p.vz += p.z / len * push;
            }
        int burst = (int) (450.0f * hit * s.density * (0.3f + s.intensity));
        const size_t maxParticles = 9000;
        const auto spawn = [&] (float speedScale)
        {
            if (particles.size() >= maxParticles)
                return;
            // Richtung gleichverteilt auf der Kugel
            const float zz = rng.nextFloat() * 2.0f - 1.0f;
            const float th = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            const float rr = std::sqrt (1.0f - zz * zz);
            const float sp = (0.35f + 2.0f * f.energy * (0.4f + s.intensity) + 0.6f * rng.nextFloat()) * speedScale * (0.6f + s.speed);
            Particle p;
            p.x = rr * std::cos (th) * 0.12f; p.y = rr * std::sin (th) * 0.12f; p.z = zz * 0.12f;
            p.vx = rr * std::cos (th) * sp; p.vy = rr * std::sin (th) * sp; p.vz = zz * sp;
            p.age = 0.0f;
            p.life = 1.4f + 2.2f * rng.nextFloat();
            p.size = (0.010f + 0.03f * rng.nextFloat()) * (1.0f + 0.8f * f.high);
            p.t = juce::jlimit (0.0f, 1.0f, 0.1f + 0.8f * f.energy + 0.25f * rng.nextFloat());
            particles.push_back (p);
        };
        while (emitCarry >= 1.0f) { spawn (1.0f); emitCarry -= 1.0f; }
        while (burst-- > 0) spawn (1.9f);
    }
    {
        const float drag = std::exp (-dt * 0.55f);
        const float swirl = dt * 0.6f * (0.3f + s.speed);
        for (auto& p : particles)
        {
            p.age += dt;
            const float nx = p.x * std::cos (swirl) - p.z * std::sin (swirl);
            const float nz = p.x * std::sin (swirl) + p.z * std::cos (swirl);
            p.x = nx; p.z = nz;
            p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt;
            p.vx *= drag; p.vy *= drag; p.vz *= drag;
            p.vy += 0.04f * dt;
        }
        particles.erase (std::remove_if (particles.begin(), particles.end(), [] (const Particle& p) { return p.age >= p.life; }),
                         particles.end());
    }

    // Landschaft: Spektrum zeitlich und über die Frequenz glätten, dann als Reihe ablegen. Die Reihen wandern von
    // der Kamera weg; die vorderste Kante ist immer das aktuelle (geglättete) Spektrum, daher kein Sprung.
    {
        // Härte: weniger Glättung über die Frequenz, kürzeres Abklingen. Hoch geht es sofort (kein Mitteln).
        const float sharp = juce::jlimit (0.0f, 1.0f, s.sharp);
        const float up = 1.0f - std::exp (-dt / 0.012f), down = 1.0f - std::exp (-dt / (0.30f - 0.20f * sharp));
        for (int i = 0; i < Features::numBins; ++i)
        {
            const float l = f.spectrum[(size_t) juce::jmax (0, i - 1)], c = f.spectrum[(size_t) i],
                        r = f.spectrum[(size_t) juce::jmin (Features::numBins - 1, i + 1)];
            const float soft = 0.25f * l + 0.5f * c + 0.25f * r;
            const float target = soft + (c - soft) * sharp;
            auto& v = terrainSpec[(size_t) i];
            v += (target - v) * (target > v ? up : down);
        }

        // Schlag (Anschlag oder Impact): harter Ausschlag mit Zacken an der vorderen Kante, der mit den Reihen nach
        // hinten durchläuft. Ohne Schläge (ruhige Musik) bleibt die Landschaft glatt.
        const float hit = juce::jmax (f.kickHit ? 1.0f : 0.0f, f.attack);
        terrainHit *= std::exp (-dt / 0.11f);
        if (hit > terrainHit)
        {
            terrainHit = hit;
            for (auto& j : terrainJag)
                j = 0.15f + 0.85f * rng.nextFloat() * rng.nextFloat() * 2.0f;
        }
        terrainHitPeak = juce::jmax (terrainHitPeak, terrainHit);
        const float boost = 0.2f + 1.3f * sharp;
        const auto withHit = [&] (float strength)
        {
            auto row = terrainSpec;
            for (int i = 0; i < Features::numBins; ++i)
                row[(size_t) i] *= 1.0f + boost * strength * terrainJag[(size_t) i];
            return row;
        };
        terrainFront = withHit (terrainHit);

        terrainScroll += dt * (3.0f + 9.0f * s.speed);
        if (terrainRows.empty())
            terrainRows.push_front (terrainSpec);
        while (terrainScroll >= 1.0f)
        {
            terrainRows.push_front (withHit (terrainHitPeak));
            terrainHitPeak = terrainHit;
            terrainScroll -= 1.0f;
        }
        while (terrainRows.size() > 72)
            terrainRows.pop_back();
    }

    // Spitzen der Balken
    for (size_t i = 0; i < barPeaks.size(); ++i)
    {
        const float v = spectrumAt (f, (float) i / (float) (barPeaks.size() - 1));
        barPeaks[i] = juce::jmax (v, barPeaks[i] - dt * 0.45f);
    }

    // Formen: Kick -> Form aus der Mitte, Höhen -> Funken
    if (s.layerShapes)
    {
        if (f.kickHit && s.kickAmount > 0.01f)
        {
            const int sides[] { 72, 6, 3, 4 };
            kicks.push_back ({ 0.0f, 0.75f + 0.5f * s.kickAmount, rng.nextFloat() * juce::MathConstants<float>::twoPi,
                               juce::jlimit (0.3f, 1.0f, f.low * 1.2f), sides[juce::jlimit (0, 3, s.shape)] });
        }
        if (f.sparkleHit && s.sparkleAmount > 0.01f)
        {
            const int count = 2 + (int) (12.0f * s.sparkleAmount * (0.4f + f.high));
            for (int i = 0; i < count; ++i)
            {
                float x = rng.nextFloat(), y = rng.nextFloat();
                // nicht genau in der Mitte (dort sitzen die Kick-Formen)
                if (std::abs (x - 0.5f) < 0.15f && std::abs (y - 0.5f) < 0.15f)
                    x = x < 0.5f ? x - 0.2f : x + 0.2f;
                sparkles.push_back ({ x, y, 0.0f, 0.3f + 0.45f * rng.nextFloat(), 0.004f + 0.012f * rng.nextFloat(),
                                      rng.nextFloat() * 1.57f, rng.nextFloat() });
            }
        }
    }
    for (auto& k : kicks)    k.age += dt;
    for (auto& sp : sparkles) sp.age += dt;
    kicks.erase (std::remove_if (kicks.begin(), kicks.end(), [] (const KickShape& k) { return k.age >= k.life; }), kicks.end());
    sparkles.erase (std::remove_if (sparkles.begin(), sparkles.end(), [] (const Sparkle& sp) { return sp.age >= sp.life; }), sparkles.end());
    if (sparkles.size() > 400)
        sparkles.erase (sparkles.begin(), sparkles.begin() + (long) (sparkles.size() - 400));
}

//==============================================================================
void SceneRenderer::render (const SceneSettings& s, const Features& f, const WaveStrip& wave, int w, int h)
{
    if (gl->geometry == 0)
        return;

    lastHeight = h;
    glDisable (GL_DEPTH_TEST);
    glDisable (GL_CULL_FACE);
    glEnable (GL_BLEND);
    glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
    glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Bilder nur bei Änderung hochladen
    if (backgroundId != uploadedBackgroundId)
    {
        if (background.isValid())
        {
            gl->uploadTexture (gl->bgTex, background, true);
            gl->bgW = background.getWidth();
            gl->bgH = background.getHeight();
        }
        uploadedBackgroundId = backgroundId;
    }
    if (textKey != uploadedTextKey)
    {
        if (textImage.isValid())
            gl->uploadTexture (gl->textTex, textImage, false);
        uploadedTextKey = textKey;
    }

    // FH Visuals: das Engine-Bild füllt die Fläche (statt Hintergrund und eigenem Bild)
    bool engineFrame = false;
    if (s.layerVisual && s.visual == viewer::visScene)
    {
        if (visPending)
            stepVisuals (s, w, h);
        if (visHasFrame && visuals.width() > 0)
        {
            if (! visUploaded)
            {
                if (gl->visTex == 0)
                    glGenTextures (1, &gl->visTex);
                glBindTexture (GL_TEXTURE_2D, gl->visTex);
                glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
                glPixelStorei (GL_UNPACK_ROW_LENGTH, 0);
                glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, visuals.width(), visuals.height(), 0, GL_BGRA, GL_UNSIGNED_BYTE, visuals.pixels().data());
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                visUploaded = true;
            }
            glBlendFunc (GL_ONE, GL_ZERO);   // deckend, unabhängig vom Alpha der Engine
            gl->drawTexture (gl->visTex, { 0.0f, 0.0f, (float) w, (float) h }, Mat4::ortho (0.0f, (float) w, (float) h, 0.0f), juce::Colours::white, 1.0f);
            glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            engineFrame = true;
        }
    }

    if (! engineFrame)
        drawBackground (s, f, w, h);
    if (s.layerVisual && ! engineFrame)
    {
        switch (s.visual)
        {
            case viewer::visParticles: drawGrains (s, f, w, h); break;
            case viewer::visCloud:     drawCloud (s, f, w, h); break;
            case viewer::visScope:     drawScope (s, w, h); break;
            case viewer::visScene:     break;   // Engine nicht verfügbar: nur der Hintergrund
            case viewer::visRing:      drawRing (s, f, w, h); break;
            case viewer::visTunnel:    drawTunnel (s, f, w, h); break;
            case viewer::visTerrain:   drawTerrain (s, f, w, h); break;
            case viewer::visBars:
            default:                   drawBars (s, f, w, h); break;
        }
    }
    if (s.layerShapes)
        drawShapes (s, f, w, h);
    drawVignette (w, h);
    if (s.layerWave)
        drawWave (s, wave, w, h);
    if (s.layerText && textKey.isNotEmpty())
        drawText (w, h);
    glUseProgram (0);
}

//==============================================================================
void SceneRenderer::drawBackground (const SceneSettings& s, const Features& f, int w, int h)
{
    const auto mvp = Mat4::ortho (0.0f, (float) w, (float) h, 0.0f);
    const float W = (float) w, H = (float) h;

    if (s.layerBg && backgroundId >= 0 && gl->bgTex != 0 && gl->bgW > 0)
    {
        // "cover": Bild füllt das Bild, mittig; Bewegung = langsames Atmen + Stoß beim Kick
        const float scale = juce::jmax (W / (float) gl->bgW, H / (float) gl->bgH)
                          * (1.03f + 0.035f * s.bgMotion * (0.5f + 0.5f * std::sin (bgDrift * 6.0f)) + 0.05f * s.bgMotion * f.kick);
        const float iw = (float) gl->bgW * scale, ih = (float) gl->bgH * scale;
        const float dx = 0.015f * s.bgMotion * W * std::sin (bgDrift * 2.3f);
        const float dy = 0.012f * s.bgMotion * H * std::cos (bgDrift * 1.7f);
        glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl->drawTexture (gl->bgTex, { (W - iw) * 0.5f + dx, (H - ih) * 0.5f + dy, iw, ih }, mvp, juce::Colours::white, 1.0f);

        glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl->use (gl->geometry, mvp);
        gl->rect ({ 0.0f, 0.0f, W, H }, juce::Colours::black, s.bgDim * (1.0f - 0.25f * f.kick * s.bgMotion));
        gl->flush (GL_TRIANGLES);
        return;
    }

    // ohne Bild: dunkler Verlauf aus der Mitte in der Farbe des Verlaufs (leise -> mittel)
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl->use (gl->geometry, mvp);
    const auto c = s.gradient.at (0.15f + 0.35f * f.energy);
    const float cx = W * 0.5f, cy = H * 0.5f, R = std::hypot (W, H) * 0.6f;
    const float centreA = s.layerBg ? 0.22f + 0.2f * f.energy : 0.08f;
    const int n = 48;
    for (int i = 0; i < n; ++i)
    {
        const float a0 = juce::MathConstants<float>::twoPi * (float) i / n, a1 = juce::MathConstants<float>::twoPi * (float) (i + 1) / n;
        gl->vertex (cx, cy, 0.0f, c, centreA);
        gl->vertex (cx + R * std::cos (a0), cy + R * std::sin (a0), 0.0f, c, 0.0f);
        gl->vertex (cx + R * std::cos (a1), cy + R * std::sin (a1), 0.0f, c, 0.0f);
    }
    gl->flush (GL_TRIANGLES);
}

void SceneRenderer::drawCloud (const SceneSettings& s, const Features& f, int w, int h)
{
    const float aspect = (float) w / (float) h;
    const float radius = 3.4f - 0.5f * f.kick * s.intensity;
    const juce::Vector3D<float> eye (radius * std::sin (camAngle), 0.7f * std::sin (camAngle * 0.6f), radius * std::cos (camAngle));
    const auto view = Mat4::lookAt (eye, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f });
    const auto mvp = Mat4::perspective (55.0f, aspect, 0.05f, 50.0f) * view;
    const juce::Vector3D<float> right (view.m[0], view.m[4], view.m[8]), up (view.m[1], view.m[5], view.m[9]);

    glBlendFunc (GL_SRC_ALPHA, GL_ONE);   // additiv: leuchtet
    gl->use (gl->geometry, mvp, 1.8f);

    // Kern in der Mitte
    {
        const float r = 0.35f + 0.6f * f.low * s.intensity + 0.3f * f.kick;
        const auto c = s.gradient.at (0.4f + 0.5f * f.energy);
        const auto p0 = (right * -r) + (up * -r), p1 = (right * r) + (up * -r), p2 = (right * r) + (up * r), p3 = (right * -r) + (up * r);
        gl->vertex (p0.x, p0.y, p0.z, c, 0.35f, -1, -1); gl->vertex (p1.x, p1.y, p1.z, c, 0.35f, 1, -1); gl->vertex (p2.x, p2.y, p2.z, c, 0.35f, 1, 1);
        gl->vertex (p0.x, p0.y, p0.z, c, 0.35f, -1, -1); gl->vertex (p2.x, p2.y, p2.z, c, 0.35f, 1, 1); gl->vertex (p3.x, p3.y, p3.z, c, 0.35f, -1, 1);
    }

    for (const auto& p : particles)
    {
        const float life = p.age / p.life;
        const float a = juce::jmin (1.0f, p.age * 8.0f) * (1.0f - life) * (0.55f + 0.45f * s.intensity);
        const auto c = s.gradient.at (p.t);
        const float r = p.size * (1.0f + 0.6f * f.kick);
        const juce::Vector3D<float> pc (p.x, p.y, p.z);
        const auto rr = right * r, uu = up * r;
        const auto q0 = pc - rr - uu, q1 = pc + rr - uu, q2 = pc + rr + uu, q3 = pc - rr + uu;
        gl->vertex (q0.x, q0.y, q0.z, c, a, -1, -1); gl->vertex (q1.x, q1.y, q1.z, c, a, 1, -1); gl->vertex (q2.x, q2.y, q2.z, c, a, 1, 1);
        gl->vertex (q0.x, q0.y, q0.z, c, a, -1, -1); gl->vertex (q2.x, q2.y, q2.z, c, a, 1, 1); gl->vertex (q3.x, q3.y, q3.z, c, a, -1, 1);
        if (gl->verts.size() > 60000)
            gl->flush (GL_TRIANGLES);
    }
    gl->flush (GL_TRIANGLES);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void SceneRenderer::drawBars (const SceneSettings& s, const Features& f, int w, int h)
{
    const float W = (float) w, H = (float) h;
    const auto mvp = Mat4::ortho (0.0f, W, H, 0.0f);
    const int n = 40 + (int) (s.density * 56.0f);
    const float regionW = W * 0.82f, x0 = (W - regionW) * 0.5f;
    const float slot = regionW / (float) n, bw = slot * 0.62f;
    const float base = H * (s.layerWave && s.wavePos == viewer::posBottom ? 0.66f : 0.72f);
    const float maxH = H * 0.42f * (0.35f + 0.9f * s.intensity);

    // Leuchten hinter den Balken (additiv, weich quer)
    glBlendFunc (GL_SRC_ALPHA, GL_ONE);
    gl->use (gl->geometry, mvp, 1.5f);
    for (int i = 0; i < n; ++i)
    {
        const float v = std::pow (spectrumAt (f, (float) i / (float) (n - 1)), 1.25f);
        const float bh = juce::jmax (2.0f, v * maxH);
        const float cx = x0 + (i + 0.5f) * slot;
        const auto c = s.gradient.at (0.15f + 0.85f * v);
        const float gw = bw * 1.6f;
        gl->quad ({ cx - gw, base - bh - gw * 0.5f }, { cx + gw, base - bh - gw * 0.5f }, { cx + gw, base }, { cx - gw, base },
                  c, 0.22f * v, 0.22f * v, 0.22f * v, 0.22f * v, { -1, 0 }, { 1, 0 }, { 1, 0 }, { -1, 0 });
    }
    gl->flush (GL_TRIANGLES);

    // Balken, Spiegelung, Spitzen
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl->use (gl->geometry, mvp, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const float pos = (float) i / (float) (n - 1);
        const float v = std::pow (spectrumAt (f, pos), 1.25f);
        const float bh = juce::jmax (2.0f, v * maxH);
        const float cx = x0 + (i + 0.5f) * slot;
        const auto top = s.gradient.at (0.15f + 0.85f * v), bottom = s.gradient.at (0.1f + 0.3f * v);
        // senkrechter Verlauf: Farbe je Ecke
        gl->vertex (cx - bw * 0.5f, base - bh, 0, top, 0.95f);
        gl->vertex (cx + bw * 0.5f, base - bh, 0, top, 0.95f);
        gl->vertex (cx + bw * 0.5f, base, 0, bottom, 0.95f);
        gl->vertex (cx - bw * 0.5f, base - bh, 0, top, 0.95f);
        gl->vertex (cx + bw * 0.5f, base, 0, bottom, 0.95f);
        gl->vertex (cx - bw * 0.5f, base, 0, bottom, 0.95f);
        // Spiegelung
        const float rh = bh * 0.35f;
        gl->quad ({ cx - bw * 0.5f, base + 3.0f }, { cx + bw * 0.5f, base + 3.0f }, { cx + bw * 0.5f, base + 3.0f + rh }, { cx - bw * 0.5f, base + 3.0f + rh },
                  bottom, 0.22f, 0.22f, 0.0f, 0.0f);
        // Spitze
        const size_t pi = (size_t) juce::roundToInt (pos * (float) (barPeaks.size() - 1));
        const float ph = std::pow (barPeaks[pi], 1.25f) * maxH;
        gl->rect ({ cx - bw * 0.5f, base - ph - 4.0f - H * 0.004f, bw, H * 0.004f }, s.gradient.at (0.3f + 0.7f * barPeaks[pi]), 0.85f);
    }
    gl->flush (GL_TRIANGLES);
}

void SceneRenderer::drawRing (const SceneSettings& s, const Features& f, int w, int h)
{
    const float W = (float) w, H = (float) h;
    const auto mvp = Mat4::ortho (0.0f, W, H, 0.0f);
    const float cx = W * 0.5f, cy = H * (s.layerWave && s.wavePos == viewer::posBottom ? 0.44f : 0.5f);
    const float R = H * 0.17f * (1.0f + 0.16f * f.kick * (0.3f + s.intensity));
    const int n = 72 + (int) (s.density * 72.0f);
    const float maxL = H * 0.2f * (0.4f + s.intensity);

    glBlendFunc (GL_SRC_ALPHA, GL_ONE);
    gl->use (gl->geometry, mvp, 1.6f);
    // innere Scheibe: Licht nach Bass
    gl->glowDot (cx, cy, R * 1.25f, s.gradient.at (0.35f + 0.6f * f.low), 0.18f + 0.35f * f.low * s.intensity);
    for (int i = 0; i < n; ++i)
    {
        const float u = (float) i / (float) n;
        const float m = u < 0.5f ? u * 2.0f : (1.0f - u) * 2.0f;   // gespiegelt: tief oben, hoch unten
        const float v = std::pow (spectrumAt (f, m), 1.2f);
        const float a = ringRotation + u * juce::MathConstants<float>::twoPi;
        const float len = juce::jmax (H * 0.004f, v * maxL);
        const float bw = juce::MathConstants<float>::twoPi * R / (float) n * 0.55f;
        const juce::Point<float> dir (std::sin (a), -std::cos (a)), nrm (dir.y, -dir.x);
        const auto p = juce::Point<float> (cx, cy) + dir * R;
        const auto c = s.gradient.at (0.2f + 0.8f * v);
        // Leuchten
        const float gw = bw * 1.8f;
        gl->quad (p - nrm * gw, p + nrm * gw, p + nrm * gw + dir * (len + gw), p - nrm * gw + dir * (len + gw), c,
                  0.25f * v, 0.25f * v, 0.25f * v, 0.25f * v, { -1, 0 }, { 1, 0 }, { 1, 0 }, { -1, 0 });
    }
    gl->flush (GL_TRIANGLES);

    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl->use (gl->geometry, mvp, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const float u = (float) i / (float) n;
        const float m = u < 0.5f ? u * 2.0f : (1.0f - u) * 2.0f;
        const float v = std::pow (spectrumAt (f, m), 1.2f);
        const float a = ringRotation + u * juce::MathConstants<float>::twoPi;
        const float len = juce::jmax (H * 0.004f, v * maxL);
        const float bw = juce::MathConstants<float>::twoPi * R / (float) n * 0.5f;
        const juce::Point<float> dir (std::sin (a), -std::cos (a)), nrm (dir.y, -dir.x);
        const auto p = juce::Point<float> (cx, cy) + dir * (R + H * 0.006f);
        const auto c = s.gradient.at (0.2f + 0.8f * v);
        gl->quad (p - nrm * bw * 0.5f, p + nrm * bw * 0.5f, p + nrm * bw * 0.5f + dir * len, p - nrm * bw * 0.5f + dir * len, c,
                  0.95f, 0.95f, 0.95f, 0.95f);
    }
    // Kreislinie
    gl->flush (GL_TRIANGLES);
    gl->use (gl->geometry, mvp, 0.7f);
    gl->ring (cx, cy, R, H * 0.006f, 96, 0.0f, s.gradient.at (0.5f + 0.5f * f.energy), 0.85f);
    gl->flush (GL_TRIANGLES);
}

void SceneRenderer::drawTunnel (const SceneSettings& s, const Features& f, int w, int h)
{
    const float W = (float) w, H = (float) h, aspect = W / H;
    const auto mvp = Mat4::ortho (0.0f, W, H, 0.0f);
    glBlendFunc (GL_ONE, GL_ONE);   // additiv über den Hintergrund
    glUseProgram (gl->tunnel);
    glUniformMatrix4fv (glGetUniformLocation (gl->tunnel, "uMvp"), 1, GL_FALSE, mvp.m);
    glUniform1f (glGetUniformLocation (gl->tunnel, "uTime"), (float) travel);
    glUniform1f (glGetUniformLocation (gl->tunnel, "uLow"), f.low);
    glUniform1f (glGetUniformLocation (gl->tunnel, "uMid"), f.mid);
    glUniform1f (glGetUniformLocation (gl->tunnel, "uHigh"), f.high);
    glUniform1f (glGetUniformLocation (gl->tunnel, "uKick"), f.kick);
    glUniform1f (glGetUniformLocation (gl->tunnel, "uIntensity"), s.intensity);
    const auto setC = [&] (const char* name, juce::Colour c)
    {
        glUniform3f (glGetUniformLocation (gl->tunnel, name), c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue());
    };
    setC ("uC0", s.gradient.at (0.12f));
    setC ("uC1", s.gradient.at (0.55f));
    setC ("uC2", s.gradient.at (1.0f));
    float spec[16];
    for (int i = 0; i < 16; ++i)
        spec[i] = spectrumAt (f, (float) i / 15.0f);
    glUniform1fv (glGetUniformLocation (gl->tunnel, "uSpec"), 16, spec);
    gl->quad ({ 0, 0 }, { W, 0 }, { W, H }, { 0, H }, juce::Colours::white, 1, 1, 1, 1,
              { -aspect, 1.0f }, { aspect, 1.0f }, { aspect, -1.0f }, { -aspect, -1.0f });
    gl->flush (GL_TRIANGLES);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void SceneRenderer::drawTerrain (const SceneSettings& s, const Features& f, int w, int h)
{
    const float W = (float) w, H = (float) h, aspect = W / H;

    // Sonne am Horizont (2D), Streifen in der unteren Hälfte
    {
        const auto mvp2 = Mat4::ortho (0.0f, W, H, 0.0f);
        const float cx = W * 0.5f, cy = H * 0.43f, R = H * 0.2f * (1.0f + 0.05f * f.kick * s.intensity);
        glBlendFunc (GL_SRC_ALPHA, GL_ONE);
        gl->use (gl->geometry, mvp2, 2.0f);
        gl->glowDot (cx, cy, R * 2.2f, s.gradient.at (0.8f), 0.25f + 0.25f * f.low);
        gl->flush (GL_TRIANGLES);
        glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl->use (gl->geometry, mvp2, 1.0f);
        const int bands = 48;
        for (int b = 0; b < bands; ++b)
        {
            const float y0 = cy - R + 2.0f * R * (float) b / bands, y1 = cy - R + 2.0f * R * (float) (b + 1) / bands;
            const float ym = 0.5f * (y0 + y1) - cy;
            if (ym > 0.0f)
            {
                // Lücken wachsen nach unten
                const float phase = std::fmod ((ym / R) * 7.0f + (float) travel * 0.6f, 1.0f);
                if (phase < (ym / R) * 0.55f)
                    continue;
            }
            const float half = std::sqrt (juce::jmax (0.0f, R * R - ym * ym));
            const auto ct = s.gradient.at (1.0f - 0.55f * (float) b / bands);
            gl->rect ({ cx - half, y0, 2.0f * half, y1 - y0 + 0.5f }, ct, 0.95f);
        }
        gl->flush (GL_TRIANGLES);
    }

    // Gitter 3D. Reihe 0 = vordere Kante (aktuelles Spektrum) knapp vor der Kamera unterhalb des Bildes, die
    // abgelegten Reihen wandern nach hinten. Höhe: weich begrenzt, wächst erst mit etwas Abstand zur Kamera
    // (nichts ragt in die Near-Plane), hinten läuft alles in den Nebel aus (kein harter Rand am Horizont).
    const float camY = 1.15f + 0.1f * f.kick * s.intensity;
    const auto mvp = Mat4::perspective (62.0f, aspect, 0.1f, 60.0f)
                   * Mat4::lookAt ({ 0.0f, camY, 2.6f }, { 0.0f, 0.55f, -12.0f }, { 0.0f, 1.0f, 0.0f });
    const int cols = 61;
    const int stored = (int) terrainRows.size();
    if (stored < 2)
        return;
    const int rows = stored + 1;
    const float xSpan = 7.0f, rowSpacing = 0.4f, z0 = 2.3f;
    const float depth = (float) (stored - 1) * rowSpacing;
    const float amp = 1.9f * (0.35f + s.intensity);

    std::vector<juce::Vector3D<float>> grid ((size_t) (cols * rows));
    std::vector<float> value ((size_t) (cols * rows)), fogRow ((size_t) rows);
    for (int r = 0; r < rows; ++r)
    {
        const auto& row = r == 0 ? terrainFront : terrainRows[(size_t) (r - 1)];
        const float dist = r == 0 ? 0.0f : ((float) (r - 1) + terrainScroll) * rowSpacing;
        const float nearFade = smooth (0.0f, 2.6f, dist);
        fogRow[(size_t) r] = 1.0f - smooth (0.45f, 1.0f, dist / depth);
        for (int c = 0; c < cols; ++c)
        {
            const float x = -xSpan + 2.0f * xSpan * (float) c / (float) (cols - 1);
            const float ax = std::abs (x) / xSpan;
            // Bass außen (hohe Berge am Rand), Höhen zur Mitte: freie Sicht auf die Sonne
            const float fx = juce::jlimit (0.0f, 1.0f, (1.0f - ax) * 0.9f) * (Features::numBins - 1);
            const int i0 = (int) fx, i1 = juce::jmin (Features::numBins - 1, i0 + 1);
            float v = row[(size_t) i0] + (row[(size_t) i1] - row[(size_t) i0]) * (fx - (float) i0);
            v = 1.6f * (1.0f - std::exp (-1.5f * std::pow (v, 1.3f)));  // weich begrenzt; Schläge dürfen darüber hinaus
            v *= smooth (0.08f, 0.4f, ax);                             // freie Bahn in der Mitte
            grid[(size_t) (r * cols + c)] = { x, v * amp * nearFade, z0 - dist };
            value[(size_t) (r * cols + c)] = juce::jmin (1.0f, v);
        }
    }

    glEnable (GL_DEPTH_TEST);
    glDepthFunc (GL_LEQUAL);
    glClear (GL_DEPTH_BUFFER_BIT);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl->use (gl->geometry, mvp, 1.0f);

    // Flächen (dunkel, verdecken hintere Linien); per Polygon-Offset hinter den Linien -> kein Z-Fighting
    glEnable (GL_POLYGON_OFFSET_FILL);
    glPolygonOffset (1.5f, 2.0f);
    const auto fill = s.gradient.quiet().interpolatedWith (juce::Colours::black, 0.84f);
    for (int r = 0; r + 1 < rows; ++r)
        for (int c = 0; c + 1 < cols; ++c)
        {
            const int ia = r * cols + c, ib = ia + 1, ic = (r + 1) * cols + c + 1, id = (r + 1) * cols + c;
            const float fa = juce::jmin (1.0f, fogRow[(size_t) r] * 4.0f), fb = juce::jmin (1.0f, fogRow[(size_t) r + 1] * 4.0f);
            const std::pair<int, float> tri[] { { ia, fa }, { ib, fa }, { ic, fb }, { ia, fa }, { ic, fb }, { id, fb } };
            for (auto& [i, a] : tri)
                gl->vertex (grid[(size_t) i].x, grid[(size_t) i].y, grid[(size_t) i].z, fill, a);
        }
    gl->flush (GL_TRIANGLES);
    glDisable (GL_POLYGON_OFFSET_FILL);

    // Linien (in Lautheitsfarbe, Nebel nach hinten)
    glLineWidth (juce::jlimit (1.0f, 3.0f, H / 540.0f));
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
        {
            const int i = r * cols + c;
            const auto& p = grid[(size_t) i];
            const auto col = s.gradient.at (0.2f + 0.8f * value[(size_t) i]);
            const float fog = fogRow[(size_t) r];
            if (c + 1 < cols)
            {
                const auto& q = grid[(size_t) i + 1];
                gl->vertex (p.x, p.y, p.z, col, fog);
                gl->vertex (q.x, q.y, q.z, s.gradient.at (0.2f + 0.8f * value[(size_t) i + 1]), fog);
            }
            if (r + 1 < rows)
            {
                const auto& q = grid[(size_t) (i + cols)];
                gl->vertex (p.x, p.y, p.z, col, fog);
                gl->vertex (q.x, q.y, q.z, s.gradient.at (0.2f + 0.8f * value[(size_t) (i + cols)]), fogRow[(size_t) r + 1]);
            }
        }
    gl->flush (GL_LINES);
    glLineWidth (1.0f);
    glDisable (GL_DEPTH_TEST);
}

//==============================================================================
// Partikel wie Reis auf einem Lautsprecher: Körner liegen auf einer Platte, Bass und Kicks werfen sie hoch (stärker,
// wo die Platte stark schwingt), Schwerkraft holt sie zurück, sie prallen ab und streuen. Die Platte schwingt in
// einem Chladni-Muster, dessen Ordnung aus der lautesten tiefen Frequenz kommt; die Körner wandern dabei zu den
// Knotenlinien (dort ruht die Platte) - bei kräftigem Bass entstehen kurz Ringe und Linien. Höhen lassen sie zittern.

float SceneRenderer::plateField (float x, float z) const
{
    const float pi = juce::MathConstants<float>::pi;
    const float u = (x + 1.0f) * 0.5f, v = (z + 1.0f) * 0.5f;
    return 0.5f * (std::cos (modeN * pi * u) * std::cos (modeM * pi * v) - std::cos (modeM * pi * u) * std::cos (modeN * pi * v));
}

void SceneRenderer::advanceGrains (const SceneSettings& s, const Features& f, float dt)
{
    const auto target = (size_t) (1200.0f + 7800.0f * s.density);
    while (grains.size() < target)
        grains.push_back ({ rng.nextFloat() * 2.0f - 1.0f, rng.nextFloat() * 2.0f - 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, rng.nextFloat(), true });
    if (grains.size() > target)
        grains.resize (target);

    // Muster: bei jedem Kick aus der lautesten tiefen Frequenz (30 Hz .. ~400 Hz)
    if (f.kickHit)
    {
        int best = 0;
        for (int i = 1; i < 26; ++i)
            if (f.spectrum[(size_t) i] > f.spectrum[(size_t) best])
                best = i;
        const int modes[][2] { { 1, 2 }, { 1, 3 }, { 2, 3 }, { 1, 4 }, { 2, 4 }, { 3, 4 }, { 2, 5 }, { 3, 5 }, { 4, 5 }, { 3, 6 } };
        const auto& m = modes[juce::jlimit (0, 9, best * 10 / 26)];
        modeN = (float) m[0];
        modeM = (float) m[1];
    }
    plateGlow = juce::jmax (plateGlow * std::exp (-dt / 0.25f), f.kickHit ? 1.0f : f.attack);

    const float jumpV = 0.9f + 4.2f * s.jump;                 // Startgeschwindigkeit nach oben
    const float g = 4.0f + 24.0f * s.gravity;
    const float drive = f.low * (0.3f + s.intensity);         // Dauerschwingung der Platte
    // Schlag: jeder Anschlag wirft sofort (im selben Bild, ungeglättet), ein erkannter Impact am stärksten
    const float kick = juce::jmax (f.kickHit ? 0.55f + 0.45f * f.low : 0.0f, f.attack);
    const auto rnd = [this] { return rng.nextFloat() * 2.0f - 1.0f; };

    for (auto& p : grains)
    {
        if (p.resting)
        {
            const float a = std::abs (plateField (p.x, p.z));
            float vy = 0.0f, push = 0.0f;
            if (kick > 0.0f)
            {
                vy = jumpV * kick * (0.22f + a) * (0.75f + 0.5f * rng.nextFloat());
                push = 0.9f * kick;
            }
            else if (rng.nextFloat() < dt * 16.0f * drive * a)
            {
                vy = jumpV * 0.4f * drive * (0.3f + a) * (0.7f + 0.6f * rng.nextFloat());
                push = 0.45f * drive;
            }
            else if (rng.nextFloat() < dt * 22.0f * f.high)
            {
                // Höhen: feines Zittern
                vy = 0.22f + 0.5f * f.high * rng.nextFloat();
                p.vx = 0.12f * f.high * rnd();
                p.vz = 0.12f * f.high * rnd();
            }
            if (vy > 0.0f)
            {
                if (push > 0.0f)
                {
                    // weg von den Bäuchen, hin zu den Knotenlinien (Gefälle von |A|)
                    const float e = 0.02f;
                    const float gx = (std::abs (plateField (p.x + e, p.z)) - std::abs (plateField (p.x - e, p.z))) / (2.0f * e);
                    const float gz = (std::abs (plateField (p.x, p.z + e)) - std::abs (plateField (p.x, p.z - e))) / (2.0f * e);
                    p.vx = -gx * 0.06f * push + 0.22f * push * rnd();
                    p.vz = -gz * 0.06f * push + 0.22f * push * rnd();
                }
                p.vy = vy;
                p.resting = false;
            }
            continue;
        }
        if (kick > 0.0f && p.y < 0.35f)
        {
            // schon in der Luft, aber noch nah an der Platte: bekommt den Stoß auch ab
            p.vy += jumpV * 0.35f * kick * (0.5f + 0.5f * rng.nextFloat());
            p.vx += 0.25f * kick * rnd();
            p.vz += 0.25f * kick * rnd();
        }
        p.vy -= g * dt;
        p.x += p.vx * dt;
        p.z += p.vz * dt;
        p.y += p.vy * dt;
        if (std::abs (p.x) > 1.0f) { p.x = juce::jlimit (-1.0f, 1.0f, p.x); p.vx = -0.5f * p.vx; }
        if (std::abs (p.z) > 1.0f) { p.z = juce::jlimit (-1.0f, 1.0f, p.z); p.vz = -0.5f * p.vz; }
        if (p.y <= 0.0f && p.vy < 0.0f)
        {
            p.y = 0.0f;
            p.vy = -0.36f * p.vy;                          // prallt leicht ab
            p.vx = 0.55f * p.vx + 0.14f * rnd();           // und streut
            p.vz = 0.55f * p.vz + 0.14f * rnd();
            if (p.vy < 0.3f)
            {
                p.vx = p.vy = p.vz = 0.0f;
                p.resting = true;
            }
        }
    }
}

void SceneRenderer::drawGrains (const SceneSettings& s, const Features& f, int w, int h)
{
    const float aspect = (float) w / (float) h;
    const float ang = camAngle * 0.5f;
    const juce::Vector3D<float> eye (3.0f * std::sin (ang), 1.75f + 0.08f * f.kick, 3.0f * std::cos (ang));
    const auto view = Mat4::lookAt (eye, { 0.0f, 0.12f, 0.0f }, { 0.0f, 1.0f, 0.0f });
    const auto mvp = Mat4::perspective (40.0f, aspect, 0.1f, 30.0f) * view;
    const juce::Vector3D<float> right (view.m[0], view.m[4], view.m[8]), up (view.m[1], view.m[5], view.m[9]);
    const float px = 1.2f;   // Platte etwas größer als das Feld der Körner

    // Platte: dunkle Fläche, Rand leuchtet mit dem Bass
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl->use (gl->geometry, mvp, 1.0f);
    const auto plate = s.gradient.quiet().interpolatedWith (juce::Colours::black, 0.86f);
    const juce::Vector3D<float> c0 (-px, -0.01f, -px), c1 (px, -0.01f, -px), c2 (px, -0.01f, px), c3 (-px, -0.01f, px);
    for (auto* p : { &c0, &c1, &c2, &c0, &c2, &c3 })
        gl->vertex (p->x, p->y, p->z, plate, 0.88f);
    gl->flush (GL_TRIANGLES);

    glBlendFunc (GL_SRC_ALPHA, GL_ONE);
    glLineWidth (juce::jlimit (1.0f, 3.0f, (float) h / 540.0f));
    const auto rim = s.gradient.at (0.45f + 0.5f * f.low);
    const float rimA = 0.35f + 0.55f * plateGlow;
    const juce::Vector3D<float>* corners[] { &c0, &c1, &c2, &c3 };
    for (int i = 0; i < 4; ++i)
    {
        const auto& a = *corners[i];
        const auto& b = *corners[(i + 1) % 4];
        gl->vertex (a.x, 0.0f, a.z, rim, rimA);
        gl->vertex (b.x, 0.0f, b.z, rim, rimA);
    }
    gl->flush (GL_LINES);
    glLineWidth (1.0f);

    // Körner: ruhend in der leisen Farbe, im Flug nach Höhe eingefärbt
    gl->use (gl->geometry, mvp, 1.4f);
    const float base = 0.0135f * (1.25f - 0.35f * s.density);
    for (const auto& p : grains)
    {
        const float lift = juce::jlimit (0.0f, 1.0f, p.y * 2.2f);
        const auto col = s.gradient.at (p.resting ? 0.12f + 0.2f * p.tone : 0.3f + 0.7f * lift);
        const float a = p.resting ? 0.75f : 0.95f;
        const float r = base * (1.0f + 0.9f * lift);
        const juce::Vector3D<float> pc (p.x, p.y + r, p.z);
        const auto rr = right * r, uu = up * r;
        const auto q0 = pc - rr - uu, q1 = pc + rr - uu, q2 = pc + rr + uu, q3 = pc - rr + uu;
        gl->vertex (q0.x, q0.y, q0.z, col, a, -1, -1); gl->vertex (q1.x, q1.y, q1.z, col, a, 1, -1); gl->vertex (q2.x, q2.y, q2.z, col, a, 1, 1);
        gl->vertex (q0.x, q0.y, q0.z, col, a, -1, -1); gl->vertex (q2.x, q2.y, q2.z, col, a, 1, 1); gl->vertex (q3.x, q3.y, q3.z, col, a, -1, 1);
        if (gl->verts.size() > 60000)
            gl->flush (GL_TRIANGLES);
    }
    gl->flush (GL_TRIANGLES);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void SceneRenderer::drawShapes (const SceneSettings& s, const Features& f, int w, int h)
{
    const float W = (float) w, H = (float) h;
    const auto mvp = Mat4::ortho (0.0f, W, H, 0.0f);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE);
    gl->use (gl->geometry, mvp, 1.2f);
    const float cx = W * 0.5f, cy = H * (s.layerWave && s.wavePos == viewer::posBottom ? 0.45f : 0.5f);
    for (const auto& k : kicks)
    {
        const float t = k.age / k.life;
        const float r = H * (0.1f + 0.42f * std::pow (t, 0.65f)) * (0.7f + 0.5f * k.strength);
        const float width = H * (0.004f + 0.02f * (1.0f - t)) * (0.6f + 0.6f * s.kickAmount);
        const float a = std::pow (1.0f - t, 1.6f) * (0.35f + 0.65f * s.kickAmount);
        const auto c = s.gradient.at (0.55f + 0.45f * k.strength);
        gl->ring (cx, cy, r, width * 3.0f, k.sides, k.rot + t * 0.6f, c, a * 0.35f);
        gl->ring (cx, cy, r, width, k.sides, k.rot + t * 0.6f, c, a);
    }
    for (const auto& sp : sparkles)
    {
        const float t = sp.age / sp.life;
        const float a = std::sin (t * juce::MathConstants<float>::pi) * (0.5f + 0.5f * s.sparkleAmount);
        const auto c = s.gradient.at (0.7f + 0.3f * sp.t).interpolatedWith (juce::Colours::white, 0.45f);
        const float x = sp.x * W, y = sp.y * H, r = sp.size * H * (1.0f + 0.5f * f.sparkle);
        gl->glowDot (x, y, r * 2.2f, c, a * 0.5f);
        // Stern: zwei schmale Streifen
        for (int k = 0; k < 2; ++k)
        {
            const float ang = sp.rot + (float) k * 1.5708f;
            const juce::Point<float> d (std::cos (ang), std::sin (ang)), n (-d.y, d.x);
            const float len = r * 4.0f, thick = r * 0.35f;
            const juce::Point<float> p (x, y);
            gl->quad (p - d * len - n * thick, p + d * len - n * thick, p + d * len + n * thick, p - d * len + n * thick, c, a, a, a, a,
                      { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 });
        }
    }
    gl->flush (GL_TRIANGLES);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void SceneRenderer::drawVignette (int w, int h)
{
    const float W = (float) w, H = (float) h;
    const auto mvp = Mat4::ortho (0.0f, W, H, 0.0f);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl->use (gl->geometry, mvp, 1.0f);
    const float cx = W * 0.5f, cy = H * 0.5f, d = std::hypot (W, H) * 0.5f;
    const float r0 = d * 0.55f, r1 = d * 1.02f;
    const int n = 64;
    for (int i = 0; i < n; ++i)
    {
        const float a0 = juce::MathConstants<float>::twoPi * (float) i / n, a1 = juce::MathConstants<float>::twoPi * (float) (i + 1) / n;
        const juce::Point<float> p0 (cx + r0 * std::cos (a0), cy + r0 * std::sin (a0)), p1 (cx + r0 * std::cos (a1), cy + r0 * std::sin (a1));
        const juce::Point<float> q0 (cx + r1 * std::cos (a0), cy + r1 * std::sin (a0)), q1 (cx + r1 * std::cos (a1), cy + r1 * std::sin (a1));
        gl->quad (p0, p1, q1, q0, juce::Colours::black, 0.0f, 0.0f, 0.55f, 0.55f);
    }
    gl->flush (GL_TRIANGLES);
}

void SceneRenderer::drawWave (const SceneSettings& s, const WaveStrip& wave, int w, int h)
{
    if (wave.columns.empty())
        return;
    const float W = (float) w, H = (float) h;
    const auto mvp = Mat4::ortho (0.0f, W, H, 0.0f);
    const auto box = scene::waveBox (s, W, H);
    const float x0 = box.x0, x1 = box.x1, half = box.half, yc = box.yc;
    const int n = (int) wave.columns.size();
    const float slot = (x1 - x0) / (float) n, bw = juce::jmax (1.0f, slot * 0.72f);
    const bool track = wave.progress >= 0.0f;
    const float px = x0 + (x1 - x0) * juce::jlimit (0.0f, 1.0f, wave.progress);

    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl->use (gl->geometry, mvp, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const auto& c = wave.columns[(size_t) i];
        const float amp = juce::jmin (1.0f, juce::jmax (std::abs (c.hi), std::abs (c.lo)) * 1.25f);
        const float a = juce::jmax (1.5f, amp * half), core = juce::jmax (1.0f, juce::jmin (1.0f, c.rms * 1.8f) * half);
        const float x = x0 + (float) i * slot + (slot - bw) * 0.5f;
        const auto col = loudness::colourForRms (s.gradient, c.rms, s.floorDb);
        const float alpha = (track && x > px) ? 0.32f : 0.95f;
        gl->rect ({ x, yc - a, bw, 2.0f * a }, col, alpha * 0.5f);
        gl->rect ({ x, yc - core, bw, 2.0f * core }, col, alpha);
    }
    gl->flush (GL_TRIANGLES);

    if (track)
    {
        glBlendFunc (GL_SRC_ALPHA, GL_ONE);
        gl->use (gl->geometry, mvp, 1.5f);
        const float lw = juce::jmax (1.5f, H * 0.003f);
        gl->quad ({ px - lw * 4.0f, yc - half * 1.15f }, { px + lw * 4.0f, yc - half * 1.15f }, { px + lw * 4.0f, yc + half * 1.15f },
                  { px - lw * 4.0f, yc + half * 1.15f }, juce::Colours::white, 0.5f, 0.5f, 0.5f, 0.5f,
                  { -1, 0 }, { 1, 0 }, { 1, 0 }, { -1, 0 });
        gl->flush (GL_TRIANGLES);
        glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl->use (gl->geometry, mvp, 1.0f);
        gl->rect ({ px - lw * 0.5f, yc - half * 1.15f, lw, half * 2.3f }, juce::Colours::white, 0.95f);
        gl->flush (GL_TRIANGLES);
    }
}

void SceneRenderer::drawText (int w, int h)
{
    if (gl->textTex == 0)
        return;
    const auto mvp = Mat4::ortho (0.0f, (float) w, (float) h, 0.0f);
    glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   // vormultipliziert
    gl->drawTexture (gl->textTex, { 0.0f, 0.0f, (float) w, (float) h }, mvp, juce::Colours::white, 1.0f);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

// Oszilloskop-Bild (5:4) mittig, dahinter eine dunkle Scheibe wie der Schirm der Röhre.
void SceneRenderer::drawScope (const SceneSettings& s, int w, int h)
{
    if (! scopeOk)
        return;
    const float W = (float) w, H = (float) h;
    const bool waveBelow = s.layerWave && s.wavePos == viewer::posBottom;
    const float bh = H * (waveBelow ? 0.62f : 0.84f), bw = bh * ScopeRenderer::aspect;
    const float cx = W * 0.5f, cy = H * (waveBelow ? 0.36f : 0.5f);
    const juce::Rectangle<float> box (cx - bw * 0.5f, cy - bh * 0.5f, bw, bh);

    const auto mvp = Mat4::ortho (0.0f, W, H, 0.0f);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl->use (gl->geometry, mvp, 1.0f);
    gl->rect (box, juce::Colours::black, 0.55f);
    gl->flush (GL_TRIANGLES);

    const auto clipX = [W] (float x) { return x / W * 2.0f - 1.0f; };
    const auto clipY = [H] (float y) { return 1.0f - y / H * 2.0f; };
    scope.draw (clipX (box.getX()), clipY (box.getBottom()), clipX (box.getRight()), clipY (box.getY()), scopeParams,
                0.55f + 0.75f * s.intensity);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
