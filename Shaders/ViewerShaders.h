#pragma once

// FH Viewer: GLSL-Quelltexte (GLSL 1.20, läuft auf jedem Treiber mit OpenGL 2.1+ im Kompatibilitätsprofil).
// Liegen außerhalb von Source/, weil der Übersetzungstest dort alle String-Literale prüft.

namespace shaders
{
    // Geometrie: Position (Pixel oder Welt), Farbe, uv. uv = 0 -> volle Deckkraft; |uv| bis 1 -> weicher Rand
    // (Leuchtpunkte, weiche Linien). uSoftPow formt den Abfall, uInvert kehrt ihn um (Vignette).
    inline const char* geometryVertex = R"(
#version 120
attribute vec3 aPos;
attribute vec4 aCol;
attribute vec2 aUv;
uniform mat4 uMvp;
varying vec4 vCol;
varying vec2 vUv;
void main()
{
    vCol = aCol;
    vUv = aUv;
    gl_Position = uMvp * vec4 (aPos, 1.0);
}
)";

    inline const char* geometryFragment = R"(
#version 120
varying vec4 vCol;
varying vec2 vUv;
uniform float uSoftPow;
void main()
{
    float d = length (vUv);
    float f = pow (clamp (1.0 - d, 0.0, 1.0), uSoftPow);
    gl_FragColor = vec4 (vCol.rgb, vCol.a * f);
}
)";

    // Bild (Hintergrund, Text): vormultipliziertes Alpha, uTint multipliziert.
    inline const char* textureVertex = R"(
#version 120
attribute vec3 aPos;
attribute vec4 aCol;
attribute vec2 aUv;
uniform mat4 uMvp;
varying vec2 vUv;
void main()
{
    vUv = aUv;
    gl_Position = uMvp * vec4 (aPos, 1.0);
}
)";

    inline const char* textureFragment = R"(
#version 120
varying vec2 vUv;
uniform sampler2D uTex;
uniform vec4 uTint;
void main()
{
    gl_FragColor = texture2D (uTex, vUv) * uTint;
}
)";

    // Tunnel: Vollbild, uv in Bildkoordinaten (-aspect..aspect, -1..1). Ringe laufen mit der Zeit auf die Kamera zu,
    // Speichen nach dem Spektrum (16 Werte über den Umfang), Farben aus dem Verlauf (uC0 leise .. uC2 laut).
    inline const char* tunnelFragment = R"(
#version 120
varying vec4 vCol;
varying vec2 vUv;
uniform float uTime;
uniform float uLow;
uniform float uMid;
uniform float uHigh;
uniform float uKick;
uniform float uIntensity;
uniform vec3 uC0;
uniform vec3 uC1;
uniform vec3 uC2;
uniform float uSpec[16];
void main()
{
    vec2 p = vUv;
    float r = length (p);
    float a = atan (p.y, p.x);
    float depth = 0.42 / max (r, 0.015);
    float z = depth + uTime;

    float ringPos = fract (z * 0.9);
    float ring = smoothstep (0.0, 0.08, ringPos) * smoothstep (0.30 + 0.25 * uLow, 0.08, ringPos);

    float u = (a / 6.2831853) + 0.5;
    float fi = u * 16.0;
    int i0 = int (mod (floor (fi), 16.0));
    int i1 = int (mod (float (i0 + 1), 16.0));
    float s = mix (uSpec[i0], uSpec[i1], fract (fi));

    float spokes = pow (0.5 + 0.5 * cos (a * 12.0 + z * 1.7), 6.0);
    float grid = max (ring * (0.35 + 1.4 * s), spokes * (0.12 + 0.6 * uMid));

    vec3 base = mix (uC0, uC1, clamp (s * 1.3, 0.0, 1.0));
    vec3 col = mix (base, uC2, clamp (ring * uHigh * 1.4 + uKick * 0.5, 0.0, 1.0));

    float fog = smoothstep (0.0, 0.55, r);
    float core = exp (-r * 7.0) * (0.25 + 0.9 * uLow);
    vec3 c = col * grid * fog * (0.45 + 0.9 * uIntensity) + mix (uC1, uC2, uKick) * core;
    gl_FragColor = vec4 (c, 1.0);
}
)";
}
