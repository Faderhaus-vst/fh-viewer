#include "VideoExporter.h"
#include "GlOffscreen.h"
#include "SceneRenderer.h"
#include "Mp4Writer.h"
#include "ViewerProcessor.h"
#include <juce_events/juce_events.h>

VideoExporter::VideoExporter() : juce::Thread ("FH Viewer video") {}

VideoExporter::~VideoExporter()
{
    cancel();
    stopThread (10000);
}

bool VideoExporter::start (Job j)
{
    if (isThreadRunning())
        return false;
    job = std::move (j);
    output = job.output;
    progress.store (0.0f);
    cancelRequested.store (false);
    state.store (State::running);
    {
        std::lock_guard<std::mutex> l (messageLock);
        message.clear();
    }
    startThread (juce::Thread::Priority::normal);
    return true;
}

void VideoExporter::cancel()
{
    cancelRequested.store (true);
}

juce::String VideoExporter::getMessage() const
{
    std::lock_guard<std::mutex> l (messageLock);
    return message;
}

int VideoExporter::frameCount (int numSamples, double sampleRate, int fps)
{
    return juce::jmax (1, (int) std::ceil ((double) numSamples / sampleRate * fps - 1.0e-9));
}

void VideoExporter::run()
{
    juce::String err;
    const bool ok = render (job, err, [this] (float p)
    {
        progress.store (p);
        return ! cancelRequested.load() && ! threadShouldExit();
    });
    {
        std::lock_guard<std::mutex> l (messageLock);
        message = err;
    }
    state.store (ok ? State::done : cancelRequested.load() ? State::cancelled : State::failed);
    job.audio.setSize (0, 0);
    job.background = {};

    juce::MessageManager::callAsync ([safe = juce::WeakReference<VideoExporter> (this)]
    {
        if (auto* e = safe.get())
            if (e->onFinished != nullptr)
                e->onFinished();
    });
}

namespace
{
    /** Auf 48 kHz umrechnen (gefensterter Sinc), wenn AAC die Rate nicht kann. */
    juce::AudioBuffer<float> resampled (const juce::AudioBuffer<float>& in, double from, double& to)
    {
        to = from;
        if (std::abs (from - 44100.0) < 0.5 || std::abs (from - 48000.0) < 0.5)
        {
            to = std::round (from);
            return in;
        }
        to = 48000.0;
        const double ratio = from / to;
        const int outN = (int) std::ceil (in.getNumSamples() / ratio);
        juce::AudioBuffer<float> out (in.getNumChannels(), juce::jmax (1, outN));
        out.clear();
        for (int ch = 0; ch < in.getNumChannels(); ++ch)
        {
            juce::WindowedSincInterpolator interp;
            interp.process (ratio, in.getReadPointer (ch), out.getWritePointer (ch), outN, in.getNumSamples(), 0);
        }
        return out;
    }

    /** Laufende Wellenform: die letzten 'span' Samples bis end, davor Stille. */
    void scrollingColumns (const float* l, const float* r, int64_t n, int64_t end, int64_t span, int cols, std::vector<WaveColumn>& out)
    {
        out.assign ((size_t) cols, {});
        const double per = (double) span / cols;
        for (int c = 0; c < cols; ++c)
        {
            const auto a = end - span + (int64_t) std::floor (c * per);
            const auto b = end - span + (int64_t) std::floor ((c + 1) * per);
            WaveBlock blk;
            for (auto i = juce::jmax ((int64_t) 0, a); i < b && i < n; ++i)
                blk.add (0.5f * (l[i] + r[i]));
            out[(size_t) c] = blk.column();
        }
    }
}

bool VideoExporter::render (const Job& job, juce::String& error, const std::function<bool (float)>& progress)
{
    if (job.audio.getNumSamples() <= 0 || job.audio.getNumChannels() <= 0)
    {
        error = "no audio";
        return false;
    }

    // Audio: Stereo, AAC-taugliche Samplerate
    juce::AudioBuffer<float> stereo (2, job.audio.getNumSamples());
    for (int ch = 0; ch < 2; ++ch)
        stereo.copyFrom (ch, 0, job.audio, juce::jmin (ch, job.audio.getNumChannels() - 1), 0, job.audio.getNumSamples());
    double sr = job.sampleRate;
    const auto audio = resampled (stereo, job.sampleRate, sr);
    const int n = audio.getNumSamples();
    const float* L = audio.getReadPointer (0);
    const float* R = audio.getReadPointer (1);

    const int fps = juce::jlimit (1, 120, job.fps);
    const int w = job.width & ~1, h = job.height & ~1;
    const int frames = frameCount (n, sr, fps);
    const float dt = 1.0f / (float) fps;

    GlOffscreen gl;
    if (! gl.create())
    {
        error = gl.error();
        return false;
    }
    SceneRenderer scene;
    if (! scene.init (error))
        return false;
    scene.reset (job.seed);
    scene.setSizeHint (w, h);
    scene.setBackground (job.background, job.background.isValid() ? 1 : -1);
    const auto textImage = scene::renderText (job.settings, w, h);
    scene.setText (textImage, scene::textKey (job.settings, w, h));

    Mp4Writer writer;
    Mp4Writer::Options opt;
    opt.width = w;
    opt.height = h;
    opt.fps = fps;
    opt.sampleRate = (int) sr;
    opt.channels = 2;
    if (! writer.open (job.output, opt))
    {
        error = writer.error();
        scene.release();
        return false;
    }

    FeatureAnalyzer analyzer;
    analyzer.prepare (sr);
    analyzer.setSensitivity (job.sensitivityDb);
    std::vector<float> window ((size_t) FeatureAnalyzer::fftSize), futureMono;

    WaveSummary summary;
    summary.update (L, R, n);
    WaveStrip strip;
    const bool track = job.settings.waveStyle == viewer::waveTrack;
    if (track)
        summary.columns (L, R, 0.0, (double) n, 180, 2, strip.columns);

    // Oszilloskop: Strahl je Bild (aufgenommen oder aus dem Stereosignal)
    const bool scopeOn = job.settings.layerVisual && job.settings.visual == viewer::visScope;
    auto scopeParams = job.scopeParams;
    scopeParams.sampleRate = (float) (job.beam.empty() ? sr : job.sampleRate);
    if (job.beam.empty())
        scopeParams.beamSigma = fh::scopelink::beamSigmaForFocus (scopeParams.focus);
    std::vector<fh::scopelink::BeamSample> beamFrame;

    juce::AudioBuffer<float> chunk (2, (int) std::ceil (sr / fps) + 2);
    std::vector<uint8_t> pixels;
    bool ok = true;

    for (int k = 0; k < frames && ok; ++k)
    {
        // Merkmale bis zur Mitte dieses Bildes
        const auto centre = (int64_t) std::llround ((k + 0.5) * sr / fps);
        FeatureAnalyzer::windowFrom (L, R, n, centre, window.data());
        // Vorausschau für die Kick-Erkennung (klingt der Tiefton ab?)
        {
            const auto f0 = juce::jlimit ((int64_t) 0, (int64_t) n, centre);
            const auto f1 = juce::jmin ((int64_t) n, f0 + (int64_t) (FeatureAnalyzer::futureSeconds * sr));
            futureMono.resize ((size_t) (f1 - f0));
            for (auto i = f0; i < f1; ++i)
                futureMono[(size_t) (i - f0)] = 0.5f * (L[i] + R[i]);
            analyzer.setFuture (futureMono.data(), (int) futureMono.size());
        }
        const auto& f = analyzer.update (window.data(), dt);
        if (scopeOn)
        {
            beamFrame.clear();
            if (! job.beam.empty())
            {
                const auto b0 = (int64_t) std::llround ((double) k * job.sampleRate / fps);
                const auto b1 = juce::jmin ((int64_t) job.beam.size(), (int64_t) std::llround ((double) (k + 1) * job.sampleRate / fps));
                for (auto i = b0; i < b1; ++i)
                    beamFrame.push_back (ScopeTap::unpack (job.beam[(size_t) i]));
            }
            else
            {
                const auto s0 = (int64_t) std::llround ((double) k * sr / fps);
                const auto s1 = juce::jmin ((int64_t) n, (int64_t) std::llround ((double) (k + 1) * sr / fps));
                for (auto i = s0; i < s1; ++i)
                    beamFrame.push_back ({ L[i], R[i], 1.0f });
            }
            scene.setScope (beamFrame.data(), (int) beamFrame.size(), scopeParams);
        }
        if (job.settings.layerVisual && job.settings.visual == viewer::visScene)
        {
            // FH Visuals: Audio bis zum Ende dieses Bildes
            const auto s0 = juce::jmin ((int64_t) n, (int64_t) std::llround ((double) k * sr / fps));
            const auto s1 = juce::jmin ((int64_t) n, (int64_t) std::llround ((double) (k + 1) * sr / fps));
            scene.setVisualsAudio (L + s0, R + s0, (int) (s1 - s0), sr);
        }
        scene.advance (job.settings, f, dt);

        if (track)
            strip.progress = (float) juce::jlimit (0.0, 1.0, (double) centre / n);
        else
            scrollingColumns (L, R, n, centre, (int64_t) (3.0 * sr), 150, strip.columns);

        if (! gl.begin (w, h))
        {
            error = gl.error();
            ok = false;
            break;
        }
        scene.render (job.settings, f, strip, w, h);
        if (! gl.read (pixels) || ! writer.writeFrame (pixels.data(), w * 4))
        {
            error = writer.error().isNotEmpty() ? writer.error() : juce::String ("frame");
            ok = false;
            break;
        }

        // Audio dieses Bildes (am Ende mit Stille bis zur vollen Bilddauer)
        const auto a0 = (int64_t) std::llround ((double) k * sr / fps);
        const auto a1 = (int64_t) std::llround ((double) (k + 1) * sr / fps);
        const int len = (int) (a1 - a0);
        chunk.setSize (2, len, false, false, true);
        chunk.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto avail = juce::jlimit ((int64_t) 0, (int64_t) len, (int64_t) n - a0);
            if (avail > 0)
                chunk.copyFrom (ch, 0, audio, ch, (int) a0, (int) avail);
        }
        if (! writer.writeAudio (chunk.getArrayOfReadPointers(), 2, len))
        {
            error = writer.error();
            ok = false;
            break;
        }

        GlOffscreen::pumpMessages();
        if (progress != nullptr && ! progress ((float) (k + 1) / (float) frames))
        {
            error = "cancelled";
            ok = false;
        }
    }

    scene.release();
    gl.destroy();
    if (! ok)
    {
        writer.abort();
        job.output.deleteFile();
        return false;
    }
    if (! writer.finish())
    {
        error = writer.error();
        job.output.deleteFile();
        return false;
    }
    return true;
}
