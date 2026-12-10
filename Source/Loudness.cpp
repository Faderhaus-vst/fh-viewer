#include "Loudness.h"

namespace loudness
{
    juce::StringArray schemeKeys()
    {
        return { "scheme.faderhaus", "scheme.heat", "scheme.ocean", "scheme.neon", "scheme.accent", "scheme.custom" };
    }

    juce::Colour Gradient::at (float t) const
    {
        if (stops.empty())
            return juce::Colours::white;
        t = juce::jlimit (0.0f, 1.0f, t);
        if (t <= stops.front().first)
            return stops.front().second;
        for (size_t i = 1; i < stops.size(); ++i)
            if (t <= stops[i].first)
            {
                const auto& [p0, c0] = stops[i - 1];
                const auto& [p1, c1] = stops[i];
                const float f = p1 > p0 ? (t - p0) / (p1 - p0) : 1.0f;
                return c0.interpolatedWith (c1, f);
            }
        return stops.back().second;
    }

    CustomColours defaultCustom()
    {
        return { juce::Colour (0xff3a6bff), juce::Colour (0xffe45bff), juce::Colour (0xffffe066) };
    }

    Gradient gradientFor (int scheme, juce::Colour accentColour, const CustomColours& own)
    {
        using C = juce::Colour;
        switch (scheme)
        {
            case heat:
                return { { { 0.0f, C (0xff5a0f1e) }, { 0.35f, C (0xffd2321e) }, { 0.65f, C (0xffff8c1a) },
                           { 0.88f, C (0xffffd84a) }, { 1.0f, C (0xfffff6d8) } } };
            case ocean:
                return { { { 0.0f, C (0xff12306e) }, { 0.4f, C (0xff1f7ad6) }, { 0.7f, C (0xff28c8e6) },
                           { 1.0f, C (0xffe6fbff) } } };
            case neon:
                return { { { 0.0f, C (0xff4b2bd6) }, { 0.45f, C (0xffe03cff) }, { 0.75f, C (0xffff4f9a) },
                           { 1.0f, C (0xff3cf0ff) } } };
            case accent:
                return { { { 0.0f, accentColour.withMultipliedBrightness (0.45f).withMultipliedSaturation (0.7f) },
                           { 0.6f, accentColour },
                           { 1.0f, accentColour.interpolatedWith (juce::Colours::white, 0.7f) } } };
            case custom:
                return { { { 0.0f, own[0] }, { 0.5f, own[1] }, { 1.0f, own[2] } } };
            case faderhaus:
            default:
                // FH Mixer (HANDOFF 2-themes): Mitte #4AA8FF, ±8 % #34C7B5, ±20 % #FFD60A, ±34 % #FF9F0A, Rand #FF3B30
                return { { { 0.0f, C (0xff4aa8ff) }, { 0.25f, C (0xff34c7b5) }, { 0.55f, C (0xffffd60a) },
                           { 0.78f, C (0xffff9f0a) }, { 1.0f, C (0xffff3b30) } } };
        }
    }

    float levelToT (float levelDb, float floorDb)
    {
        floorDb = juce::jmin (floorDb, -1.0f);
        return juce::jlimit (0.0f, 1.0f, (levelDb - floorDb) / -floorDb);
    }

    float rmsToT (float rms, float floorDb)
    {
        return levelToT (juce::Decibels::gainToDecibels (rms, -200.0f) + 3.0103f, floorDb);
    }

    juce::Colour colourForRms (const Gradient& g, float rms, float floorDb)
    {
        return g.at (rmsToT (rms, floorDb));
    }

    juce::String toHex (juce::Colour c)
    {
        return "#" + c.toDisplayString (false);
    }

    juce::Colour fromHex (const juce::String& s, juce::Colour fallback)
    {
        const auto hex = s.trim().removeCharacters ("#");
        if (hex.length() != 6 || ! hex.containsOnly ("0123456789abcdefABCDEF"))
            return fallback;
        return juce::Colour ((juce::uint32) (0xff000000u | (juce::uint32) hex.getHexValue32()));
    }
}
