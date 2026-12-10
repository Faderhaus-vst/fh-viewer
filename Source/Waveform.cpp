#include "Waveform.h"

namespace
{
    inline float sampleOf (const float* l, const float* r, int64_t i, int channel) noexcept
    {
        switch (channel)
        {
            case 0:  return l[i];
            case 1:  return r[i];
            default: return 0.5f * (l[i] + r[i]);
        }
    }
}

void waveColumnsFromSamples (const float* left, const float* right, int64_t start, int64_t end, int numColumns,
                             int channel, std::vector<WaveColumn>& out)
{
    out.assign ((size_t) juce::jmax (0, numColumns), {});
    if (numColumns <= 0 || end <= start || left == nullptr)
        return;
    if (right == nullptr)
        right = left;
    const double per = (double) (end - start) / numColumns;
    for (int c = 0; c < numColumns; ++c)
    {
        const auto a = start + (int64_t) std::floor (c * per);
        const auto b = juce::jmax (a + 1, start + (int64_t) std::floor ((c + 1) * per));
        WaveBlock blk;
        for (auto i = a; i < b && i < end; ++i)
            blk.add (sampleOf (left, right, i, channel));
        out[(size_t) c] = blk.column();
    }
}

//==============================================================================
WaveHistory::WaveHistory()
{
    for (auto& b : blocks)
        b.assign ((size_t) capacity, {});
}

void WaveHistory::reset()
{
    for (auto& b : blocks)
        std::fill (b.begin(), b.end(), WaveBlock {});
    for (auto& p : pending)
        p = {};
    written = 0;
}

void WaveHistory::add (const float* left, const float* right, int numSamples)
{
    if (right == nullptr)
        right = left;
    for (int i = 0; i < numSamples; ++i)
    {
        pending[0].add (left[i]);
        pending[1].add (right[i]);
        pending[2].add (0.5f * (left[i] + right[i]));
        if (pending[0].count >= blockSize)
        {
            const auto slot = (size_t) (written % capacity);
            for (int ch = 0; ch < 3; ++ch)
            {
                blocks[ch][slot] = pending[ch];
                pending[ch] = {};
            }
            ++written;
        }
    }
}

void WaveHistory::columns (int samples, int numColumns, int channel, std::vector<WaveColumn>& out) const
{
    out.assign ((size_t) juce::jmax (0, numColumns), {});
    if (numColumns <= 0)
        return;
    channel = juce::jlimit (0, 2, channel);
    const double span = juce::jlimit (1.0, (double) capacity - 1.0, (double) samples / blockSize);   // Blöcke im Fenster
    const double per = span / numColumns;
    const double first = (double) written - span;
    for (int c = 0; c < numColumns; ++c)
    {
        auto a = (int64_t) std::floor (first + c * per);
        auto b = juce::jmax (a + 1, (int64_t) std::floor (first + (c + 1) * per));
        WaveBlock blk;
        for (auto i = a; i < b; ++i)
            if (i >= 0 && i < written)
                blk.merge (blocks[channel][(size_t) (i % capacity)]);
        out[(size_t) c] = blk.column();
    }
}

//==============================================================================
void WaveSummary::clear()
{
    for (auto& b : blocks)
        b.clear();
    for (auto& b : coarse)
        b.clear();
    covered = 0;
}

void WaveSummary::update (const float* left, const float* right, int numSamples)
{
    if (left == nullptr || numSamples <= covered)
    {
        if (numSamples < covered)
            clear();
        if (left == nullptr || numSamples <= covered)
            return;
    }
    if (right == nullptr)
        right = left;

    // letzten (evtl. unvollständigen) Block neu rechnen
    int start = (covered / blockSize) * blockSize;
    const auto firstBlock = (size_t) (start / blockSize);
    for (auto& b : blocks)
        b.resize (firstBlock);

    for (int s = start; s < numSamples; s += blockSize)
    {
        WaveBlock blk[3];
        const int e = juce::jmin (numSamples, s + blockSize);
        for (int i = s; i < e; ++i)
        {
            blk[0].add (left[i]);
            blk[1].add (right[i]);
            blk[2].add (0.5f * (left[i] + right[i]));
        }
        for (int ch = 0; ch < 3; ++ch)
            blocks[ch].push_back (blk[ch]);
    }
    covered = numSamples;

    // grobe Ebene: ab dem ersten betroffenen Grobblock neu zusammenfassen
    const auto firstCoarse = firstBlock / (size_t) coarseFactor;
    for (int ch = 0; ch < 3; ++ch)
    {
        coarse[ch].resize (firstCoarse);
        for (size_t b = firstCoarse * (size_t) coarseFactor; b < blocks[ch].size(); b += (size_t) coarseFactor)
        {
            WaveBlock sum;
            for (size_t k = b; k < juce::jmin (blocks[ch].size(), b + (size_t) coarseFactor); ++k)
                sum.merge (blocks[ch][k]);
            coarse[ch].push_back (sum);
        }
    }
}

void WaveSummary::columns (const float* left, const float* right, double startSample, double endSample, int numColumns,
                           int channel, std::vector<WaveColumn>& out) const
{
    out.assign ((size_t) juce::jmax (0, numColumns), {});
    if (numColumns <= 0 || endSample <= startSample || left == nullptr || covered == 0)
        return;
    channel = juce::jlimit (0, 2, channel);
    const double per = (endSample - startSample) / numColumns;

    if (per < blockSize)
    {
        // nah: direkt aus den Samples
        for (int c = 0; c < numColumns; ++c)
        {
            const auto a = (int64_t) std::floor (startSample + c * per);
            const auto b = juce::jmax (a + 1, (int64_t) std::floor (startSample + (c + 1) * per));
            if (b <= 0 || a >= covered)
                continue;
            std::vector<WaveColumn> one;
            waveColumnsFromSamples (left, right, juce::jmax ((int64_t) 0, a), juce::jmin ((int64_t) covered, b), 1, channel, one);
            out[(size_t) c] = one[0];
        }
        return;
    }

    const bool useCoarse = per >= (double) blockSize * coarseFactor;
    const auto& src = useCoarse ? coarse[channel] : blocks[channel];
    const double size = useCoarse ? (double) blockSize * coarseFactor : (double) blockSize;
    for (int c = 0; c < numColumns; ++c)
    {
        const auto a = (int64_t) std::floor ((startSample + c * per) / size);
        const auto b = juce::jmax (a + 1, (int64_t) std::floor ((startSample + (c + 1) * per) / size));
        WaveBlock blk;
        for (auto i = juce::jmax ((int64_t) 0, a); i < b && i < (int64_t) src.size(); ++i)
            blk.merge (src[(size_t) i]);
        out[(size_t) c] = blk.column();
    }
}
