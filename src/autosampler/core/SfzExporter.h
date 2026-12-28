#pragma once

#include "core/SamplingSession.h"
#include "core/SustainLoopAnalyzer.h"

#include <juce_core/juce_core.h>

#include <map>
#include <optional>

namespace samplemachine
{

class SfzExporter
{
public:
    struct Result
    {
        bool         success = false;
        juce::File   sfzFile;
        juce::File   bundleFile;
        juce::String errorMessage;
    };

    using LoopInfoByFilename = std::map<juce::String, LoopPoints>;

    // Pure text generator. If loopInfo is provided, regions whose 'sample=' filename
    // is a key in the map will get loop_start/loop_end/loop_mode opcodes emitted.
    static juce::String generateSfzText (const SamplingSession& session,
                                         const LoopInfoByFilename& loopInfo = {});

    // SFZ for a single just-captured cell, used by the autosampler's
    // Test → Play audition. Shares the same `<global>` block (loop_mode default,
    // ampeg_release, velocity curve) with `generateSfzText` so the audition is
    // a faithful preview of what the full pack will play. Emits one `<group>`
    // (lovel=1 hivel=127 — only one cell to audition) and one `<region>` with
    // an absolute `sample=` path, no xfin/xfout opcodes (a single layer can't
    // crossfade with itself), and loop opcodes derived from
    // `SustainLoopFinder::analyze` on `wavFile` when `session.loopMode != None
    // && !session.oneShot`. When the file isn't readable, the loop block is
    // silently skipped — the audition still plays, just without a loop.
    //
    // `layerValue` is accepted for symmetry with the timbre-layer flow but is
    // currently unused at the SFZ level (the full pack's xfin/xfout opcodes
    // need at least two regions to do anything; a single-cell audition has
    // nothing to crossfade against).
    static juce::String buildAuditionSfzText (const SamplingSession& session,
                                              const juce::File& wavFile,
                                              int midiNote,
                                              int velocity,
                                              std::optional<int> layerValue);

    // Writes <instrument>.sfz inside session.outputFolder/<instrument>/.
    //   - LoopMode::None         : emits no loop opcodes (player plays one-shot).
    //   - LoopMode::Search       : SustainLoopFinder analyses each WAV inside
    //                              the operator-chosen [loopSearchStartPercent,
    //                              loopSearchEndPercent] window and embeds the
    //                              resulting loop_start/loop_end per region.
    //                              No loop_crossfade is emitted.
    //   - LoopMode::SearchXFade  : as above, plus loop_crossfade=session.loopCrossfadeSeconds.
    static Result exportToSfz (const SamplingSession& session);
};

} // namespace samplemachine
