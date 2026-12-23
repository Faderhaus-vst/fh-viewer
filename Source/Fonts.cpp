#include "Fonts.h"
#include "FhPro.h"
#include "ViewerFonts.h"
#include <mutex>

namespace fonts
{
    namespace
    {
        struct Entry
        {
            const char* name;
            const char* resource;   // eingebettete Datei (Name in ViewerFonts), sonst nullptr
            const char* family;     // Windows-Schrift, sonst nullptr
            float scale;            // gleicht die optische Größe an Source Sans 3 an
            float regular = 450.0f, bold = 800.0f;   // wght-Achse der eingebetteten Schrift
        };

        const Entry table[] {
            { "Source Sans 3", nullptr,             nullptr,       1.0f },
            { "Manrope",       "Manropewght_ttf",   nullptr,       1.18f },
            { "Bahnschrift",   nullptr,             "Bahnschrift", 1.2f },
            { "Georgia",       nullptr,             "Georgia",     1.14f },
            { "Impact",        nullptr,             "Impact",      1.2f },
            { "Segoe Print",   nullptr,             "Segoe Print", 1.3f },
            { "Ink Free",      nullptr,             "Ink Free",    1.25f },
            { "Consolas",      nullptr,             "Consolas",    1.1f },
            { "Montserrat",       "Montserratwght_ttf",      nullptr, 1.1f,  500.0f, 800.0f },
            { "Bebas Neue",       "BebasNeueRegular_ttf",    nullptr, 1.3f },                    // nur ein Schnitt
            { "Playfair Display", "PlayfairDisplaywght_ttf", nullptr, 1.14f, 400.0f, 800.0f },
            { "Space Grotesk",    "SpaceGroteskwght_ttf",    nullptr, 1.12f, 400.0f, 700.0f },
            { "Oswald",           "Oswaldwght_ttf",          nullptr, 1.2f,  400.0f, 700.0f },
            { "Permanent Marker", "PermanentMarkerRegular_ttf", nullptr, 1.15f },                // nur ein Schnitt
        };
        constexpr int numFonts = (int) (sizeof (table) / sizeof (table[0]));

        /** Eingebettete variable Schrift mit Gewicht (wght); einmal je Schrift und Gewicht angelegt. */
        juce::Typeface::Ptr embedded (int index, bool bold)
        {
            static std::mutex lock;
            static juce::Typeface::Ptr cache[numFonts][2];
            std::lock_guard<std::mutex> l (lock);
            auto& slot = cache[index][bold ? 1 : 0];
            if (slot == nullptr)
            {
                int size = 0;
                if (const char* data = ViewerFonts::getNamedResource (table[index].resource, size))
                {
                    if (auto base = juce::Typeface::createSystemTypefaceFor (data, (size_t) size))
                    {
                        const juce::FontVariableSetting setting { "wght", bold ? table[index].bold : table[index].regular };
                        slot = base->cloneWithVariableSettings (juce::Span<const juce::FontVariableSetting> (&setting, 1));
                        if (slot == nullptr)
                            slot = base;
                    }
                }
            }
            return slot;
        }
    }

    namespace
    {
       #ifndef _WIN32
        /** Windows-Schriften gibt es unter Linux meist nicht: dann die ähnlichste eingebettete (Index in table), sonst -1.
            Die Liste und ihre Reihenfolge bleiben gleich, damit Projekte und Presets überall dieselbe Wahl zeigen. */
        int replacementFor (const juce::String& family)
        {
            static const auto installed = juce::Font::findAllTypefaceNames();
            if (installed.contains (family))
                return -1;
            const char* const similar[][2] { { "Bahnschrift", "Oswald" }, { "Georgia", "Playfair Display" }, { "Impact", "Bebas Neue" },
                                             { "Segoe Print", "Permanent Marker" }, { "Ink Free", "Permanent Marker" }, { "Consolas", "Space Grotesk" } };
            for (auto& s : similar)
                if (family == s[0])
                    for (int i = 0; i < numFonts; ++i)
                        if (juce::String (table[i].name) == s[1])
                            return i;
            return -1;
        }
       #endif
    }

    juce::StringArray names()
    {
        juce::StringArray n;
        for (auto& e : table)
            n.add (e.name);
        return n;
    }

    juce::Font make (int index, bool bold, float px, float trackingPercent)
    {
        index = juce::jlimit (0, numFonts - 1, index);
       #ifndef _WIN32
        if (table[index].family != nullptr)
            if (const int other = replacementFor (table[index].family); other >= 0)
                index = other;
       #endif
        const auto& e = table[index];
        juce::Font f = pb::pro::font (px, bold ? pb::pro::Weight::bold : pb::pro::Weight::regular);
        if (e.resource != nullptr)
        {
            if (auto tf = embedded (index, bold))
                f = juce::Font (juce::FontOptions (tf).withHeight (px * e.scale));
        }
        else if (e.family != nullptr)
            f = juce::Font (juce::FontOptions (juce::String (e.family), px * e.scale, bold ? juce::Font::bold : juce::Font::plain));
        if (trackingPercent != 0.0f)
            f.setExtraKerningFactor (trackingPercent * 0.01f);
        return f;
    }
}
