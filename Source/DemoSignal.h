#pragma once

// FH Viewer: Testsignal wie ein kurzer Track (120 BPM): Kick auf jedem Schlag, Snare auf 2 und 4, Hi-Hats in Achteln,
// Bass in Vierteln, Flächenakkord. Deterministisch (fester Zufallswert). Für Editor-Bilder (PB_DEMO), Tests und das
// Beispielvideo.

#include <juce_audio_basics/juce_audio_basics.h>

namespace demo
{
    inline juce::AudioBuffer<float> track (double seconds, double sampleRate, float level = 0.5f)
    {
        const int n = juce::jmax (1, (int) (seconds * sampleRate));
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        juce::Random rng (1234);
        const double beat = 0.5;   // 120 BPM
        const double twoPi = juce::MathConstants<double>::twoPi;
        const double bassNotes[] { 55.0, 55.0, 65.41, 49.0 };
        const double chord[][3] { { 220.0, 261.63, 329.63 }, { 220.0, 261.63, 329.63 }, { 261.63, 329.63, 392.0 }, { 196.0, 246.94, 293.66 } };
        double kickPhase = 0.0, bassPhase = 0.0, padPhase[3] {};
        float hatLp = 0.0f;
        auto* l = b.getWritePointer (0);
        auto* r = b.getWritePointer (1);

        for (int i = 0; i < n; ++i)
        {
            const double t = i / sampleRate;
            const double inBeat = std::fmod (t, beat);
            const int beatIndex = (int) (t / beat);
            const int bar = (beatIndex / 4) % 4;
            const double swell = 0.6 + 0.4 * std::sin (t * 0.35);   // Lautstärke wandert (Farbverlauf sichtbar)

            // Kick: Sinus mit fallender Tonhöhe
            const double kf = 45.0 + 90.0 * std::exp (-inBeat * 30.0);
            kickPhase += twoPi * kf / sampleRate;
            const float kick = (float) (std::sin (kickPhase) * std::exp (-inBeat * 9.0));

            // Snare auf 2 und 4: Rauschen + Ton
            float snare = 0.0f;
            if (beatIndex % 2 == 1)
                snare = (float) ((rng.nextFloat() * 2.0f - 1.0f) * 0.5 * std::exp (-inBeat * 18.0)
                                 + 0.3 * std::sin (twoPi * 190.0 * inBeat) * std::exp (-inBeat * 25.0));

            // Hi-Hat in Achteln: Hochpass-Rauschen
            const double inEighth = std::fmod (t, beat * 0.5);
            const float noise = rng.nextFloat() * 2.0f - 1.0f;
            hatLp += 0.35f * (noise - hatLp);
            const float hat = (noise - hatLp) * (float) (0.22 * std::exp (-inEighth * 60.0));

            // Bass
            const double bf = bassNotes[bar];
            bassPhase += twoPi * bf / sampleRate;
            const float bass = (float) (0.35 * std::tanh (2.0 * std::sin (bassPhase)) * (0.5 + 0.5 * std::exp (-inBeat * 4.0)));

            // Fläche
            float pad = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                padPhase[k] += twoPi * chord[bar][k] / sampleRate;
                pad += (float) std::sin (padPhase[k] + 0.3 * std::sin (t * 2.0 + k));
            }
            pad *= 0.06f;

            const float mono = (float) swell * (0.9f * kick + 0.45f * snare + bass + pad);
            l[i] = level * (mono + hat * 1.1f + pad * 0.3f);
            r[i] = level * (mono + hat * 0.8f - pad * 0.3f);
        }
        return b;
    }

    /** Harte Drums allein (140 BPM): verzerrter Kick, laute Snare mit Rauschen, 16tel-Hi-Hats, Synkopen. */
    inline juce::AudioBuffer<float> hardDrums (double seconds, double sampleRate, float level = 0.6f)
    {
        const int n = juce::jmax (1, (int) (seconds * sampleRate));
        juce::AudioBuffer<float> b (2, n);
        juce::Random rng (77);
        const double step = 60.0 / 140.0 / 4.0;   // 16tel
        const double twoPi = juce::MathConstants<double>::twoPi;
        //                     1 . . . 2 . . . 3 . . . 4 . . .
        const char* kicks  = "x..x..x...x..x..";
        const char* snares = "....x.......x..x";
        double kickPhase = 0.0, kickT = 1.0, snareT = 1.0;
        float hatLp = 0.0f;
        int lastStep = -1;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sampleRate;
            const int st = (int) (t / step);
            if (st != lastStep)
            {
                lastStep = st;
                if (kicks[st % 16] == 'x')  { kickT = 0.0; kickPhase = 0.0; }
                if (snares[st % 16] == 'x') snareT = 0.0;
            }
            kickPhase += twoPi * (48.0 + 160.0 * std::exp (-kickT * 45.0)) / sampleRate;
            const float kick = (float) std::tanh (3.0 * std::sin (kickPhase) * std::exp (-kickT * 11.0));
            const float noise = rng.nextFloat() * 2.0f - 1.0f;
            const float snare = (float) ((noise * 0.9 + 0.4 * std::sin (twoPi * 200.0 * snareT)) * std::exp (-snareT * 22.0));
            hatLp += 0.35f * (noise - hatLp);
            const float hat = (noise - hatLp) * (float) (0.3 * std::exp (-std::fmod (t, step) * 90.0));
            const float x = level * (0.95f * kick + 0.8f * snare);
            b.setSample (0, i, x + level * hat * 1.1f);
            b.setSample (1, i, x + level * hat * 0.8f);
            kickT += 1.0 / sampleRate;
            snareT += 1.0 / sampleRate;
        }
        return b;
    }

    /** Ruhige Fläche: langsam an- und abschwellende Akkorde, kein Schlagzeug. */
    inline juce::AudioBuffer<float> pad (double seconds, double sampleRate, float level = 0.5f)
    {
        const int n = juce::jmax (1, (int) (seconds * sampleRate));
        juce::AudioBuffer<float> b (2, n);
        const double twoPi = juce::MathConstants<double>::twoPi;
        const double chord[][4] { { 110.0, 220.0, 261.63, 329.63 }, { 98.0, 196.0, 246.94, 293.66 } };
        double phase[4] {};
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sampleRate;
            const double w = 0.5 - 0.5 * std::cos (twoPi * t / 8.0);   // überblendet alle 4 s
            float l = 0.0f, r = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                phase[k] += twoPi * (chord[0][k] * (1.0 - w) + chord[1][k] * w) / sampleRate;
                const float s = (float) (std::sin (phase[k] + 0.4 * std::sin (t * 1.3 + k)) + 0.25 * std::sin (2.0 * phase[k]));
                l += s * (k % 2 == 0 ? 1.0f : 0.7f);
                r += s * (k % 2 == 0 ? 0.7f : 1.0f);
            }
            const float swell = (float) ((0.55 + 0.45 * std::sin (t * 0.9)) * juce::jmin (1.0, t / 0.4));   // blendet ein
            b.setSample (0, i, level * 0.16f * swell * l);
            b.setSample (1, i, level * 0.16f * swell * r);
        }
        return b;
    }

    /** Testsignal nach Name: "drums" harte Drums, "pad" ruhige Fläche, sonst der volle Mix (track). */
    inline juce::AudioBuffer<float> signal (const juce::String& name, double seconds, double sampleRate, float level = 0.6f)
    {
        if (name == "drums") return hardDrums (seconds, sampleRate, level);
        if (name == "pad")   return pad (seconds, sampleRate, level);
        return track (seconds, sampleRate, level);
    }
}
