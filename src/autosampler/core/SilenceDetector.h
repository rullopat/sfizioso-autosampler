#pragma once

namespace samplemachine
{

class SilenceDetector
{
public:
    SilenceDetector() = default;

    void configure (float thresholdLinear, int minTailMs);
    void reset();
    void pushPeak (float peakLinear, int sliceMs);

    [[nodiscard]] bool isSilent() const noexcept;
    [[nodiscard]] int  getSilentMs() const noexcept;

private:
    float thresholdLinear = 0.001f;
    int   minTailMs       = 1000;
    int   silentMs        = 0;
};

} // namespace samplemachine
