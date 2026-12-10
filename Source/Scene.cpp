#include "Scene.h"
#include "ViewerProcessor.h"
#include "FhPro.h"
#include "Fonts.h"

SceneSettings SceneSettings::fromProcessor (const ViewerProcessor& p)
{
    const auto v = [&p] (const char* id) { return p.param (id); };
    SceneSettings s;
    s.visual = juce::jlimit (0, (int) viewer::numVisuals - 1, (int) v ("visual"));
    s.visScene = (int) v ("vis_scene");
    s.layerBg = v ("l_bg") > 0.5f;
    s.layerVisual = v ("l_visual") > 0.5f;
    s.layerWave = v ("l_wave") > 0.5f;
    s.layerShapes = v ("l_shapes") > 0.5f;
    s.layerText = v ("l_text") > 0.5f;
    s.intensity = v ("intensity");
    s.speed = v ("speed");
    s.density = v ("density");
    s.bgDim = v ("bg_dim");
    s.bgMotion = v ("bg_motion");
    s.waveStyle = (int) v ("wave_style");
    s.wavePos = (int) v ("wave_pos");
    s.waveSize = v ("wave_size");
    s.shape = (int) v ("shape");
    s.jump = v ("jump");
    s.gravity = v ("gravity");
    s.sharp = v ("sharp");
    s.font = (int) v ("font");
    s.fontBold = v ("font_weight") > 0.5f;
    s.tracking = v ("tracking");
    s.textFx = (int) v ("text_fx");
    s.kickAmount = v ("kick_amt");
    s.sparkleAmount = v ("sparkle_amt");
    s.textPos = (int) v ("text_pos");
    s.textSize = v ("text_size");
    s.title = p.getProperty (viewer::prop::title).toString();
    s.artist = p.getProperty (viewer::prop::artist).toString();
    s.textColour = loudness::fromHex (p.getProperty (viewer::prop::textColour).toString(), juce::Colours::white);
    s.gradient = p.gradient();
    s.floorDb = v ("floor");
    return s;
}

namespace scene
{
    WaveBox waveBox (const SceneSettings& s, float W, float H)
    {
        const float k = 0.3f + 0.7f * juce::jlimit (0.0f, 1.0f, s.waveSize);   // Maßstab 0,3 .. 1
        const float halfW = 0.45f * W * k, half = 0.15f * H * k;
        const float yc = s.wavePos == viewer::posTop ? 0.21f * H : s.wavePos == viewer::posCentre ? 0.5f * H : 0.79f * H;
        return { 0.5f * W - halfW, 0.5f * W + halfW, yc, half };
    }

    juce::String textKey (const SceneSettings& s, int w, int h)
    {
        if (! s.layerText || (s.title.isEmpty() && s.artist.isEmpty()))
            return {};
        return s.title + "\n" + s.artist + "\n" + juce::String (s.textSize) + "\n" + juce::String (s.textPos) + "\n"
             + s.textColour.toString() + "\n" + juce::String (w) + "x" + juce::String (h);
    }

    juce::Image renderText (const SceneSettings& s, int w, int h)
    {
        if (textKey (s, w, h).isEmpty() || w <= 0 || h <= 0)
            return {};

        juce::Image img (juce::Image::ARGB, w, h, true);
        juce::Graphics g (img);
        const float k = (float) h / 1080.0f;
        const float titlePx = s.textSize * k, artistPx = s.textSize * 0.5f * k;
        const auto titleFont = fonts::make (s.font, s.fontBold, titlePx, s.tracking);
        const auto artistFont = fonts::make (s.font, false, artistPx, s.tracking + 12.0f);
        const auto artist = pb::pro::upper (s.artist);
        const float margin = 0.06f * (float) h;
        const float titleH = s.title.isNotEmpty() ? titlePx * 1.15f : 0.0f;
        const float artistH = artist.isNotEmpty() ? artistPx * 1.35f : 0.0f;
        const float blockH = titleH + artistH;

        // unten: über der Wellenform, wenn die auch unten sitzt (Maße wie SceneRenderer::drawWave)
        float bottom = (float) h - margin;
        if (s.layerWave && s.wavePos == viewer::posBottom)
        {
            const auto box = waveBox (s, (float) w, (float) h);
            bottom = juce::jmin (bottom, box.yc - box.half - 0.03f * (float) h);
        }

        juce::Justification just = juce::Justification::centredLeft;
        float top = bottom - blockH;
        switch (s.textPos)
        {
            case viewer::textCentre:       just = juce::Justification::centred; top = ((float) h - blockH) * 0.5f; break;
            case viewer::textTopLeft:      top = margin; break;
            case viewer::textBottomCentre: just = juce::Justification::centred; break;
            default: break;
        }
        const auto area = [&] (float y, float hh) { return juce::Rectangle<float> (margin, y, (float) w - 2.0f * margin, hh); };

        // Schatten (Lesbarkeit auf hellen Bildern) oder Leuchten in der Textfarbe
        const auto drawLine = [&] (const juce::String& text, const juce::Font& f, juce::Rectangle<float> r, juce::Colour c)
        {
            juce::GlyphArrangement ga;
            ga.addFittedText (f, text, r.getX(), r.getY(), r.getWidth(), r.getHeight(), just, 1, 0.9f);
            juce::Path path;
            ga.createPath (path);
            const float fh = f.getHeight();
            if (s.textFx == 1)
                juce::DropShadow (juce::Colours::black.withAlpha (0.55f), juce::jmax (1, juce::roundToInt (fh * 0.18f)),
                                  { 0, juce::roundToInt (fh * 0.04f) }).drawForPath (g, path);
            else if (s.textFx == 2)
            {
                juce::DropShadow (juce::Colours::black.withAlpha (0.35f), juce::jmax (1, juce::roundToInt (fh * 0.12f)), {}).drawForPath (g, path);
                juce::DropShadow (c.withAlpha (0.55f), juce::jmax (1, juce::roundToInt (fh * 0.45f)), {}).drawForPath (g, path);
                juce::DropShadow (c.withAlpha (0.8f), juce::jmax (1, juce::roundToInt (fh * 0.16f)), {}).drawForPath (g, path);
            }
            g.setColour (c);
            g.fillPath (path);
        };

        if (s.title.isNotEmpty())
            drawLine (s.title, titleFont, area (top, titleH), s.textColour);
        if (artist.isNotEmpty())
            drawLine (artist, artistFont, area (top + titleH, artistH), s.textColour.withMultipliedAlpha (0.82f));
        return img;
    }

    juce::Image prepareImage (const juce::Image& src, int maxSide)
    {
        if (! src.isValid())
            return {};
        auto img = src.convertedToFormat (juce::Image::ARGB);
        const int m = juce::jmax (img.getWidth(), img.getHeight());
        if (m > maxSide)
        {
            const float f = (float) maxSide / (float) m;
            img = img.rescaled (juce::jmax (1, juce::roundToInt (img.getWidth() * f)), juce::jmax (1, juce::roundToInt (img.getHeight() * f)),
                                juce::Graphics::highResamplingQuality);
        }
        return img;
    }
}
