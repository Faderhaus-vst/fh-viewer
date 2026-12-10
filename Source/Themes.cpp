#include "Themes.h"

namespace themes
{
    using juce::Colour;
    using juce::Graphics;
    using juce::Path;
    using juce::Random;

    juce::StringArray keys()
    {
        return { "theme.own", "theme.synthwave", "theme.lofi", "theme.city", "theme.space", "theme.abstract",
                 "theme.forest", "theme.beach", "theme.vapor" };
    }

    namespace
    {
        constexpr float W = 1920.0f, H = 1080.0f;

        void sky (Graphics& g, std::initializer_list<std::pair<double, Colour>> stops, float y0 = 0.0f, float y1 = H)
        {
            juce::ColourGradient cg (stops.begin()->second, 0.0f, y0, (stops.end() - 1)->second, 0.0f, y1, false);
            for (auto& [p, c] : stops)
                cg.addColour (p, c);
            g.setGradientFill (cg);
            g.fillRect (0.0f, y0, W, y1 - y0);
        }

        void glow (Graphics& g, float x, float y, float r, Colour c, float alpha)
        {
            juce::ColourGradient cg (c.withAlpha (alpha), x, y, c.withAlpha (0.0f), x + r, y, true);
            cg.addColour (0.5, c.withAlpha (alpha * 0.35f));
            g.setGradientFill (cg);
            g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
        }

        void stars (Graphics& g, Random& r, int count, float maxY, float maxSize = 2.6f)
        {
            for (int i = 0; i < count; ++i)
            {
                const float s = 0.8f + maxSize * r.nextFloat() * r.nextFloat();
                g.setColour (juce::Colours::white.withAlpha (0.25f + 0.7f * r.nextFloat()));
                g.fillEllipse (r.nextFloat() * W, r.nextFloat() * maxY, s, s);
            }
        }

        /** Hügel-/Bergkette als Silhouette: Grundlinie baseY, Höhe amp, bis zum unteren Rand gefüllt. */
        Path ridge (Random& r, float baseY, float amp, float roughness, int steps = 96)
        {
            Path p;
            p.startNewSubPath (0.0f, H);
            const float p1 = r.nextFloat() * 6.0f, p2 = r.nextFloat() * 6.0f, p3 = r.nextFloat() * 6.0f;
            for (int i = 0; i <= steps; ++i)
            {
                const float x = W * (float) i / (float) steps;
                const float t = x / W * 6.2832f;
                const float y = baseY - amp * (0.5f + 0.5f * std::sin (t * 1.3f + p1)) * (0.6f + 0.4f * std::sin (t * 3.1f + p2))
                              - amp * roughness * 0.25f * std::sin (t * 9.0f + p3) - amp * roughness * 0.12f * (r.nextFloat() - 0.5f);
                p.lineTo (x, y);
            }
            p.lineTo (W, H);
            p.closeSubPath();
            return p;
        }

        /** Boden als Gitter in Perspektive ab der Horizontlinie. */
        void perspectiveGrid (Graphics& g, float horizon, Colour line, float alpha, int verticals = 28, int rows = 16)
        {
            const float cx = W * 0.5f;
            for (int i = -verticals; i <= verticals; ++i)
            {
                const float xb = cx + (float) i * 190.0f;
                g.setColour (line.withAlpha (alpha * (1.0f - 0.6f * std::abs ((float) i) / (float) verticals)));
                g.drawLine (cx + (float) i * 14.0f, horizon, xb, H, 2.0f);
            }
            for (int j = 1; j <= rows; ++j)
            {
                const float t = (float) j / (float) rows;
                const float y = horizon + (H - horizon) * t * t;
                g.setColour (line.withAlpha (alpha * (0.25f + 0.75f * t)));
                g.drawLine (0.0f, y, W, y, 1.0f + 2.5f * t);
            }
        }

        /** Sonne mit Verlauf und (optional) Streifen in der unteren Hälfte. */
        void sun (Graphics& g, float x, float y, float r, Colour top, Colour bottom, bool stripes, Colour stripeColour = {})
        {
            glow (g, x, y, r * 2.4f, top, 0.35f);
            g.setGradientFill (juce::ColourGradient (top, x, y - r, bottom, x, y + r, false));
            g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
            if (stripes)
            {
                g.setColour (stripeColour);
                for (int i = 0; i < 7; ++i)
                {
                    const float yy = y + r * (0.08f + 0.135f * (float) i);
                    g.fillRect (x - r - 4.0f, yy, 2.0f * r + 8.0f, 5.0f + 3.2f * (float) i);
                }
            }
        }

        void palm (Graphics& g, float x, float baseY, float height, float lean, Colour c)
        {
            g.setColour (c);
            Path trunk;
            trunk.startNewSubPath (x, baseY);
            trunk.quadraticTo (x + lean * 0.4f, baseY - height * 0.55f, x + lean, baseY - height);
            g.strokePath (trunk, juce::PathStrokeType (height * 0.035f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float tx = x + lean, ty = baseY - height;
            for (int i = 0; i < 9; ++i)
            {
                const float a = -2.9f + 0.72f * (float) i;
                const float len = height * (0.42f + 0.1f * std::sin ((float) i * 2.1f));
                Path leaf;
                leaf.startNewSubPath (tx, ty);
                const float ex = tx + std::cos (a) * len, ey = ty + std::sin (a) * len * 0.55f + len * 0.42f;
                leaf.quadraticTo (tx + std::cos (a) * len * 0.6f, ty + std::sin (a) * len * 0.6f - len * 0.12f, ex, ey);
                leaf.quadraticTo (tx + std::cos (a) * len * 0.5f, ty + std::sin (a) * len * 0.45f + len * 0.08f, tx, ty);
                g.fillPath (leaf);
            }
        }

        void pine (Path& p, float x, float baseY, float h)
        {
            const float w = h * 0.36f;
            p.addRectangle (x - h * 0.02f, baseY - h * 0.15f, h * 0.04f, h * 0.15f);
            for (int i = 0; i < 5; ++i)
            {
                const float t = (float) i / 5.0f;
                const float y0 = baseY - h * 0.12f - h * 0.88f * t, y1 = y0 - h * 0.3f;
                const float ww = w * (1.0f - 0.78f * t);
                p.addTriangle (x - ww, y0, x + ww, y0, x, juce::jmax (baseY - h, y1));
            }
        }

        //==========================================================================
        void drawSynthwave (Graphics& g)
        {
            Random r (11);
            const float horizon = 640.0f;
            sky (g, { { 0.0, Colour (0xff0d0326) }, { 0.45, Colour (0xff3b1466) }, { 0.8, Colour (0xffc43a86) }, { 1.0, Colour (0xffffa15e) } }, 0.0f, horizon);
            stars (g, r, 220, 420.0f);
            sun (g, 960.0f, 520.0f, 230.0f, Colour (0xffffe36a), Colour (0xffff3d8b), true, Colour (0xff5a1a70));
            g.setColour (Colour (0xff1a0b3a));
            g.fillPath (ridge (r, horizon + 6.0f, 150.0f, 1.2f));
            g.setColour (Colour (0xff10062a));
            g.fillPath (ridge (r, horizon + 10.0f, 80.0f, 0.8f));
            sky (g, { { 0.0, Colour (0xff1c0a3f) }, { 1.0, Colour (0xff05020f) } }, horizon, H);
            perspectiveGrid (g, horizon, Colour (0xffff4fd8), 0.75f);
            glow (g, 960.0f, horizon, 900.0f, Colour (0xffff5ea0), 0.22f);
        }

        void drawLofiRoom (Graphics& g)
        {
            Random r (23);
            sky (g, { { 0.0, Colour (0xff1c1a33) }, { 1.0, Colour (0xff2a2140) } });
            // Fenster mit Nachthimmel und Stadtlichtern
            const juce::Rectangle<float> win (620.0f, 130.0f, 1040.0f, 560.0f);
            {
                Graphics::ScopedSaveState s (g);
                Path clip;
                clip.addRoundedRectangle (win, 18.0f);
                g.reduceClipRegion (clip);
                sky (g, { { 0.0, Colour (0xff0e1440) }, { 0.7, Colour (0xff3a2a6e) }, { 1.0, Colour (0xff8a4a7e) } }, win.getY(), win.getBottom());
                stars (g, r, 160, win.getBottom() - 200.0f, 2.0f);
                glow (g, 1420.0f, 250.0f, 190.0f, Colour (0xfffff2c8), 0.5f);
                g.setColour (Colour (0xfffff6dc));
                g.fillEllipse (1370.0f, 200.0f, 100.0f, 100.0f);
                for (int i = 0; i < 26; ++i)
                {
                    const float bw = 50.0f + 70.0f * r.nextFloat(), bh = 90.0f + 230.0f * r.nextFloat();
                    const float bx = win.getX() + (float) i * 44.0f - 20.0f;
                    g.setColour (Colour (0xff141230).interpolatedWith (Colour (0xff2a2350), r.nextFloat() * 0.6f));
                    g.fillRect (bx, win.getBottom() - bh, bw, bh);
                    for (int k = 0; k < 14; ++k)
                        if (r.nextFloat() < 0.4f)
                        {
                            g.setColour (Colour (0xffffd58a).withAlpha (0.5f + 0.4f * r.nextFloat()));
                            g.fillRect (bx + 8.0f + (float) (k % 3) * 16.0f, win.getBottom() - bh + 14.0f + (float) (k / 3) * 26.0f, 8.0f, 10.0f);
                        }
                }
            }
            g.setColour (Colour (0xff3b2f55));
            g.drawRoundedRectangle (win, 18.0f, 16.0f);
            g.fillRect (win.getCentreX() - 7.0f, win.getY(), 14.0f, win.getHeight());
            g.fillRect (win.getX(), win.getCentreY() - 7.0f, win.getWidth(), 14.0f);
            // Lichterkette
            for (int i = 0; i < 24; ++i)
            {
                const float x = 80.0f + (float) i * 78.0f, y = 70.0f + 26.0f * std::sin ((float) i * 0.8f);
                const Colour c = (i % 3 == 0) ? Colour (0xffffc46b) : (i % 3 == 1) ? Colour (0xffff7eb6) : Colour (0xff8ad6ff);
                glow (g, x, y, 34.0f, c, 0.6f);
                g.setColour (c);
                g.fillEllipse (x - 6.0f, y - 6.0f, 12.0f, 12.0f);
            }
            // Schreibtisch, Lampe, Pflanze, Bücher
            g.setColour (Colour (0xff15121f));
            g.fillRect (0.0f, 800.0f, W, 280.0f);
            g.setColour (Colour (0xff231c33));
            g.fillRect (0.0f, 790.0f, W, 22.0f);
            glow (g, 330.0f, 640.0f, 520.0f, Colour (0xffffc46b), 0.34f);
            g.setColour (Colour (0xff0e0b17));
            Path lamp;
            lamp.addTriangle (250.0f, 560.0f, 410.0f, 560.0f, 330.0f, 470.0f);
            lamp.addRectangle (324.0f, 560.0f, 12.0f, 232.0f);
            lamp.addRoundedRectangle (270.0f, 780.0f, 120.0f, 14.0f, 6.0f);
            g.fillPath (lamp);
            g.setColour (Colour (0xffffe2a8));
            g.fillRect (262.0f, 556.0f, 136.0f, 8.0f);
            for (int i = 0; i < 7; ++i)
            {
                const Colour cols[] { Colour (0xff6b4a8a), Colour (0xff3f6a8c), Colour (0xff8c4a5a), Colour (0xff4a7a62) };
                const float bh = 110.0f + 50.0f * r.nextFloat();
                g.setColour (cols[i % 4].darker (0.35f));
                g.fillRect (1700.0f + (float) i * -34.0f, 790.0f - bh, 28.0f, bh);
            }
            g.setColour (Colour (0xff12261f));
            for (int i = 0; i < 9; ++i)
            {
                Path leaf;
                const float a = -2.6f + 0.52f * (float) i;
                leaf.startNewSubPath (520.0f, 760.0f);
                leaf.quadraticTo (520.0f + std::cos (a) * 70.0f, 760.0f + std::sin (a) * 140.0f - 30.0f, 520.0f + std::cos (a) * 150.0f, 760.0f + std::sin (a) * 170.0f);
                leaf.quadraticTo (520.0f + std::cos (a) * 60.0f, 760.0f + std::sin (a) * 80.0f + 20.0f, 520.0f, 760.0f);
                g.fillPath (leaf);
            }
            g.setColour (Colour (0xff2c2238));
            g.fillRoundedRectangle (476.0f, 740.0f, 88.0f, 56.0f, 8.0f);
        }

        void drawNeonCity (Graphics& g)
        {
            Random r (37);
            const float ground = 800.0f;
            sky (g, { { 0.0, Colour (0xff05061a) }, { 0.6, Colour (0xff1b0f45) }, { 1.0, Colour (0xff7a1f7a) } }, 0.0f, ground);
            stars (g, r, 120, 380.0f, 1.8f);
            glow (g, 960.0f, ground, 1100.0f, Colour (0xffff3fb4), 0.3f);
            const Colour neon[] { Colour (0xff3cf0ff), Colour (0xffff4fd8), Colour (0xffffe066), Colour (0xff8a7dff) };
            for (int layer = 0; layer < 3; ++layer)
            {
                const float scale = 0.55f + 0.25f * (float) layer;
                const auto body = Colour (0xff1a1440).interpolatedWith (Colour (0xff07061a), (float) layer / 2.0f);
                float x = -40.0f;
                while (x < W)
                {
                    const float bw = (70.0f + 130.0f * r.nextFloat()) * scale, bh = (160.0f + 430.0f * r.nextFloat() * r.nextFloat() + 80.0f) * scale;
                    g.setColour (body);
                    g.fillRect (x, ground - bh, bw, bh + 4.0f);
                    const auto c = neon[r.nextInt (4)];
                    if (layer > 0)
                    {
                        const float cell = 13.0f * scale;
                        for (float wy = ground - bh + 14.0f; wy < ground - 16.0f; wy += cell * 1.9f)
                            for (float wx = x + 8.0f; wx < x + bw - 10.0f; wx += cell * 1.5f)
                                if (r.nextFloat() < 0.32f)
                                {
                                    g.setColour (c.withAlpha (0.35f + 0.55f * r.nextFloat()));
                                    g.fillRect (wx, wy, cell * 0.7f, cell);
                                }
                        if (r.nextFloat() < 0.45f)
                        {
                            g.setColour (c.withAlpha (0.9f));
                            g.fillRect (x, ground - bh - 3.0f, bw, 4.0f);
                            glow (g, x + bw * 0.5f, ground - bh, bw * 0.9f, c, 0.3f);
                        }
                    }
                    x += bw + 6.0f * scale;
                }
            }
            // nasse Straße mit Spiegelungen
            sky (g, { { 0.0, Colour (0xff120a2c) }, { 1.0, Colour (0xff030208) } }, ground, H);
            for (int i = 0; i < 90; ++i)
            {
                const auto c = neon[r.nextInt (4)];
                const float x = r.nextFloat() * W, len = 60.0f + 200.0f * r.nextFloat();
                g.setGradientFill (juce::ColourGradient (c.withAlpha (0.4f), x, ground, c.withAlpha (0.0f), x, ground + len, false));
                g.fillRect (x, ground, 4.0f + 16.0f * r.nextFloat(), len);
            }
            g.setColour (Colour (0xffff4fd8).withAlpha (0.8f));
            g.fillRect (0.0f, ground - 2.0f, W, 3.0f);
        }

        void drawSpace (Graphics& g)
        {
            Random r (53);
            g.fillAll (Colour (0xff03040c));
            const Colour clouds[] { Colour (0xff6a2bd6), Colour (0xff1aa7c9), Colour (0xffe0409a), Colour (0xff2a4bd6), Colour (0xffff8a5a) };
            for (int i = 0; i < 46; ++i)
            {
                const float t = (float) i / 46.0f;
                const float x = W * (0.12f + 0.76f * t) + 240.0f * (r.nextFloat() - 0.5f);
                const float y = H * (0.75f - 0.5f * t) + 300.0f * (r.nextFloat() - 0.5f);
                glow (g, x, y, 180.0f + 360.0f * r.nextFloat(), clouds[r.nextInt (5)], 0.13f + 0.1f * r.nextFloat());
            }
            stars (g, r, 900, H, 2.4f);
            for (int i = 0; i < 14; ++i)
            {
                const float x = r.nextFloat() * W, y = r.nextFloat() * H;
                glow (g, x, y, 22.0f + 22.0f * r.nextFloat(), juce::Colours::white, 0.6f);
            }
            // Planet mit Ring
            const float px = 1500.0f, py = 760.0f, pr = 150.0f;
            g.setGradientFill (juce::ColourGradient (Colour (0xffffc48a), px - 70.0f, py - 80.0f, Colour (0xff3a1650), px + 90.0f, py + 110.0f, true));
            g.fillEllipse (px - pr, py - pr, 2.0f * pr, 2.0f * pr);
            Path ring;
            ring.addEllipse (px - 300.0f, py - 52.0f, 600.0f, 104.0f);
            g.setColour (Colour (0xffffd9b0).withAlpha (0.55f));
            g.strokePath (ring, juce::PathStrokeType (14.0f), juce::AffineTransform::rotation (-0.3f, px, py));
            g.setColour (Colour (0xffffffff).withAlpha (0.35f));
            g.strokePath (ring, juce::PathStrokeType (3.0f), juce::AffineTransform::rotation (-0.3f, px, py).scaled (1.12f, 1.12f, px, py));
        }

        void drawAbstract (Graphics& g)
        {
            Random r (71);
            g.fillAll (Colour (0xff0b0a1a));
            const Colour blobs[] { Colour (0xffff5a3c), Colour (0xffe045ff), Colour (0xff3a6bff), Colour (0xff21d4f0), Colour (0xffffc23c) };
            const float pos[][3] { { 380, 300, 720 }, { 1500, 260, 680 }, { 980, 820, 780 }, { 260, 900, 560 }, { 1700, 880, 600 }, { 1040, 400, 460 } };
            for (int i = 0; i < 6; ++i)
                glow (g, pos[i][0], pos[i][1], pos[i][2], blobs[i % 5], 0.62f);
            // fließende Bänder
            for (int k = 0; k < 9; ++k)
            {
                Path p;
                const float ph = r.nextFloat() * 6.0f, base = 160.0f + (float) k * 96.0f;
                p.startNewSubPath (-20.0f, base);
                for (float x = 0.0f; x <= W + 40.0f; x += 40.0f)
                    p.lineTo (x, base + 120.0f * std::sin (x * 0.0032f + ph) + 46.0f * std::sin (x * 0.009f + ph * 2.0f));
                g.setColour (juce::Colours::white.withAlpha (0.05f + 0.05f * r.nextFloat()));
                g.strokePath (p, juce::PathStrokeType (2.0f + 26.0f * r.nextFloat(), juce::PathStrokeType::curved));
            }
            for (int i = 0; i < 2600; ++i)   // feines Korn
            {
                g.setColour (juce::Colours::white.withAlpha (0.05f * r.nextFloat()));
                g.fillRect (r.nextFloat() * W, r.nextFloat() * H, 2.0f, 2.0f);
            }
        }

        void drawForest (Graphics& g)
        {
            Random r (89);
            sky (g, { { 0.0, Colour (0xff9fb8b4) }, { 0.55, Colour (0xffcfd9d0) }, { 1.0, Colour (0xffb7c6bd) } });
            glow (g, 1340.0f, 330.0f, 520.0f, Colour (0xfffff4d6), 0.55f);
            const Colour far (0xff8ea69f), near (0xff0f1f1c);
            for (int layer = 0; layer < 6; ++layer)
            {
                const float t = (float) layer / 5.0f;
                const float base = 560.0f + 110.0f * (float) layer;
                const float h = 190.0f + 150.0f * (float) layer;
                Path trees;
                float x = -60.0f + 40.0f * r.nextFloat();
                while (x < W + 80.0f)
                {
                    const float hh = h * (0.6f + 0.6f * r.nextFloat());
                    pine (trees, x, base + 30.0f * r.nextFloat(), hh);
                    x += hh * (0.2f + 0.26f * r.nextFloat());
                }
                trees.addRectangle (0.0f, base, W, H - base);
                g.setColour (far.interpolatedWith (near, t * t * 0.9f + 0.1f * t));
                g.fillPath (trees);
                // Nebel zwischen den Schichten
                g.setGradientFill (juce::ColourGradient (Colour (0xffe4ece6).withAlpha (0.0f), 0.0f, base - h * 0.5f,
                                                         Colour (0xffe4ece6).withAlpha (0.5f * (1.0f - t)), 0.0f, base + 40.0f, false));
                g.fillRect (0.0f, base - h * 0.5f, W, h * 0.5f + 60.0f);
            }
        }

        void drawBeach (Graphics& g)
        {
            Random r (97);
            const float horizon = 620.0f;
            sky (g, { { 0.0, Colour (0xff2a1b5e) }, { 0.4, Colour (0xffb5437a) }, { 0.78, Colour (0xffff8a4a) }, { 1.0, Colour (0xffffd27a) } }, 0.0f, horizon);
            for (int i = 0; i < 9; ++i)   // Wolkenbänder
            {
                const float y = 120.0f + 46.0f * (float) i + 30.0f * r.nextFloat(), x = r.nextFloat() * W;
                g.setColour (Colour (0xffffb08a).withAlpha (0.16f + 0.12f * r.nextFloat()));
                g.fillRoundedRectangle (x - 320.0f, y, 420.0f + 500.0f * r.nextFloat(), 14.0f + 16.0f * r.nextFloat(), 14.0f);
            }
            sun (g, 1180.0f, horizon - 40.0f, 130.0f, Colour (0xfffff3b0), Colour (0xffffa04a), false);
            // Meer
            sky (g, { { 0.0, Colour (0xffd0607a) }, { 0.25, Colour (0xff5a2f7a) }, { 1.0, Colour (0xff14153a) } }, horizon, 900.0f);
            for (int i = 0; i < 150; ++i)
            {
                const float t = r.nextFloat(), y = horizon + 4.0f + 270.0f * t * t;
                const float spread = 60.0f + 520.0f * t;
                const float x = 1180.0f + (r.nextFloat() - 0.5f) * 2.0f * spread;
                g.setColour (Colour (0xffffe2a0).withAlpha (0.25f + 0.5f * (1.0f - t) * r.nextFloat()));
                g.fillRoundedRectangle (x, y, 30.0f + 130.0f * t * r.nextFloat(), 2.0f + 4.0f * t, 2.0f);
            }
            // Strand
            Path sand;
            sand.startNewSubPath (0.0f, H);
            sand.lineTo (0.0f, 860.0f);
            sand.quadraticTo (600.0f, 820.0f, 1100.0f, 900.0f);
            sand.quadraticTo (1500.0f, 960.0f, W, 930.0f);
            sand.lineTo (W, H);
            sand.closeSubPath();
            g.setGradientFill (juce::ColourGradient (Colour (0xff5a3a4e), 0.0f, 830.0f, Colour (0xff1c1226), 0.0f, H, false));
            g.fillPath (sand);
            palm (g, 250.0f, 930.0f, 620.0f, 150.0f, Colour (0xff120a1e));
            palm (g, 470.0f, 960.0f, 430.0f, -70.0f, Colour (0xff160d24));
        }

        void drawVaporwave (Graphics& g)
        {
            Random r (113);
            const float horizon = 610.0f;
            sky (g, { { 0.0, Colour (0xff3b2a8c) }, { 0.5, Colour (0xffff7ac8) }, { 1.0, Colour (0xff7df0e6) } }, 0.0f, horizon);
            sun (g, 960.0f, 400.0f, 190.0f, Colour (0xfffff0a0), Colour (0xffff5fa8), true, Colour (0xffff9ad2));
            for (int i = 0; i < 7; ++i)   // Wolken aus Kreisen
            {
                const float x = r.nextFloat() * W, y = 150.0f + 300.0f * r.nextFloat(), s = 50.0f + 60.0f * r.nextFloat();
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                for (int k = 0; k < 5; ++k)
                    g.fillEllipse (x + (float) k * s * 0.7f, y - (k % 2 == 0 ? 0.0f : s * 0.35f), s * 1.3f, s);
            }
            // Schachbrett-Boden in Perspektive
            sky (g, { { 0.0, Colour (0xff5a3ab0) }, { 1.0, Colour (0xff1a0f4a) } }, horizon, H);
            const float cx = W * 0.5f;
            for (int j = 0; j < 14; ++j)
            {
                const float t0 = (float) j / 14.0f, t1 = (float) (j + 1) / 14.0f;
                const float y0 = horizon + (H - horizon) * t0 * t0, y1 = horizon + (H - horizon) * t1 * t1;
                for (int i = -16; i < 16; ++i)
                {
                    if ((i + j) % 2 != 0)
                        continue;
                    const auto xAt = [&] (float col, float y) { return cx + col * (14.0f + 190.0f * (y - horizon) / (H - horizon)); };
                    Path q;
                    q.addQuadrilateral (xAt ((float) i, y0), y0, xAt ((float) i + 1.0f, y0), y0, xAt ((float) i + 1.0f, y1), y1, xAt ((float) i, y1), y1);
                    g.setColour (Colour (0xff7df0e6).withAlpha (0.25f + 0.5f * t1));
                    g.fillPath (q);
                }
            }
            perspectiveGrid (g, horizon, Colour (0xffffffff), 0.35f, 16, 14);
            // schwebende Dreiecke
            for (int i = 0; i < 5; ++i)
            {
                const float x = 200.0f + 380.0f * (float) i + 80.0f * r.nextFloat(), y = 180.0f + 320.0f * r.nextFloat(), s = 50.0f + 60.0f * r.nextFloat();
                Path t;
                t.addTriangle (x, y - s, x + s, y + s * 0.8f, x - s, y + s * 0.8f);
                g.setColour (Colour (0xffffffff).withAlpha (0.8f));
                g.strokePath (t, juce::PathStrokeType (5.0f), juce::AffineTransform::rotation (r.nextFloat() * 1.2f, x, y));
            }
            palm (g, 1640.0f, 900.0f, 560.0f, -120.0f, Colour (0xff2a1a6a));
        }
    }

    juce::Image render (int theme, int width, int height)
    {
        if (theme <= own || theme >= numThemes || width <= 0 || height <= 0)
            return {};
        juce::Image img (juce::Image::ARGB, width, height, true);
        Graphics g (img);
        g.addTransform (juce::AffineTransform::scale ((float) width / W, (float) height / H));
        g.reduceClipRegion (0, 0, (int) W, (int) H);
        g.setColour (juce::Colours::black);
        g.fillRect (0.0f, 0.0f, W, H);
        switch (theme)
        {
            case synthwave: drawSynthwave (g); break;
            case lofiRoom:  drawLofiRoom (g); break;
            case neonCity:  drawNeonCity (g); break;
            case space:     drawSpace (g); break;
            case abstract:  drawAbstract (g); break;
            case forest:    drawForest (g); break;
            case beach:     drawBeach (g); break;
            case vaporwave: drawVaporwave (g); break;
            default: break;
        }
        return img;
    }
}
