#pragma once

// FH Viewer: Hintergrund für Editor-Bild, Tests und Beispielvideo - Nachthimmel mit Hügeln, gezeichnet (keine
// Fremddatei, keine Rechte Dritter).

#include <juce_graphics/juce_graphics.h>

namespace demo
{
    inline juce::Image background (int width = 1600, int height = 900)
    {
        juce::Image img (juce::Image::ARGB, width, height, true);
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale ((float) width / 1600.0f, (float) height / 900.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1440), 0.0f, 0.0f, juce::Colour (0xffd0607a), 0.0f, 900.0f, false));
        g.fillRect (0, 0, 1600, 900);
        juce::Random r (7);
        for (int i = 0; i < 260; ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (0.25f + 0.6f * r.nextFloat()));
            const float s = 1.0f + 2.2f * r.nextFloat();
            g.fillEllipse (r.nextFloat() * 1600.0f, r.nextFloat() * 560.0f, s, s);
        }
        g.setColour (juce::Colour (0xffffd9a0).withAlpha (0.9f));
        g.fillEllipse (1080.0f, 300.0f, 220.0f, 220.0f);
        for (int layer = 0; layer < 3; ++layer)
        {
            juce::Path hills;
            hills.startNewSubPath (0.0f, 900.0f);
            for (int x = 0; x <= 1600; x += 40)
                hills.lineTo ((float) x, 560.0f + 90.0f * layer + 60.0f * std::sin (x * 0.004f + layer * 1.7f) + 25.0f * std::sin (x * 0.013f + layer));
            hills.lineTo (1600.0f, 900.0f);
            hills.closeSubPath();
            g.setColour (juce::Colour (0xff120c24).interpolatedWith (juce::Colour (0xff3a1d4a), 0.5f - 0.2f * layer));
            g.fillPath (hills);
        }
        return img;
    }
}
