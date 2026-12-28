#include "core/LoopCrossfadeBaker.h"

#include <cmath>

namespace samplemachine
{

int LoopCrossfadeBaker::bake (float* s,
                              juce::int64 numSamples,
                              juce::int64 loopStart,
                              juce::int64 loopEnd,
                              int xfadeSamples)
{
    if (s == nullptr || numSamples <= 0)
        return 0;
    // Need a real loop, room for a lead-in before it, and loopEnd in range.
    if (loopStart < 1 || loopEnd <= loopStart || loopEnd >= numSamples)
        return 0;

    const juce::int64 loopLen = loopEnd - loopStart + 1;

    juce::int64 n = xfadeSamples;
    n = juce::jmin (n, loopStart);   // lead-in [loopStart-n, loopStart-1] must exist
    n = juce::jmin (n, loopLen);     // window must stay inside the loop
    if (n < 2)
        return 0;

    // window k∈[0,n-1]: dst = loopEnd-n+1+k, lead = loopStart-n+k.
    // Since n ≤ loopLen the window starts at ≥ loopStart and the lead-in ends at
    // loopStart-1, so read (lead) and write (dst) never overlap — in place is safe.
    //
    // LINEAR (equal-gain) crossfade, not equal-power: the tail and the lead-in are
    // the SAME steady-state material (correlated), so a*x + (1-a)*x = x stays flat.
    // Equal-power (cos/sin) would sum correlated content to ~+3 dB mid-window —
    // that's exactly the audible "bump" sfizz's runtime crossfade produces.
    for (juce::int64 k = 0; k < n; ++k)
    {
        const float t    = static_cast<float> (k) / static_cast<float> (n - 1); // 0..1
        const float fOut = 1.0f - t; // natural tail → 0
        const float fIn  = t;        // lead-in     → 1

        const juce::int64 dst  = loopEnd   - n + 1 + k;
        const juce::int64 lead = loopStart - n + k;
        s[dst] = s[dst] * fOut + s[lead] * fIn;
    }

    return static_cast<int> (n);
}

} // namespace samplemachine
