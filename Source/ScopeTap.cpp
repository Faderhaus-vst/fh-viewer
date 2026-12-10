#include "ScopeTap.h"

bool ScopeTap::prepareCapture (int numFrames)
{
    if ((int) buffer.size() >= numFrames && numFrames > 0)
        return true;
    if (! buffer.empty() || numFrames <= 0)
        return ! buffer.empty();   // einmal angelegt wird nicht umgebaut, solange Audio läuft
    try
    {
        buffer.assign ((size_t) numFrames, Packed { 0, 0, 0, 0 });
    }
    catch (const std::bad_alloc&)
    {
        buffer.clear();
        return false;
    }
    return true;
}

void ScopeTap::releaseCapture()
{
    count.store (0);
    capturedGeneration.store (-1);
    buffer.clear();
    buffer.shrink_to_fit();
}

fh::scopelink::DisplayParams ScopeTap::capturedParams() const
{
    const juce::SpinLock::ScopedLockType l (paramsLock);
    return lastParams;
}

void ScopeTap::process (bool recording, int audioCaptured, int generation) noexcept
{
    const int slot = followed.load (std::memory_order_relaxed);
    if (slot < 0)
        return;
    if (slot != lastSlot)
    {
        cursor = {};
        lastSlot = slot;
    }
    const int got = reader.read (slot, cursor, scratch.data(), (int) scratch.size());

    if (! recording || buffer.empty())
        return;

    if (capturedGeneration.load (std::memory_order_relaxed) != generation)
    {
        capturedGeneration.store (generation, std::memory_order_release);
        count.store (0, std::memory_order_release);
    }

    // zeitgleich zum Audio: die neuen Samples enden an der Audio-Position; Lücken bleiben dunkel (z = 0)
    const int cap = (int) buffer.size();
    const int target = juce::jmin (audioCaptured, cap);
    int pos = count.load (std::memory_order_relaxed);
    const int start = juce::jmax (0, target - got);
    for (; pos < start; ++pos)
        buffer[(size_t) pos] = { 0, 0, 0, 0 };
    const int skip = got - (target - start);   // mehr Strahl als Platz: die ältesten weglassen
    for (int i = juce::jmax (0, skip); i < got && start + (i - juce::jmax (0, skip)) < target; ++i)
        buffer[(size_t) (start + (i - juce::jmax (0, skip)))] = pack (scratch[(size_t) i]);
    count.store (target, std::memory_order_release);

    // Anzeigeparameter merken (ohne zu warten)
    const juce::SpinLock::ScopedTryLockType l (paramsLock);
    if (l.isLocked())
        reader.readParams (slot, lastParams);
}
