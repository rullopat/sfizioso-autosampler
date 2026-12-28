#include "core/SustainLoopAnalyzer.h"

#include <cmath>
#include <limits>
#include <vector>

namespace samplemachine
{

namespace
{
    float computeRms (const float* samples, juce::int64 startIdx, juce::int64 endIdxExclusive)
    {
        if (samples == nullptr || endIdxExclusive <= startIdx)
            return 0.0f;

        double sumSq = 0.0;
        const juce::int64 n = endIdxExclusive - startIdx;
        for (juce::int64 i = startIdx; i < endIdxExclusive; ++i)
            sumSq += static_cast<double> (samples[i]) * static_cast<double> (samples[i]);

        return static_cast<float> (std::sqrt (sumSq / static_cast<double> (n)));
    }

    // Find the first sample index >= 'from' where the signal crosses zero
    // (sign change from previous sample). Returns -1 if none in [from, until).
    juce::int64 firstZeroCrossing (const float* samples, juce::int64 from, juce::int64 until)
    {
        if (samples == nullptr) return -1;
        for (juce::int64 i = juce::jmax<juce::int64> (1, from); i < until; ++i)
        {
            const float a = samples[i - 1];
            const float b = samples[i];
            if ((a <= 0.0f && b > 0.0f) || (a >= 0.0f && b < 0.0f))
                return i;
        }
        return -1;
    }

}

LoopPoints SustainLoopAnalyzer::analyzeBuffer (const float* samples,
                                               juce::int64 numSamples,
                                               double sampleRate,
                                               double sustainEndSec,
                                               juce::int64 attackEndSamples)
{
    LoopPoints out;

    if (samples == nullptr || numSamples <= 0 || sampleRate <= 0.0)
        return out;

    const juce::int64 defaultAttackSkip = static_cast<juce::int64> ((skipAttackMs / 1000.0) * sampleRate);
    const juce::int64 attackSkip  = attackEndSamples >= 0 ? attackEndSamples : defaultAttackSkip;
    const juce::int64 releaseSkip = static_cast<juce::int64> ((skipReleaseMs / 1000.0) * sampleRate);
    const juce::int64 minSustain  = static_cast<juce::int64> ((minSustainMs  / 1000.0) * sampleRate);

    const juce::int64 sustainEndCap = sustainEndSec > 0.0
        ? juce::jmin (numSamples, static_cast<juce::int64> (sustainEndSec * sampleRate))
        : numSamples;

    const juce::int64 sustainStart = attackSkip;
    const juce::int64 sustainEnd   = sustainEndCap - releaseSkip;

    if (sustainEnd - sustainStart < minSustain)
        return out;  // sample too short for a useful loop

    // Decay detection: compare RMS of first third vs last third of the sustain region.
    const juce::int64 sustainLen   = sustainEnd - sustainStart;
    const juce::int64 thirdLen     = sustainLen / 3;
    const juce::int64 firstThirdEnd  = sustainStart + thirdLen;
    const juce::int64 lastThirdStart = sustainEnd   - thirdLen;

    const float earlyRms = computeRms (samples, sustainStart,    firstThirdEnd);
    const float lateRms  = computeRms (samples, lastThirdStart, sustainEnd);

    // Treat as decaying if either:
    // (a) early RMS is essentially zero (silent capture, can't usefully loop), or
    // (b) the late third has fallen below the decay ratio of the early third.
    if (earlyRms < 1.0e-5f)
    {
        out.isDecaying = true;
        return out;
    }

    if (lateRms < decayingRmsRatio * earlyRms)
    {
        out.isDecaying = true;
        return out;
    }

    // Anchor loop_start at the first zero crossing past the attack, then find the
    // loop LENGTH whose wrap is seamless: the samples that follow loop_end must
    // line up with the samples at loop_start (sample[loop_start+k] ≈
    // sample[loop_end+1+k]). That's only true when the loop length is a whole
    // number of wave periods. The seamless length is a *specific* sample offset —
    // zero-crossing candidates (the old approach) almost never land on it, which
    // left a phase-misaligned wrap that bumps even after a crossfade. So scan at
    // sample resolution (coarse → fine) for the minimum wrap difference.
    const juce::int64 loopStart = [&]
    {
        const juce::int64 zc = firstZeroCrossing (samples, sustainStart + 1, sustainEnd);
        return zc >= 0 ? zc : sustainStart;
    }();

    // Match window: ~20 ms, spanning the fundamental down to ~50 Hz so a sub-period
    // length can't masquerade as a match.
    const juce::int64 matchWindow = juce::jmax<juce::int64> (
        256, juce::jmin<juce::int64> (static_cast<juce::int64> (0.020 * sampleRate),
                                      (sustainEnd - loopStart) / 2));

    auto wrapScore = [samples, numSamples, matchWindow, loopStart] (juce::int64 e) -> double
    {
        double sum = 0.0;
        juce::int64 n = 0;
        for (juce::int64 k = 0; k < matchWindow; ++k)
        {
            const juce::int64 b = e + 1 + k;
            if (b >= numSamples)
                break;
            const double d = static_cast<double> (samples[loopStart + k]) - static_cast<double> (samples[b]);
            sum += d * d;
            ++n;
        }
        return n > 0 ? sum / static_cast<double> (n) : std::numeric_limits<double>::max();
    };

    const juce::int64 lo = loopStart + minSustain;
    const juce::int64 hi = sustainEnd;
    if (hi <= lo)
        return out;

    // Coarse sweep, then refine ±coarseStep at sample resolution. coarseStep is
    // small enough not to step over a period minimum for any musical pitch.
    constexpr juce::int64 coarseStep = 4;
    juce::int64 bestEnd   = -1;
    double      bestScore = std::numeric_limits<double>::max();
    for (juce::int64 e = lo; e <= hi; e += coarseStep)
    {
        const double sc = wrapScore (e);
        if (sc < bestScore) { bestScore = sc; bestEnd = e; }
    }
    if (bestEnd < 0)
        return out;

    const juce::int64 r0 = juce::jmax (lo, bestEnd - coarseStep);
    const juce::int64 r1 = juce::jmin (hi, bestEnd + coarseStep);
    for (juce::int64 e = r0; e <= r1; ++e)
    {
        const double sc = wrapScore (e);
        if (sc < bestScore) { bestScore = sc; bestEnd = e; }
    }

    out.hasLoop   = true;
    out.loopStart = loopStart;
    out.loopEnd   = bestEnd;
    return out;
}

LoopPoints SustainLoopAnalyzer::refineLoop (const float* samples,
                                            juce::int64 numSamples,
                                            double sampleRate,
                                            juce::int64 loopStart,
                                            juce::int64 loopEnd,
                                            juce::int64 searchRadiusSamples)
{
    LoopPoints out;
    if (samples == nullptr || numSamples <= 0 || sampleRate <= 0.0)
        return out;
    if (loopStart < 0 || loopEnd <= loopStart || loopEnd >= numSamples)
        return out;

    // Same wrap metric as the auto search, but loop_start is FIXED (the operator
    // placed it) and only loop_end moves, within a tight radius.
    const juce::int64 matchWindow = juce::jmax<juce::int64> (
        256, juce::jmin<juce::int64> (static_cast<juce::int64> (0.020 * sampleRate),
                                      (loopEnd - loopStart) / 2));

    auto wrapScore = [samples, numSamples, matchWindow, loopStart] (juce::int64 e) -> double
    {
        double sum = 0.0;
        juce::int64 n = 0;
        for (juce::int64 k = 0; k < matchWindow; ++k)
        {
            const juce::int64 b = e + 1 + k;
            if (b >= numSamples)
                break;
            const double d = static_cast<double> (samples[loopStart + k]) - static_cast<double> (samples[b]);
            sum += d * d;
            ++n;
        }
        return n > 0 ? sum / static_cast<double> (n) : std::numeric_limits<double>::max();
    };

    const juce::int64 lo = juce::jmax<juce::int64> (loopStart + 1, loopEnd - searchRadiusSamples);
    const juce::int64 hi = juce::jmin<juce::int64> (numSamples - matchWindow - 2,
                                                    loopEnd + searchRadiusSamples);

    juce::int64 bestEnd   = loopEnd;
    double      bestScore = wrapScore (loopEnd);
    for (juce::int64 e = lo; e <= hi; ++e)
    {
        const double sc = wrapScore (e);
        if (sc < bestScore) { bestScore = sc; bestEnd = e; }
    }

    out.hasLoop   = true;
    out.loopStart = loopStart;
    out.loopEnd   = bestEnd;
    return out;
}

} // namespace samplemachine
