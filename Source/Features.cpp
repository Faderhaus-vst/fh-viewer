#include "Features.h"
#include <algorithm>

void FeatureAnalyzer::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    const double lo = 30.0, hi = juce::jmin (16000.0, sampleRate * 0.45);
    for (int i = 0; i <= Features::numBins; ++i)
    {
        const double hz = lo * std::pow (hi / lo, (double) i / Features::numBins);
        binEdges[(size_t) i] = juce::jlimit (1, fftSize / 2 - 1, (int) std::round (hz * fftSize / sampleRate));
    }
    for (int i = 1; i <= Features::numBins; ++i)
        binEdges[(size_t) i] = juce::jmax (binEdges[(size_t) i], binEdges[(size_t) i - 1] + 1);
    blockSize = juce::jmax (16, (int) std::round (sampleRate * 0.004));
    lpCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 230.0f / (float) sampleRate);   // vier Pole: -3 dB bei ~100 Hz, -12 dB bei 220 Hz
    hpCoeff = std::exp (-juce::MathConstants<float>::twoPi * 30.0f / (float) sampleRate);
    fastSize = juce::jmax (8, (int) std::round (sampleRate * 0.002));
    fastCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 2000.0f / (float) sampleRate);
    reset();
}

void FeatureAnalyzer::reset()
{
    features = {};
    sinceKick = sinceSnare = sinceSparkle = sinceMidHit = sinceHighHit = 1.0f;
    power.fill (0.0f);
    prev1.fill (0.0f);
    prev2.fill (0.0f);
    rise.fill (0.0f);
    avgMidPower = avgHighPower = avgAllPower = 0.0f;
    lowFilter = {};
    blockFill = 0;
    blockSum = 0.0f;
    blocks.fill (0.0f);
    pendingPeak = 0.0f;
    pendingAge = -1.0f;
    bassPenalty = 0.0f;
    sinceWeakLow = sinceTonal = 1.0f;
    heldKick = 0;
    pendingBefore = weakPeak = weakBefore = 0.0f;
    fastBlocks.fill (0.0f);
    fastLp = fastSum = 0.0f;
    fastFill = 0;
    sinceAttack = 1.0f;
    future.clear();
}

void FeatureAnalyzer::setFuture (const float* mono, int numSamples)
{
    future.assign (mono, mono + juce::jmax (0, numSamples));
}

FeatureAnalyzer::BandRise FeatureAnalyzer::bandRise (double fromHz, double toHz, float averagePower)
{
    const int a = juce::jlimit (2, specBins - 2, (int) (fromHz * fftSize / sampleRate));
    const int b = juce::jlimit (a + 1, specBins - 1, (int) (toHz * fftSize / sampleRate));
    const auto n = (size_t) (b - a);
    BandRise r;
    for (int k = a; k < b; ++k)
    {
        r.sum += rise[(size_t) k];
        r.total += power[(size_t) k];
    }
    const auto median = [this, n] (const float* values)
    {
        scratch.assign (values, values + n);
        std::nth_element (scratch.begin(), scratch.begin() + (std::ptrdiff_t) (n / 2), scratch.end());
        return scratch[n / 2];
    };
    // Fläche oder Kamm? Median / Mittel des Zuwachses: Rauschen (ein Schlag, auch über Tönen: es füllt die Lücken
    // zwischen den Obertönen) ~0,5..0,7; ein neuer Ton hebt nur seine Obertöne, der Median bleibt bei null.
    const float mean = r.sum / (float) n;
    if (mean > 0.0f)
        r.flatness = median (rise.data() + a) / mean;
    // Bezug ist der Grund zwischen den Tönen (Median des vorigen Spektrums), nicht die Summe: so zählt ein Schlag
    // auch neben lautem Gesang
    // (dazu ein Mindestgrund 27 dB unter dem üblichen Pegel des Bandes: Einschwing-Knackser von Tönen zählen nicht)
    r.overFloor = mean / (median (prev1.data() + a) + 0.002f * averagePower / (float) n + 1.0e-12f);
    return r;
}

/** Ein neuer 4-ms-Block der Tiefton-Hüllkurve; bei einem Sprung: peak = Höhe, before = Pegel davor. */
bool FeatureAnalyzer::pushLowBlock (float rms, float& peak, float& beforeOut)
{
    for (int i = 0; i < numBlocks - 1; ++i)
        blocks[(size_t) i] = blocks[(size_t) i + 1];
    blocks[(size_t) numBlocks - 1] = rms * rms;   // Leistung des Blocks

    // Verglichen werden 24-ms-Mittel der Leistung (eine Periode tiefer Töne): so zählt, was dazukommt, unabhängig
    // von der Phasenlage zu einem stehenden Basston. Bezug: das lauteste 24-ms-Mittel der 110 ms davor.
    const int span = 6;
    const auto meanPower = [this, span] (int end)   // Blöcke end-5 .. end
    {
        float p = 0.0f;
        for (int i = end - span + 1; i <= end; ++i)
            p += blocks[(size_t) i];
        return p / (float) span;
    };
    float beforePower = 0.0f;
    for (int end = numBlocks - 1 - span; end >= numBlocks - 1 - span - 22; --end)
        beforePower = juce::jmax (beforePower, meanPower (end));
    // Die 24-ms-Mittel wellen bei tiefen Tönen noch um einige Prozent. Darum zählt das leisere der letzten beiden
    // Mittel: ein langsames Anschwellen (Schweben zwischen Bass und Kick-Ausklang) wird so nicht zum Sprung, und
    // die Schwelle kann niedriger liegen (ein Kick zählt auch über einem gleich lauten Basston).
    const float curPower = juce::jmin (meanPower (numBlocks - 1), meanPower (numBlocks - 2));
    const float cur = std::sqrt (curPower), before = std::sqrt (beforePower);
    const float gate = 0.012f;   // ~ -38 dBFS im Tiefton
    if (cur <= gate || cur <= 1.15f * before + 0.004f)
        return false;
    if (cur > peak)
    {
        peak = cur;
        beforeOut = before;
    }
    return true;
}

void FeatureAnalyzer::windowFrom (const float* left, const float* right, int64_t numSamples, int64_t endSample, float* out)
{
    if (right == nullptr)
        right = left;
    for (int i = 0; i < fftSize; ++i)
    {
        const int64_t s = endSample - fftSize + i;
        out[i] = (s >= 0 && s < numSamples && left != nullptr) ? 0.5f * (left[s] + right[s]) : 0.0f;
    }
}

namespace
{
    /** Glättung: schnell hoch (attack s), langsam runter (release s). */
    inline float follow (float current, float target, float dt, float attack, float release)
    {
        const float tau = target > current ? attack : release;
        const float k = 1.0f - std::exp (-dt / juce::jmax (1.0e-4f, tau));
        return current + (target - current) * k;
    }

    /** dB -> 0..1 über -66..-6 dB (Pegel relativ zu Vollaussteuerung eines Sinus). */
    inline float dbTo01 (float db, float lowDb = -66.0f, float highDb = -6.0f)
    {
        return juce::jlimit (0.0f, 1.0f, (db - lowDb) / (highDb - lowDb));
    }
}

const Features& FeatureAnalyzer::update (const float* window, float dt, int newSamples)
{
    dt = juce::jlimit (1.0e-3f, 0.25f, dt);
    if (newSamples < 0)
        newSamples = (int) std::round (dt * sampleRate);
    newSamples = juce::jlimit (0, (int) fftSize, newSamples);
    features.time += dt;

    // Pegel
    float sumSq = 0.0f;
    for (int i = 0; i < fftSize; ++i)
    {
        const float x = window[i] * gain;
        work[(size_t) i] = x;
        sumSq += x * x;
    }
    // die letzten ~20 ms für den Pegel (reagiert schneller als das ganze Fenster)
    float recentSq = 0.0f;
    const int recentN = juce::jmin (fftSize, (int) (sampleRate * 0.02));
    for (int i = fftSize - recentN; i < fftSize; ++i)
        recentSq += work[(size_t) i] * work[(size_t) i];
    const float rms = std::sqrt (recentSq / (float) juce::jmax (1, recentN));
    juce::ignoreUnused (sumSq);
    features.level = follow (features.level, juce::jmin (1.0f, rms), dt, 0.01f, 0.25f);

    // Spektrum
    hann.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
    std::fill (work.begin() + fftSize, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);
    // Normierung: Sinus mit Amplitude 1 -> Betrag ~ fftSize/4 (Hann) -> 0 dB
    const float norm = 4.0f / (float) fftSize;

    const auto bandPower = [&] (double fromHz, double toHz)
    {
        const int a = juce::jlimit (1, fftSize / 2 - 1, (int) (fromHz * fftSize / sampleRate));
        const int b = juce::jlimit (a + 1, fftSize / 2, (int) (toHz * fftSize / sampleRate));
        float p = 0.0f;
        for (int k = a; k < b; ++k)
        {
            const float m = work[(size_t) k] * norm;
            p += m * m;
        }
        return juce::Decibels::gainToDecibels (std::sqrt (p), -120.0f);
    };

    const float lowDb = bandPower (20.0, 150.0), midDb = bandPower (150.0, 2000.0), highDb = bandPower (2000.0, 16000.0);
    const float low = dbTo01 (lowDb), mid = dbTo01 (midDb), high = dbTo01 (highDb, -72.0f, -12.0f);
    features.low = follow (features.low, low, dt, 0.01f, 0.25f);
    features.mid = follow (features.mid, mid, dt, 0.015f, 0.3f);
    features.high = follow (features.high, high, dt, 0.005f, 0.2f);
    features.energy = juce::jlimit (0.0f, 1.0f, 0.45f * features.low + 0.35f * features.mid + 0.2f * features.high);

    for (int i = 0; i < Features::numBins; ++i)
    {
        float peak = 0.0f;
        for (int k = binEdges[(size_t) i]; k < binEdges[(size_t) i + 1]; ++k)
            peak = juce::jmax (peak, work[(size_t) k] * norm);
        // leichte Anhebung der Höhen (Musik fällt nach oben ab)
        const float tilt = 3.0f * (float) i / Features::numBins * 3.0f;
        const float v = dbTo01 (juce::Decibels::gainToDecibels (peak, -120.0f) + tilt, -72.0f, -6.0f);
        auto& s = features.spectrum[(size_t) i];
        s = follow (s, v, dt, 0.01f, 0.3f);
    }

    //--- Einsätze nur vom Schlagzeug ------------------------------------------------------------
    sinceKick += dt;
    sinceSnare += dt;
    sinceSparkle += dt;
    sinceMidHit += dt;
    sinceHighHit += dt;

    // Zuwachs je Bin gegenüber dem Maximum der letzten zwei Bilder und der Nachbar-Bins (Vibrato, gehaltene Töne
    // und langsames Anschwellen fallen heraus): nur was sich mehr als verdoppelt
    for (int k = 0; k < specBins; ++k)
    {
        const float m = work[(size_t) k] * norm;
        power[(size_t) k] = m * m;
    }
    rise[0] = rise[(size_t) specBins - 1] = 0.0f;
    for (int k = 1; k < specBins - 1; ++k)
    {
        const auto i = (size_t) k;
        const float ref = juce::jmax (juce::jmax (prev1[i - 1], prev1[i], prev1[i + 1]), juce::jmax (prev2[i - 1], prev2[i], prev2[i + 1]));
        rise[i] = juce::jmax (0.0f, power[i] - 2.0f * ref);
    }
    const auto midBand = bandRise (200.0, 2500.0, avgMidPower), highBand = bandRise (3500.0, 14000.0, avgHighPower);
    prev2 = prev1;
    prev1 = power;

    // perkussiv: der Zuwachs liegt als Fläche über dem Band und deutlich über dem Grund zwischen den Tönen
    // Mindestpegel: absolut (~ -43 / -47 dBFS Bandleistung) und 32 dB unter dem üblichen Gesamtpegel - leise
    // Einschwing-Geräusche lauter Töne sind kein Anschlag
    float allPower = 0.0f;
    for (int k = 2; k < specBins; ++k)
        allPower += power[(size_t) k];
    const float midGate = juce::jmax (5.0e-5f, 6.0e-4f * avgAllPower), highGate = juce::jmax (2.0e-5f, 6.0e-4f * avgAllPower);
    avgAllPower = follow (avgAllPower, allPower, dt, 0.3f, 0.3f);
    const bool midPerc = midBand.sum > midGate && midBand.flatness > 0.25f && midBand.overFloor > 3.0f;
    const bool highPerc = highBand.sum > highGate && highBand.flatness > 0.25f && highBand.overFloor > 3.0f;
    const bool highSome = highBand.sum > highGate && highBand.flatness > 0.15f && highBand.overFloor > 1.5f;
    const float avgMidPowerBefore = avgMidPower;
    avgMidPower = follow (avgMidPower, midBand.total, dt, 0.3f, 0.3f);
    avgHighPower = follow (avgHighPower, highBand.total, dt, 0.3f, 0.3f);
    // ein Ton setzt ein: deutlicher Zuwachs in den Mitten, aber nur auf den Obertönen (Kamm)
    sinceTonal += dt;
    if (midBand.sum > 0.6f * avgMidPowerBefore + midGate && midBand.flatness < 0.08f)
        sinceTonal = 0.0f;
    if (midPerc)   sinceMidHit = 0.0f;
    if (highPerc || highSome)  sinceHighHit = 0.0f;
    const bool click = sinceMidHit < 0.05f || sinceHighHit < 0.05f;   // Anschlag in Mitten oder Höhen, eben erst

    // Kick: Tiefton-Hüllkurve der neuen Samples in 4-ms-Blöcken
    bool lowCandidate = false, needsDecay = false;
    float lowPeak = 0.0f, lowBefore = 0.0f;
    sinceWeakLow += dt;
    // Anschlag: springt die Höhen-Hüllkurve in einem 2-ms-Block weit über das Mittel der 48 ms davor, ist das ein
    // Schlag (Snare, Hi-Hat, Klick des Kicks). Töne und Flächen schwellen dafür zu langsam an.
    float attack = 0.0f;
    sinceAttack += dt;
    for (int i = fftSize - newSamples; i < fftSize; ++i)
    {
        const float x = window[i] * gain;
        fastLp += fastCoeff * (x - fastLp);
        const float hi = x - fastLp;
        fastSum += hi * hi;
        if (++fastFill >= fastSize)
        {
            const float p = fastSum / (float) fastSize;
            float ref = 0.0f;
            for (auto b : fastBlocks)
                ref += b;
            ref /= (float) numFastBlocks;
            const float rms = std::sqrt (p), refRms = std::sqrt (ref);
            if (rms > 2.5f * refRms + 0.012f && sinceAttack > 0.05f)
            {
                attack = juce::jmax (attack, 0.3f + 0.7f * std::sqrt (juce::jlimit (0.0f, 1.0f, (rms - 2.5f * refRms) / 0.12f)));
                sinceAttack = 0.0f;
            }
            for (int k = 0; k < numFastBlocks - 1; ++k)
                fastBlocks[(size_t) k] = fastBlocks[(size_t) k + 1];
            fastBlocks[(size_t) numFastBlocks - 1] = p;
            fastSum = 0.0f;
            fastFill = 0;
        }
    }
    for (int i = fftSize - newSamples; i < fftSize; ++i)
    {
        const float y = lowFilter.process (window[i] * gain, lpCoeff, hpCoeff);
        blockSum += y * y;
        if (++blockFill >= blockSize)
        {
            if (pushLowBlock (std::sqrt (blockSum / (float) blockSize), lowPeak, lowBefore))
                lowCandidate = true;
            blockSum = 0.0f;
            blockFill = 0;
        }
    }

    // ein Tiefton-Sprung zählt sofort als Anschlag (etwas schwächer, solange er nicht als Kick bestätigt ist; nicht,
    // während klicklose Einsätze als Basstöne gesperrt sind)
    if (lowCandidate && bassPenalty <= 0.0f)
        attack = juce::jmax (attack, 0.6f * (0.3f + 0.7f * std::sqrt (juce::jlimit (0.0f, 1.0f, (lowPeak - lowBefore) / 0.15f))));

    // Sprung: Kick, wenn es einen Anschlag gibt (auch ein Bild später), sonst erst nach der Abkling-Prüfung
    needsDecay = lowCandidate && ! click;
    if (lowCandidate)
    {
        sinceWeakLow = 0.0f;
        weakPeak = lowPeak;
        weakBefore = lowBefore;
    }
    else if (click && sinceWeakLow < 0.06f && sinceKick > 0.14f)
    {
        lowCandidate = true;
        lowPeak = weakPeak;
        lowBefore = weakBefore;
    }
    if (click)
        pendingAge = -1.0f;   // der beobachtete Einsatz hatte doch einen Anschlag: Kick

    // gehaltener Ton statt Kick? Live: ein Einsatz ohne Klick wird beobachtet; steht er nach 130 ms noch, sind
    // weitere klicklose Einsätze für 2,5 s gesperrt.
    bassPenalty = juce::jmax (0.0f, bassPenalty - dt);
    if (pendingAge >= 0.0f)
    {
        pendingAge += dt;
        if (pendingAge >= 0.13f)
        {
            float now = 0.0f;
            for (int i = numBlocks - 6; i < numBlocks; ++i)
                now += blocks[(size_t) i];
            now = std::sqrt (now / 6.0f);
            if (now > pendingBefore + 0.6f * (pendingPeak - pendingBefore))
                bassPenalty = 2.5f;
            pendingAge = -1.0f;
        }
    }

    lastTrace = { lowCandidate, click, midPerc, highPerc, sinceTonal == 0.0f, heldKick == 1, needsDecay, lowPeak, lowBefore,
                  midBand.flatness, highBand.flatness, midBand.overFloor, highBand.overFloor };

    // ein klickloser Einsatz aus dem letzten Bild: Kick, wenn inzwischen kein Ton eingesetzt hat
    bool kickNow = false;
    if (heldKick == 1 && sinceTonal > 0.07f && sinceKick > 0.14f && sinceSnare > 0.11f)
        kickNow = true;
    heldKick = 0;

    if (lowCandidate && sinceKick > 0.14f && sinceSnare > 0.11f && ! kickNow)
    {
        kickNow = true;
        if (needsDecay)
        {
            if (! future.empty())
            {
                // Video: vorausschauen. Kick, wenn der Tiefton in den nächsten 60..160 ms wieder wenigstens zur Hälfte
                // auf den Pegel vor dem Einsatz zurückfällt. Gemessen am leisesten 24-ms-Mittel (eine Periode tiefer
                // Töne), damit die Welligkeit eines stehenden Tons nicht als Abklingen zählt.
                auto filter = lowFilter;
                float sum = 0.0f, early = lowPeak, late = 1.0e9f;
                int fill = 0;
                std::vector<float> ahead;
                for (auto x : future)
                {
                    const float y = filter.process (x * gain, lpCoeff, hpCoeff);
                    sum += y * y;
                    if (++fill >= blockSize)
                    {
                        ahead.push_back (sum / (float) blockSize);
                        sum = 0.0f;
                        fill = 0;
                    }
                }
                const int span = 6;
                for (int i = 0; i + span <= (int) ahead.size(); ++i)
                {
                    float mean = 0.0f;
                    for (int j = 0; j < span; ++j)
                        mean += ahead[(size_t) (i + j)];
                    const float rms = std::sqrt (mean / (float) span);
                    const float t = (float) (i * blockSize) / (float) sampleRate;
                    if (t < 0.04f)
                        early = juce::jmax (early, rms);
                    else if (t >= 0.06f)
                        late = juce::jmin (late, rms);
                }
                kickNow = late < lowBefore + 0.5f * (early - lowBefore);
            }
            else if (bassPenalty > 0.0f || lowPeak < 2.0f * lowBefore + 0.004f)
                kickNow = false;   // live, ohne Anschlag: nur ein deutlicher Sprung (kein Schweben von Bass und Kick-Ausklang)
            else
            {
                pendingPeak = lowPeak;
                pendingBefore = lowBefore;
                pendingAge = 0.0f;
            }
            // ohne Anschlag erst im nächsten Bild zeigen (bis dahin ist klar, ob ein Ton einsetzt)
            heldKick = kickNow ? 1 : 0;
            kickNow = false;
        }
    }
    future.clear();

    // Snare: breiter Zuwachs in den Mitten und zugleich etwas in den Höhen (ein Ton hat dort keinen Anschlag)
    // Kick und Snare teilen sich den Mindestabstand: ein Schlag = ein Impact
    const bool snareNow = midPerc && sinceHighHit < 0.05f && sinceSnare > 0.12f && sinceKick > 0.12f && ! kickNow;
    features.drumKick = kickNow;
    features.drumSnare = snareNow;
    features.kickHit = kickNow || snareNow;
    features.attack = features.kickHit ? juce::jmax (attack, 0.9f) : attack;
    features.sparkleHit = highPerc && sinceSparkle > 0.07f;
    if (kickNow)             sinceKick = 0.0f;
    if (snareNow)            sinceSnare = 0.0f;
    if (features.kickHit)    features.kick = 1.0f;
    if (features.sparkleHit) { features.sparkle = 1.0f; sinceSparkle = 0.0f; }
    features.kick *= std::exp (-dt / 0.18f);
    features.sparkle *= std::exp (-dt / 0.12f);
    juce::ignoreUnused (low, high);
    return features;
}
