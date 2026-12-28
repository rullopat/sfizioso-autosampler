#include "core/SilenceDetector.h"

#include <algorithm>

namespace samplemachine
{

void SilenceDetector::configure (float threshold, int minTail)
{
    thresholdLinear = std::max (0.0f, threshold);
    minTailMs       = std::max (0, minTail);
    silentMs        = 0;
}

void SilenceDetector::reset()
{
    silentMs = 0;
}

void SilenceDetector::pushPeak (float peak, int sliceMs)
{
    if (peak < thresholdLinear)
        silentMs += std::max (0, sliceMs);
    else
        silentMs = 0;
}

bool SilenceDetector::isSilent() const noexcept
{
    return silentMs >= minTailMs;
}

int SilenceDetector::getSilentMs() const noexcept
{
    return silentMs;
}

} // namespace samplemachine
