#include "AudioTap.h"

void AudioTap::prepare (double newSampleRate)
{
    sampleRate.store (newSampleRate);
    fifo.reset();
    if (captureBuffer.getNumSamples() > 0 && std::abs (captureRate.load() - newSampleRate) > 0.5)
    {
        // andere Samplerate: Puffer passend neu anlegen (Audio-Thread läuft während prepare nicht)
        state.store ((int) CaptureState::idle);
        capturedFrames.store (0);
        captureBuffer.setSize (0, 0);
    }
}

void AudioTap::push (const float* left, const float* right, int numSamples, bool transportPlaying) noexcept
{
    if (right == nullptr)
        right = left;

    // Ring für die Anzeige: was nicht passt, wird verworfen
    {
        const int n = juce::jmin (numSamples, fifo.getFreeSpace());
        if (n < numSamples)
            dropped.fetch_add (numSamples - n, std::memory_order_relaxed);
        if (n > 0)
        {
            int s1, n1, s2, n2;
            fifo.prepareToWrite (n, s1, n1, s2, n2);
            if (n1 > 0)
            {
                ring.copyFrom (0, s1, left, n1);
                ring.copyFrom (1, s1, right, n1);
            }
            if (n2 > 0)
            {
                ring.copyFrom (0, s2, left + n1, n2);
                ring.copyFrom (1, s2, right + n1, n2);
            }
            fifo.finishedWrite (n1 + n2);
        }
    }

    // Aufnahme
    auto st = (CaptureState) state.load (std::memory_order_acquire);
    if (st == CaptureState::armed && transportPlaying)
    {
        capturedFrames.store (0, std::memory_order_release);
        generation.fetch_add (1, std::memory_order_acq_rel);
        state.store ((int) CaptureState::recording, std::memory_order_release);
        st = CaptureState::recording;
        followTransport.store (true);
    }
    else if (st == CaptureState::recording && followTransport.load() && ! transportPlaying)
    {
        state.store ((int) CaptureState::idle, std::memory_order_release);
        st = CaptureState::idle;
    }
    if (st == CaptureState::recording)
    {
        const int pos = capturedFrames.load (std::memory_order_relaxed);
        const int cap = captureBuffer.getNumSamples();
        const int n = juce::jmin (numSamples, cap - pos);
        if (n > 0)
        {
            juce::FloatVectorOperations::copy (captureBuffer.getWritePointer (0) + pos, left, n);
            juce::FloatVectorOperations::copy (captureBuffer.getWritePointer (1) + pos, right, n);
            capturedFrames.store (pos + n, std::memory_order_release);
        }
        if (pos + n >= cap)
            state.store ((int) CaptureState::idle, std::memory_order_release);   // voll
    }
}

int AudioTap::pull (float* left, float* right, int maxFrames) noexcept
{
    const int n = juce::jmin (maxFrames, fifo.getNumReady());
    if (n <= 0)
        return 0;
    int s1, n1, s2, n2;
    fifo.prepareToRead (n, s1, n1, s2, n2);
    if (n1 > 0)
    {
        juce::FloatVectorOperations::copy (left, ring.getReadPointer (0, s1), n1);
        juce::FloatVectorOperations::copy (right, ring.getReadPointer (1, s1), n1);
    }
    if (n2 > 0)
    {
        juce::FloatVectorOperations::copy (left + n1, ring.getReadPointer (0, s2), n2);
        juce::FloatVectorOperations::copy (right + n1, ring.getReadPointer (1, s2), n2);
    }
    fifo.finishedRead (n1 + n2);
    return n1 + n2;
}

void AudioTap::discardPending() noexcept
{
    const int n = fifo.getNumReady();
    if (n > 0)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (n, s1, n1, s2, n2);
        fifo.finishedRead (n1 + n2);
    }
}

bool AudioTap::ensureCaptureBuffer()
{
    const double sr = sampleRate.load();
    const int wanted = (int) (sr * maxCaptureSeconds);
    if (captureBuffer.getNumSamples() == wanted)
        return true;
    if ((CaptureState) state.load() != CaptureState::idle)
        return false;
    try
    {
        captureBuffer.setSize (2, wanted, false, true, false);
    }
    catch (const std::bad_alloc&)
    {
        captureBuffer.setSize (0, 0);
        return false;
    }
    captureRate.store (sr);
    return true;
}

bool AudioTap::startCapture()
{
    stopCapture();
    if (! ensureCaptureBuffer())
        return false;
    captureRate.store (sampleRate.load());
    followTransport.store (false);
    capturedFrames.store (0, std::memory_order_release);
    generation.fetch_add (1, std::memory_order_acq_rel);
    state.store ((int) CaptureState::recording, std::memory_order_release);
    return true;
}

bool AudioTap::armCapture()
{
    stopCapture();
    if (! ensureCaptureBuffer())
        return false;
    captureRate.store (sampleRate.load());
    state.store ((int) CaptureState::armed, std::memory_order_release);
    return true;
}

void AudioTap::stopCapture() noexcept
{
    state.store ((int) CaptureState::idle, std::memory_order_release);
}

void AudioTap::clearCapture() noexcept
{
    stopCapture();
    capturedFrames.store (0, std::memory_order_release);
    generation.fetch_add (1, std::memory_order_acq_rel);
}

int AudioTap::loadIntoCapture (const juce::AudioBuffer<float>& source, double sourceSampleRate)
{
    stopCapture();
    if (! ensureCaptureBuffer())
        return 0;
    const int n = juce::jmin (source.getNumSamples(), captureBuffer.getNumSamples());
    const int chans = source.getNumChannels();
    if (chans == 0)
        return 0;
    for (int ch = 0; ch < 2; ++ch)
        captureBuffer.copyFrom (ch, 0, source, juce::jmin (ch, chans - 1), 0, n);
    captureRate.store (sourceSampleRate);
    capturedFrames.store (n, std::memory_order_release);
    generation.fetch_add (1, std::memory_order_acq_rel);
    return n;
}

juce::AudioBuffer<float> AudioTap::copyCapture() const
{
    const int n = captured();
    juce::AudioBuffer<float> out (2, juce::jmax (0, n));
    if (n > 0)
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, 0, captureBuffer, ch, 0, n);
    return out;
}
