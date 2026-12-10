#include "PreviewRenderer.h"

PreviewRenderer::PreviewRenderer() : juce::Thread ("FH Viewer preview")
{
    startThread (juce::Thread::Priority::low);
}

PreviewRenderer::~PreviewRenderer()
{
    signalThreadShouldExit();
    wake.signal();
    stopThread (4000);
}

void PreviewRenderer::submit (Job job)
{
    {
        std::lock_guard<std::mutex> l (lock);
        if (blockingBatches.load() > 0)
            return;   // ein Editor-Bild wird gerade gerechnet
        // Vorläufe (nur Simulation) bleiben erhalten, ein wartendes Bild wird ersetzt
        if (! pending.empty() && pending.back().render)
            pending.pop_back();
        pending.push_back (std::move (job));
    }
    wake.signal();
}

bool PreviewRenderer::fetch (juce::Image& out)
{
    std::lock_guard<std::mutex> l (lock);
    if (! fresh)
        return false;
    out = latest;
    fresh = false;
    return true;
}

juce::String PreviewRenderer::getError() const
{
    std::lock_guard<std::mutex> l (lock);
    return error;
}

bool PreviewRenderer::renderBlocking (std::vector<Job> jobs, juce::Image& out, int timeoutMs)
{
    {
        std::lock_guard<std::mutex> l (lock);
        pending = std::move (jobs);
        fresh = false;
        blockingBatches.store (1);
        done.reset();
    }
    wake.signal();
    const bool ok = done.wait (timeoutMs);
    std::lock_guard<std::mutex> l (lock);
    blockingBatches.store (0);
    if (ok && fresh)
    {
        out = latest;
        fresh = false;
        return true;
    }
    return false;
}

void PreviewRenderer::run()
{
    juce::String err;
    if (! context.create())
        err = context.error();
    else if (! renderer.init (err))
        context.destroy();
    {
        std::lock_guard<std::mutex> l (lock);
        error = err;
    }
    ready.store (err.isEmpty());

    while (! threadShouldExit())
    {
        GlOffscreen::pumpMessages();
        wake.wait (100);
        for (;;)
        {
            Job job;
            bool last = false;
            {
                std::lock_guard<std::mutex> l (lock);
                if (pending.empty())
                    break;
                job = std::move (pending.front());
                pending.erase (pending.begin());
                last = pending.empty();
            }
            if (ready.load())
                process (job);
            if (last && blockingBatches.load() > 0)
                done.signal();
            if (threadShouldExit())
                break;
        }
    }
    if (ready.load())
    {
        renderer.release();
        context.destroy();
    }
    done.signal();
}

void PreviewRenderer::process (Job& job)
{
    renderer.setBackground (job.background, job.backgroundId);
    renderer.setScope (job.beam.data(), (int) job.beam.size(), job.scopeParams);
    if (job.width > 0 && job.height > 0)
        renderer.setSizeHint (juce::jlimit (16, 1920, job.width), juce::jlimit (16, 1080, job.height));
    renderer.setVisualsAudio (job.audioL.data(), job.audioR.data(), (int) juce::jmin (job.audioL.size(), job.audioR.size()), job.audioRate);
    renderer.advance (job.settings, job.features, job.dt);
    if (! job.render)
        return;

    const int w = juce::jlimit (16, 1920, job.width), h = juce::jlimit (16, 1080, job.height);
    const auto key = scene::textKey (job.settings, w, h);
    if (key != textKey)
    {
        textKey = key;
        textImage = scene::renderText (job.settings, w, h);
    }
    renderer.setText (textImage, textKey);

    if (! context.begin (w, h))
    {
        std::lock_guard<std::mutex> l (lock);
        error = context.error();
        return;
    }
    renderer.render (job.settings, job.features, job.wave, w, h);
    juce::Image img;
    if (context.read (img))
    {
        std::lock_guard<std::mutex> l (lock);
        latest = img;
        fresh = true;
    }
}
