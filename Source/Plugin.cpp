#include "ViewerProcessor.h"
#include "AppEditor.h"
#include "Fonts.h"
#include "Themes.h"

using namespace juce;

ViewerProcessor::ViewerProcessor() : pb::Processor (createLayout())
{
}

pb::Layout ViewerProcessor::createLayout()
{
    pb::Layout layout;

    // Ansicht
    layout.add (pb::choiceParam ("window", "param.window", { "2 s", "5 s", "10 s", "20 s" }, 1));
    layout.add (pb::choiceParam ("scheme", "param.scheme", loudness::schemeKeys(), loudness::faderhaus));
    layout.add (pb::dbParam ("floor", "param.floor", -60.0f, -12.0f, -42.0f));
    layout.add (pb::choiceParam ("colouring", "param.colouring", { "choice.col.loudness", "choice.col.amplitude" }, 0));
    layout.add (pb::dbParam ("zoom", "param.zoom", 0.0f, 24.0f, 0.0f));
    layout.add (pb::choiceParam ("channels", "param.channels", { "choice.ch.sum", "choice.ch.lr" }, 0));

    // Kreativ: Bild
    layout.add (pb::choiceParam ("visual", "param.visual",
                                 { "visual.particles", "visual.bars", "visual.ring", "visual.tunnel", "visual.terrain", "visual.cloud", "visual.scope", "visual.visuals" }, 1));
    layout.add (pb::choiceParam ("vis_scene", "param.vis_scene",
                                 { "vscene.fractal", "vscene.fluid", "vscene.lotus" }, 1));   // Reihenfolge wie VisualsBridge (Engine-Ids)
    layout.add (pb::percentParam ("intensity", "param.intensity", 0.7f));
    layout.add (pb::percentParam ("speed", "param.speed", 0.5f));
    layout.add (pb::percentParam ("density", "param.density", 0.6f));
    layout.add (pb::dbParam ("sens", "param.sens", -12.0f, 24.0f, 0.0f));

    // Ebenen
    layout.add (pb::boolParam ("l_bg", "param.l_bg", true));
    layout.add (pb::boolParam ("l_visual", "param.l_visual", true));
    layout.add (pb::boolParam ("l_wave", "param.l_wave", true));
    layout.add (pb::boolParam ("l_shapes", "param.l_shapes", true));
    layout.add (pb::boolParam ("l_text", "param.l_text", true));

    layout.add (pb::percentParam ("bg_dim", "param.bg_dim", 0.45f));
    layout.add (pb::percentParam ("bg_motion", "param.bg_motion", 0.3f));
    layout.add (pb::choiceParam ("wave_style", "param.wave_style", { "wave.scrolling", "wave.track" }, 0));
    layout.add (pb::choiceParam ("wave_pos", "param.wave_pos", { "pos.bottom", "pos.centre", "pos.top" }, 0));
    layout.add (pb::percentParam ("wave_size", "param.wave_size", 0.3f));
    layout.add (pb::choiceParam ("shape", "param.shape", { "shape.ring", "shape.hex", "shape.triangle", "shape.square" }, 0));
    layout.add (pb::percentParam ("kick_amt", "param.kick_amt", 0.7f));
    layout.add (pb::percentParam ("sparkle_amt", "param.sparkle_amt", 0.6f));
    layout.add (pb::choiceParam ("text_pos", "param.text_pos",
                                 { "tpos.bottomLeft", "tpos.centre", "tpos.topLeft", "tpos.bottomCentre" }, 0));
    layout.add (pb::floatParam ("text_size", "param.text_size", 24.0f, 200.0f, 72.0f, "px", 0.0f, 0));

    // ab 0.2: Körner auf der Membran, Hintergrund-Themes, Schrift
    layout.add (pb::percentParam ("jump", "param.jump", 0.6f));
    layout.add (pb::percentParam ("gravity", "param.gravity", 0.5f));
    layout.add (pb::percentParam ("sharp", "param.sharp", 0.7f));
    layout.add (pb::choiceParam ("bg_theme", "param.bg_theme", themes::keys(), themes::own));
    layout.add (pb::choiceParam ("font", "param.font", fonts::names(), 0));
    layout.add (pb::choiceParam ("font_weight", "param.font_weight", { "weight.regular", "weight.bold" }, 1));
    layout.add (pb::floatParam ("tracking", "param.tracking", -5.0f, 40.0f, 0.0f, "%", 0.0f, 0));
    layout.add (pb::choiceParam ("text_fx", "param.text_fx", { "fx.none", "fx.shadow", "fx.glow" }, 1));

    // Video
    layout.add (pb::choiceParam ("fps", "param.fps", { "30 fps", "60 fps" }, 0));
    layout.add (pb::choiceParam ("res", "param.res", { "720p", "1080p" }, 1));
    return layout;
}

void ViewerProcessor::prepareDsp (double newSampleRate, int, int)
{
    tap.prepare (newSampleRate);
}

void ViewerProcessor::processDsp (AudioBuffer<float>& buffer)
{
    // Audio bleibt unverändert; nur eine Kopie für Anzeige und Aufnahme
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            playing = pos->getIsPlaying();

    const int n = buffer.getNumSamples();
    const float* l = buffer.getReadPointer (0);
    const float* r = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr;
    tap.push (l, r, n, playing);
    scope.process (tap.captureState() == AudioTap::CaptureState::recording, tap.captured(), tap.captureGeneration());
}

loudness::CustomColours ViewerProcessor::customColours() const
{
    auto c = loudness::defaultCustom();
    const Identifier ids[] { viewer::prop::custom0, viewer::prop::custom1, viewer::prop::custom2 };
    for (int i = 0; i < 3; ++i)
        c[(size_t) i] = loudness::fromHex (getProperty (ids[i]).toString(), c[(size_t) i]);
    return c;
}

void ViewerProcessor::setCustomColour (int index, Colour c)
{
    const Identifier ids[] { viewer::prop::custom0, viewer::prop::custom1, viewer::prop::custom2 };
    setProperty (ids[jlimit (0, 2, index)], loudness::toHex (c));
}

loudness::Gradient ViewerProcessor::gradient() const
{
    return loudness::gradientFor ((int) param ("scheme"), viewer::accentDark(), customColours());
}

// Werks-Presets = Looks. Nur Abweichungen vom Standard; Prozent 0..100, Auswahl als Index, Schalter 0/1.
std::vector<pb::Preset> ViewerProcessor::getFactoryPresets() const
{
    return {
        { "cat.video", "preset.youtube",  { { "visual", 1 }, { "intensity", 55 }, { "l_shapes", 0 }, { "wave_style", 1 },
                                            { "wave_size", 22 }, { "bg_dim", 40 }, { "scheme", 0 } } },
        { "cat.video", "preset.podcast",  { { "visual", 2 }, { "intensity", 45 }, { "l_shapes", 0 }, { "l_wave", 0 },
                                            { "text_pos", 1 }, { "bg_dim", 60 }, { "scheme", 4 } } },
        { "cat.video", "preset.lyric",    { { "l_visual", 0 }, { "l_shapes", 0 }, { "wave_pos", 1 }, { "wave_size", 18 },
                                            { "text_pos", 3 }, { "text_size", 56 }, { "bg_dim", 55 } } },
        { "cat.club",  "preset.tunnel",   { { "visual", 3 }, { "intensity", 80 }, { "speed", 65 }, { "l_bg", 0 },
                                            { "l_wave", 0 }, { "shape", 1 }, { "scheme", 3 } } },
        { "cat.club",  "preset.terrain",  { { "visual", 4 }, { "intensity", 75 }, { "l_bg", 0 }, { "wave_pos", 2 },
                                            { "wave_size", 15 }, { "scheme", 3 }, { "shape", 2 } } },
        { "cat.club",  "preset.storm",    { { "visual", 0 }, { "intensity", 90 }, { "density", 85 }, { "jump", 80 },
                                            { "gravity", 45 }, { "l_bg", 0 }, { "l_wave", 0 }, { "scheme", 1 } } },
        { "cat.calm",  "preset.ring",     { { "visual", 2 }, { "intensity", 50 }, { "speed", 30 }, { "l_shapes", 0 },
                                            { "l_wave", 0 }, { "scheme", 2 } } },
        { "cat.calm",  "preset.dust",     { { "visual", 5 }, { "intensity", 40 }, { "density", 35 }, { "speed", 25 },
                                            { "kick_amt", 30 }, { "sparkle_amt", 80 }, { "scheme", 2 } } },

        // Themes: Bild + Farben + Visual + Schrift (Schrift: 0 Source Sans 3, 1 Manrope, 2 Bahnschrift, 3 Georgia,
        // 4 Impact, 5 Segoe Print, 6 Ink Free, 7 Consolas)
        { "cat.themes", "preset.t.synthwave", { { "bg_theme", 1 }, { "visual", 1 }, { "scheme", 3 }, { "bg_dim", 25 }, { "l_shapes", 0 },
                                                { "wave_style", 1 }, { "wave_size", 35 }, { "font", 2 }, { "tracking", 12 }, { "text_fx", 2 } } },
        { "cat.themes", "preset.t.lofi",      { { "bg_theme", 2 }, { "l_visual", 0 }, { "l_shapes", 0 }, { "scheme", 4 }, { "bg_dim", 20 },
                                                { "bg_motion", 15 }, { "wave_size", 25 }, { "font", 6 }, { "text_size", 84 } } },
        { "cat.themes", "preset.t.city",      { { "bg_theme", 3 }, { "visual", 1 }, { "scheme", 3 }, { "bg_dim", 30 }, { "intensity", 60 },
                                                { "wave_style", 1 }, { "font", 4 }, { "font_weight", 0 }, { "tracking", 6 }, { "text_fx", 2 } } },
        { "cat.themes", "preset.t.space",     { { "bg_theme", 4 }, { "visual", 5 }, { "scheme", 2 }, { "bg_dim", 20 }, { "density", 45 },
                                                { "l_wave", 0 }, { "text_pos", 1 }, { "font", 1 }, { "tracking", 20 }, { "font_weight", 0 } } },
        { "cat.themes", "preset.t.abstract",  { { "bg_theme", 5 }, { "visual", 0 }, { "scheme", 0 }, { "bg_dim", 55 }, { "density", 70 },
                                                { "l_wave", 0 }, { "l_shapes", 0 }, { "font", 1 } } },
        { "cat.themes", "preset.t.forest",    { { "bg_theme", 6 }, { "visual", 2 }, { "scheme", 4 }, { "bg_dim", 35 }, { "intensity", 45 },
                                                { "speed", 25 }, { "l_shapes", 0 }, { "l_wave", 0 }, { "font", 3 }, { "font_weight", 0 } } },
        { "cat.themes", "preset.t.beach",     { { "bg_theme", 7 }, { "l_visual", 0 }, { "scheme", 1 }, { "bg_dim", 20 }, { "l_shapes", 0 },
                                                { "wave_style", 1 }, { "wave_size", 40 }, { "font", 5 }, { "text_size", 80 } } },
        { "cat.themes", "preset.t.vapor",     { { "bg_theme", 8 }, { "visual", 2 }, { "scheme", 3 }, { "bg_dim", 15 }, { "shape", 2 },
                                                { "l_wave", 0 }, { "font", 7 }, { "tracking", 18 }, { "text_pos", 3 } } },
    };
}

AudioProcessorEditor* ViewerProcessor::createEditor()
{
    return new viewerui::AppEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ViewerProcessor(); }
