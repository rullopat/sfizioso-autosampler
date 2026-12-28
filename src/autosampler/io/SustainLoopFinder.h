#pragma once

#include "core/SustainLoopAnalyzer.h"

#include <juce_core/juce_core.h>

namespace samplemachine
{

class SustainLoopFinder
{
public:
    // Reads the WAV at 'wavFile', analyses channel 0, returns suggested loop points.
    // sustainEndSec bounds the analysis region (passed through to the analyzer); pass <= 0 to
    // use the whole buffer.
    // attackEndSamples overrides where the loop region starts; pass < 0 to use the default.
    // On any read failure: returns { hasLoop=false, isDecaying=false }.
    static LoopPoints analyze (const juce::File& wavFile,
                               double sustainEndSec       = -1.0,
                               juce::int64 attackEndSamples = -1);

    // Maps a [startPct, endPct] search window (0..1) onto the sample's musical
    // BODY — the span between the first and last samples above a small amplitude
    // floor — instead of the raw file. Leading silence / pre-roll and the silent
    // tail no longer skew the percentages, so a window like 40–90% lands on the
    // sustaining content even when the note starts late in the recording. The
    // returned LoopPoints carries bodyStart/bodyEnd (the detected body, in
    // samples) so callers can show where the window actually fell.
    // noteOffSec (> 0) caps the search at note-off so the loop never lands in the
    // release tail; pass <= 0 to search the whole detected body.
    // On any read failure: returns { hasLoop=false }.
    static LoopPoints analyzeWindow (const juce::File& wavFile,
                                     double startPct,
                                     double endPct,
                                     double noteOffSec = -1.0);

    // Snap a manual loop (fractions 0..1 of the WAV) to a seamless wrap —
    // loop_start stays put, loop_end is nudged within ±snapRadiusSec to the nearest
    // phase-aligned point. On read failure / degenerate range: { hasLoop=false }.
    static LoopPoints refineManualLoop (const juce::File& wavFile,
                                        double startFrac,
                                        double endFrac,
                                        double snapRadiusSec = 0.025);
};

} // namespace samplemachine
