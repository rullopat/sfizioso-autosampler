#pragma once

#include "core/SamplingSession.h"

#include <juce_core/juce_core.h>

#include <optional>

namespace samplemachine
{

juce::String midiNoteName (int midiNote, int octaveOfMiddleC = 3);

// When `layerValue` is set, the file gets a "_t<value>" suffix
// (e.g. Messenger_C4_v100_rr1_t32.wav). The autosampler captures one such
// file per timbre layer; the SFZ writer emits crossfade opcodes between
// them so the player can blend layers under live modulation.
//
// `format` chooses the extension (.wav default, .flac when set).
// The bytes-on-disk are emitted by StandaloneAudioRecorder /
// HostedPluginEngine; this helper only owns the filename — keeping the
// extension here keeps SFZ `sample=` references in lock-step.
juce::String makeSampleFilename (const juce::String& instrumentName,
                                 int midiNote,
                                 int velocity,
                                 int rrOneBased,
                                 std::optional<int> layerValue = std::nullopt,
                                 SamplingSession::OutputFormat format
                                     = SamplingSession::OutputFormat::Wav);

} // namespace samplemachine
