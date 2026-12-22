#pragma once

// FH Viewer: Shader für das nachgezeichnete Oszilloskop-Bild (FH Scope Link, kit/FhScopeLink.h). GLSL 1.20.

namespace shaders
{
    // Strahl-Segment: Gauß-Linie in geschlossener Form (wie segmentLight() im Header, erf angenähert).
    // aLocal = (t entlang, d quer, L Länge) in x-Einheiten, aEnergy = (Nachleuchten, frische Spur).
    inline const char* scopeBeamVertex = R"(
#version 120
attribute vec2 aPos;
attribute vec3 aLocal;
attribute vec2 aEnergy;
varying vec3 vLocal;
varying vec2 vEnergy;
void main()
{
    vLocal = aLocal;
    vEnergy = aEnergy;
    gl_Position = vec4 (aPos, 0.0, 1.0);
}
)";

    inline const char* scopeBeamFragment = R"(
#version 120
varying vec3 vLocal;
varying vec2 vEnergy;
uniform float uSigma;
float erfApprox (float x)
{
    float s = sign (x);
    x = abs (x);
    float t = 1.0 / (1.0 + 0.3275911 * x);
    float y = 1.0 - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * exp (-x * x);
    return s * y;
}
void main()
{
    float t = vLocal.x;
    float d = vLocal.y;
    float L = max (vLocal.z, 0.000001);
    float s = uSigma;
    float along = erfApprox ((L - t) * 0.70710678 / s) + erfApprox (t * 0.70710678 / s);
    float e = exp (-d * d / (2.0 * s * s)) * along / (2.0 * max (L, s)) * (0.004 / s);
    gl_FragColor = vec4 (vEnergy.x * e, vEnergy.y * e, 0.0, 1.0);
}
)";

    // Vollflächig eine Farbe (Abklingen: multiplikativ geblendet).
    inline const char* scopeFlatVertex = R"(
#version 120
attribute vec2 aPos;
attribute vec3 aLocal;
varying vec2 vUv;
void main()
{
    vUv = aLocal.xy;
    gl_Position = vec4 (aPos, 0.0, 1.0);
}
)";

    inline const char* scopeFlatFragment = R"(
#version 120
uniform vec4 uColour;
void main()
{
    gl_FragColor = uColour;
}
)";

    // Glow: getrennter Gauß (erst waagrecht, dann senkrecht) in zwei Stufen. R = schmaler Gauß des begrenzten
    // Linienlichts L, G = breiterer Hof von L^3 (nur um helle Stellen: langsamer Strahl, Kreuzungen).
    // uFromAccum = 1: Quelle ist der Leuchtpuffer (R Nachleuchten, G aktuelles Bild), sonst das Zwischenbild.
    inline const char* scopeBlurFragment = R"(
#version 120
varying vec2 vUv;
uniform sampler2D uTex;
uniform vec2 uStep;
uniform float uSigma;
uniform float uSigmaWide;
uniform float uFromAccum;
float tone (float v) { v *= 0.6; return v / (1.0 + v); }
vec2 lightAt (vec2 uv)
{
    vec2 a = texture2D (uTex, uv).rg;
    if (uFromAccum > 0.5)
    {
        float l = min (1.0, 0.55 * tone (a.r) + tone (a.g));
        return vec2 (l, l * l * l);
    }
    return a;
}
void main()
{
    vec2 sum = vec2 (0.0);
    vec2 wsum = vec2 (0.0);
    for (int i = -40; i <= 40; ++i)
    {
        float x = float (i);
        float inside = step (abs (x), 3.0 * uSigmaWide + 0.5);
        vec2 w = vec2 (exp (-x * x / (2.0 * uSigma * uSigma)), exp (-x * x / (2.0 * uSigmaWide * uSigmaWide))) * inside;
        sum += w * lightAt (vUv + uStep * x);
        wsum += w;
    }
    gl_FragColor = vec4 (sum / wsum, 0.0, 1.0);
}
)";

    // Anzeige: weiches Knie (tone), aktuelles Bild voll, älteres Nachleuchten gedämpft, weißer Kern, Glow aus
    // schmalem Gauß und breiterem Hof um helle Stellen, Raster 10 x 8.
    inline const char* scopeShowFragment = R"(
#version 120
varying vec2 vUv;
uniform sampler2D uTex;
uniform sampler2D uGlowTex;
uniform vec3 uGlow;
uniform vec3 uTrace;
uniform float uGraticule;
uniform float uAlpha;
uniform float uHalo;
float tone (float v) { v *= 0.6; return v / (1.0 + v); }
void main()
{
    vec2 a = texture2D (uTex, vUv).rg;
    float slow = tone (a.r);
    float flash = tone (a.g);
    // Kontrastkurve gegen dicke Linien (die Ränder des Strahls bleiben dunkel)
    float core = pow (slow, 1.3);
    float coreF = pow (flash, 1.3);
    float light = min (1.0, 0.55 * slow + flash);
    float white = smoothstep (0.45, 1.0, light);
    vec2 halo = texture2D (uGlowTex, vUv).rg;
    vec3 fresh = mix (uGlow, uTrace, 0.35);
    vec3 c = uGlow * 0.55 * core + fresh * coreF + uGlow * uHalo * (0.8 * halo.r + 2.2 * halo.g) + vec3 (0.6 * white * white);

    // Raster: Bild zeigt x -1.1..1.1 und y -1.1..1.1 (y in Rasterhöhen), Linien alle 0.2 / 0.25
    vec2 p = (vUv * 2.0 - 1.0) * 1.1;
    vec2 g = vec2 (p.x / 0.2, p.y / 0.25);
    vec2 line = abs (fract (g + 0.5) - 0.5) / fwidth (g);
    float grid = (1.0 - min (min (line.x, line.y), 1.0)) * step (abs (p.x), 1.004) * step (abs (p.y), 1.004);
    c += uGlow * grid * 0.22 * min (1.0, 2.5 * uGraticule);
    gl_FragColor = vec4 (c * uAlpha, 1.0);
}
)";
}
