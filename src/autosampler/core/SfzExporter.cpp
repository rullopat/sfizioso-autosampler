#include "core/SfzExporter.h"

#include "BundleWriter.h"
#include "core/LoopCrossfadeBaker.h"
#include "core/SampleFilename.h"
#include "io/SustainLoopFinder.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>

namespace samplemachine
{

namespace
{
    struct VelocityLayer
    {
        int velocity;
        int loVel;
        int hiVel;
    };

    struct NoteLayer
    {
        int pitchKeycenter;
        int loKey;
        int hiKey;
    };

    struct TimbreLayerRange
    {
        int value;     // the held mod value during capture
        int xfinLo;
        int xfinHi;
        int xfoutLo;
        int xfoutHi;
    };

    std::vector<VelocityLayer> buildVelocityLayers (std::vector<int> velocities)
    {
        std::sort (velocities.begin(), velocities.end());
        velocities.erase (std::unique (velocities.begin(), velocities.end()), velocities.end());

        std::vector<VelocityLayer> layers;
        layers.reserve (velocities.size());

        for (size_t i = 0; i < velocities.size(); ++i)
        {
            const int v     = velocities[i];
            const int loVel = (i == 0) ? 1 : velocities[i - 1] + 1;
            const int hiVel = (i + 1 == velocities.size()) ? 127 : v;
            layers.push_back ({ v, loVel, hiVel });
        }
        return layers;
    }

    std::vector<NoteLayer> buildNoteLayers (std::vector<int> notes)
    {
        std::sort (notes.begin(), notes.end());
        notes.erase (std::unique (notes.begin(), notes.end()), notes.end());

        std::vector<NoteLayer> layers;
        layers.reserve (notes.size());

        for (size_t i = 0; i < notes.size(); ++i)
        {
            const int n     = notes[i];
            const int loKey = (i == 0)               ? 0   : (notes[i - 1] + n + 1) / 2;
            const int hiKey = (i + 1 == notes.size()) ? 127 : (n + notes[i + 1]) / 2;
            layers.push_back ({ n, loKey, hiKey });
        }
        return layers;
    }

    // Defined further down; the timbre-layer builder warps its crossfade
    // boundaries through this same curve family.
    float velocityResponseAmplitude (SamplingSession::VelocityResponse curve, int velocity);

    // Build crossfade ranges across the 0..127 modulation domain. Each layer's
    // xfin/xfout windows overlap the neighbours by ~25% of the inter-layer
    // spacing, producing a smooth blend rather than abrupt switches.
    //
    // `response` reshapes WHERE those crossfade points land: Linear keeps the
    // even placement; Log/Exp push every boundary along the same monotonic curve
    // used for velocity response, so the blend is denser at one end of the
    // modulation range. The warp pins 0→0 and 127→127, so the first/last layers
    // still cover the extremes and the ordering (hence opcode validity) holds.
    std::vector<TimbreLayerRange> buildTimbreLayerRanges (
        std::vector<int> values,
        SamplingSession::VelocityResponse response = SamplingSession::VelocityResponse::Linear)
    {
        std::sort (values.begin(), values.end());
        values.erase (std::unique (values.begin(), values.end()), values.end());

        std::vector<TimbreLayerRange> ranges;
        ranges.reserve (values.size());

        if (values.empty())
            return ranges;

        for (std::size_t i = 0; i < values.size(); ++i)
        {
            const int v       = values[i];
            const int prev    = (i == 0)                    ? -1  : values[i - 1];
            const int next    = (i + 1 == values.size())    ? 128 : values[i + 1];
            const int prevGap = v - prev;
            const int nextGap = next - v;

            // 25% overlap into each neighbour's "territory" — gives a smooth
            // crossfade in the centre of the gap. Edges of the value range
            // (first/last layer) extend out to 0 / 127 so any input value
            // outside the captured range still hits a layer.
            const int overlapBefore = juce::jmax (0, prevGap / 4);
            const int overlapAfter  = juce::jmax (0, nextGap / 4);

            TimbreLayerRange r;
            r.value   = v;
            r.xfinLo  = (i == 0) ? 0 : juce::jmax (0, prev + prevGap / 2 - overlapBefore);
            r.xfinHi  = (i == 0) ? 0 : juce::jmin (127, prev + prevGap / 2 + overlapBefore);
            r.xfoutLo = (i + 1 == values.size()) ? 127 : juce::jmax (0, v + nextGap / 2 - overlapAfter);
            r.xfoutHi = (i + 1 == values.size()) ? 127 : juce::jmin (127, v + nextGap / 2 + overlapAfter);

            ranges.push_back (r);
        }

        // Reshape the crossfade boundaries with the response curve. Linear leaves
        // them untouched (identity warp), so non-layered / Linear output is
        // unchanged. r.value stays as captured — it picks the physical sample and
        // is never emitted as a position.
        if (response != SamplingSession::VelocityResponse::Linear)
        {
            auto warp = [response] (int x)
            {
                return juce::jlimit (0, 127,
                    static_cast<int> (std::lround (127.0f * velocityResponseAmplitude (response, x))));
            };
            for (auto& r : ranges)
            {
                r.xfinLo  = warp (r.xfinLo);
                r.xfinHi  = warp (r.xfinHi);
                r.xfoutLo = warp (r.xfoutLo);
                r.xfoutHi = warp (r.xfoutHi);
            }
        }
        return ranges;
    }

    // Maps a velocity 0..127 to amplitude 0..1 according to the chosen response
    // curve. Linear matches the SFZ default — the writer skips emitting any
    // amp_velcurve opcodes in that case so the file stays compact.
    //
    // Log1..Log3 progressively concentrate the
    // amplitude curve in the low-velocity range (more dynamic at the bottom);
    // Exp1..Exp3 progressively concentrate it in the high-velocity range.
    // The base parameter k controls the steepness:
    //   logK(v) = log(1 + k*v) / log(1 + k)   — concave-up, peaks at v=1
    //   expK(v) = ((1+k)^v - 1) / k           — concave-down, peaks at v=1
    // Increasing k → more aggressive curvature; the families are mathematical
    // inverses of each other at matching k.
    float velocityResponseAmplitude (SamplingSession::VelocityResponse curve, int velocity)
    {
        const float v = juce::jlimit (0.0f, 1.0f, static_cast<float> (velocity) / 127.0f);

        auto logCurve = [v] (float k)
        {
            return std::log (1.0f + k * v) / std::log (1.0f + k);
        };
        auto expCurve = [v] (float k)
        {
            return (std::pow (1.0f + k, v) - 1.0f) / k;
        };

        switch (curve)
        {
            case SamplingSession::VelocityResponse::Log1:  return logCurve (3.0f);
            case SamplingSession::VelocityResponse::Log2:  return logCurve (9.0f);
            case SamplingSession::VelocityResponse::Log3:  return logCurve (99.0f);
            case SamplingSession::VelocityResponse::Exp1:  return expCurve (3.0f);
            case SamplingSession::VelocityResponse::Exp2:  return expCurve (9.0f);
            case SamplingSession::VelocityResponse::Exp3:  return expCurve (99.0f);
            case SamplingSession::VelocityResponse::Linear:
            default:
                return v;
        }
    }

    // Emits a sparse amp_velcurve table at every 16-velocity step plus the
    // endpoints. sfizz interpolates linearly between adjacent entries, so 9
    // points are plenty for a smooth curve while keeping the SFZ readable.
    void writeVelocityCurve (juce::String& sfz, SamplingSession::VelocityResponse curve)
    {
        if (curve == SamplingSession::VelocityResponse::Linear)
            return;

        static constexpr int points[] = { 0, 16, 32, 48, 64, 80, 96, 112, 127 };
        for (int v : points)
        {
            const float amp = velocityResponseAmplitude (curve, v);
            sfz << "amp_velcurve_" << v << "=" << juce::String (amp, 4) << "\n";
        }
    }

    // Returns the SFZ opcode stem for the configured layer source.
    //   "cc74" / "cc1" / "polyaft" / etc. — the SFZ writer prefixes
    //   "xfin_lo_" + stem, "xfout_hi_" + stem, and so on.
    juce::String layerOpcodeStem (const SamplingSession& session)
    {
        switch (session.layerSource)
        {
            case SamplingSession::LayerSource::Cc:
                return "cc" + juce::String (session.layerCcNumber);
            case SamplingSession::LayerSource::ChannelAftertouch:
                return "polyaft";
            case SamplingSession::LayerSource::ModWheel:
                return "cc1";
            case SamplingSession::LayerSource::None:
            default:
                return {};
        }
    }

    // Amp-envelope (ampeg_*) opcodes for the `<global>` block.
    //
    // Default (SfzEnvelopeMode::ReleaseOnly + no overrides) is byte-identical to
    // the historical output: a fixed `ampeg_release=10.0` and nothing else. Two
    // failure modes that the fixed 10 s rules out:
    //   1) sfizz's default 0.001 s mutes the captured release tail at noteOff
    //      (a past bug).
    //   2) Tying release to session.releaseMs makes the linear fade multiply on
    //      top of the WAV's natural decay — the audible release decays ~twice as
    //      fast as the Test capture.
    // 10 s is transparent during any reasonable capture window and the WAV ends
    // naturally under loop_mode=no_loop, so the long envelope never extends
    // playback past WAV-end.
    //
    // An explicit envelopeOverrides.releaseMs replaces the fixed 10 s with the
    // operator's chosen release, floored at 0.05 s (so a
    // misconfigured 0 can't collapse back to sfizz's muting 0.001 s default).
    //
    // FullAdsr additionally emits ampeg_attack / ampeg_decay / ampeg_sustain.
    // CAVEAT: those MULTIPLY a second envelope on top of the WAV's already-baked
    // natural envelope — only correct when the source was sampled flat.
    // The mode defaults to ReleaseOnly precisely so
    // this never happens unasked.
    void writeAmpEnvelope (juce::String& sfz, const SamplingSession& session)
    {
        const auto& env = session.envelopeOverrides;

        if (session.sfzEnvelopeMode == SamplingSession::SfzEnvelopeMode::FullAdsr)
        {
            sfz << "ampeg_attack="  << juce::String (env.attackMs.value_or (0) / 1000.0, 4) << "\n";
            sfz << "ampeg_decay="   << juce::String (env.decayMs.value_or (0)  / 1000.0, 4) << "\n";
            sfz << "ampeg_sustain=" << env.sustainPercent.value_or (100)                    << "\n";
        }

        if (env.releaseMs.has_value())
            sfz << "ampeg_release=" << juce::String (juce::jmax (0.05, *env.releaseMs / 1000.0), 4) << "\n";
        else
            sfz << "ampeg_release=10.0\n";
    }

    // Single source of truth for the `<global>` block. Both the full
    // pack (generateSfzText) and the Test/Play audition (buildAuditionSfzText)
    // call this so they're guaranteed to share the amp envelope and the
    // velocity curve — otherwise an audition can hide a global-block bug.
    void writeGlobalBlock (juce::String& sfz, const SamplingSession& session)
    {
        sfz << "<global>\n";
        sfz << "loop_mode=no_loop\n";

        writeAmpEnvelope (sfz, session);

        writeVelocityCurve (sfz, session.velocityResponse);
        sfz << "\n";
    }

    // Shared loop analysis for one WAV. Mirrors the per-cell logic
    // inside exportToSfz so the audition's loop bounds match what the full
    // pack will write. Returns an empty (hasLoop=false) result if loop
    // analysis is disabled, the file is missing, or the reader fails.
    LoopPoints analyzeLoopForCell (const SamplingSession& session, const juce::File& wavFile)
    {
        LoopPoints empty;
        if (session.loopMode == SamplingSession::LoopMode::None
            || session.oneShot
            || ! wavFile.existsAsFile())
            return empty;

        // Manual loop override — the operator placed the loop. Keep
        // loop_start exactly where they put it and snap loop_end within a few ms to
        // the nearest phase-aligned point so a hand-drawn loop is seamless (the
        // crossfade can't fix a phase-misaligned wrap, only the loop length can).
        if (session.manualLoopStartFrac.has_value() && session.manualLoopEndFrac.has_value())
        {
            const auto lp = SustainLoopFinder::refineManualLoop (
                wavFile, *session.manualLoopStartFrac, *session.manualLoopEndFrac);
            if (lp.hasLoop)
                return lp;
            // degenerate range / unreadable → fall through to the analyzer
        }

        // Map the percentages onto the detected musical body (onset →
        // last audible sample) rather than the raw file, so leading silence /
        // pre-roll doesn't skew where the analyzer looks. Same mapping the editor
        // preview uses, so what's auditioned matches what's written.
        const double startPct = juce::jlimit (0, 100, session.loopSearchStartPercent) / 100.0;
        const double endPct   = juce::jlimit (0, 100, session.loopSearchEndPercent)   / 100.0;
        // Note-off bounds the search so the loop stays in the held sustain and
        // never slides into the release tail (where the level has dropped).
        const double noteOffSec = session.sustainMs / 1000.0;
        return SustainLoopFinder::analyzeWindow (wavFile, startPct, endPct, noteOffSec);
    }

    // Bake a linear loop crossfade into 'dst', read from 'src'
    // (src == dst is in-place). The exported pack / audition then loops seamlessly
    // with no runtime loop_crossfade. Preserves channel count + sample rate; the
    // output codec follows dst's extension (WAV / FLAC). Returns true on success.
    bool bakeLoopFile (const juce::File& src, const juce::File& dst,
                       juce::int64 loopStart, juce::int64 loopEnd, double xfadeSeconds)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (src));
        if (reader == nullptr || reader->lengthInSamples <= 0)
            return false;

        const int         numCh = juce::jmax (1, static_cast<int> (reader->numChannels));
        const juce::int64 len   = reader->lengthInSamples;
        const double      sr    = reader->sampleRate > 0.0 ? reader->sampleRate : 48000.0;
        int               bits  = static_cast<int> (reader->bitsPerSample);
        if (bits != 16 && bits != 24 && bits != 32) bits = 24;

        juce::AudioBuffer<float> buf (numCh, static_cast<int> (len));
        if (! reader->read (&buf, 0, static_cast<int> (len), 0, true, true))
            return false;
        reader.reset();   // close src before we overwrite it (in-place case)

        const int xfadeSamples = static_cast<int> (juce::jmax (0.0, xfadeSeconds) * sr);
        for (int ch = 0; ch < numCh; ++ch)
            LoopCrossfadeBaker::bake (buf.getWritePointer (ch), len, loopStart, loopEnd, xfadeSamples);

        std::unique_ptr<juce::AudioFormat> fmt;
        const bool flac = dst.getFileExtension().equalsIgnoreCase (".flac");
        if (flac)
        {
            fmt = std::make_unique<juce::FlacAudioFormat>();
            if (bits == 32) bits = 24;   // FLAC tops out at 24-bit
        }
        else
        {
            fmt = std::make_unique<juce::WavAudioFormat>();
        }

        dst.deleteFile();
        auto os = dst.createOutputStream();
        if (os == nullptr)
            return false;
        std::unique_ptr<juce::AudioFormatWriter> writer (
            fmt->createWriterFor (os.get(), sr, static_cast<unsigned int> (numCh), bits, {}, 0));
        if (writer == nullptr)
            return false;
        os.release();   // writer owns the stream now
        writer->writeFromAudioSampleBuffer (buf, 0, static_cast<int> (len));
        return true;
    }

    std::vector<juce::String> collectSampleRefs (const juce::String& sfzText)
    {
        std::vector<juce::String> refs;
        std::istringstream in (sfzText.toStdString());
        std::string line;
        while (std::getline (in, line))
        {
            const auto pos = line.find ("sample=");
            if (pos == std::string::npos)
                continue;

            const auto valueStart = pos + 7;
            auto valueEnd = line.find_first_of (" \t\r\n", valueStart);
            if (valueEnd == std::string::npos)
                valueEnd = line.size();

            auto value = line.substr (valueStart, valueEnd - valueStart);
            while (! value.empty() && (value.back() == '\r' || value.back() == '\n'))
                value.pop_back();

            if (! value.empty() && value.front() != '*')
                refs.push_back (juce::String::fromUTF8 (value.c_str()));
        }
        return refs;
    }

    juce::var makePortableMetadata (const SamplingSession& session, const juce::File& sfzFile)
    {
        juce::DynamicObject::Ptr preset = new juce::DynamicObject();
        preset->setProperty ("id", "default");
        preset->setProperty ("name", session.instrumentName);
        preset->setProperty ("category", juce::String());
        preset->setProperty ("author", "Sfizioso Autosampler");
        preset->setProperty ("sfz", sfzFile.getFileName());

        juce::Array<juce::var> presets;
        presets.add (juce::var (preset.get()));

        juce::DynamicObject::Ptr root = new juce::DynamicObject();
        root->setProperty ("presets", juce::var (presets));
        root->setProperty ("instrumentName", session.instrumentName);
        root->setProperty ("patchName", session.patchName);
        root->setProperty ("sampleFormat", session.outputFormat == SamplingSession::OutputFormat::Flac ? "flac" : "wav");
        root->setProperty ("bundleFormat", "sfzbundle");
        root->setProperty ("createdAt", juce::Time::getCurrentTime().toISO8601 (true));
        root->setProperty ("generator", "Sfizioso Autosampler");
        return juce::var (root.get());
    }

    bool writePortableBundle (const SamplingSession& session,
                              const juce::File& folder,
                              const juce::File& sfzFile,
                              juce::File& bundleFile,
                              juce::String& error)
    {
        const auto sfzText = sfzFile.loadFileAsString();
        if (sfzText.isEmpty())
        {
            error = "Cannot read exported SFZ file: " + sfzFile.getFullPathName();
            return false;
        }

        BundleWriter writer;
        writer.addMetadata ("presets.json", makePortableMetadata (session, sfzFile));
        writer.addSfz (sfzFile.getFileName(), sfzText);

        juce::StringArray seen;
        for (const auto& ref : collectSampleRefs (sfzText))
        {
            if (seen.contains (ref))
                continue;
            seen.add (ref);

            if (! writer.addSample (ref, folder.getChildFile (ref), error))
                return false;
        }

        bundleFile = folder.getSiblingFile (session.instrumentName + ".sfzbundle");
        return writer.writeToFile (bundleFile, error);
    }
}

juce::String SfzExporter::generateSfzText (const SamplingSession& session,
                                            const LoopInfoByFilename& loopInfo)
{
    juce::String sfz;

    sfz << "// Sfizioso Autosampler - " << session.instrumentName << "\n";
    sfz << "// Generated by Sfizioso Autosampler\n\n";

    writeGlobalBlock (sfz, session);

    const auto velocityLayers = buildVelocityLayers (session.velocities);
    const auto noteLayers     = buildNoteLayers (session.notes.notes());
    const int  rrCount        = juce::jmax (1, session.roundRobins);

    const bool layered = session.layerSource != SamplingSession::LayerSource::None
                          && ! session.layerValues.empty();
    const auto timbreRanges = layered ? buildTimbreLayerRanges (session.layerValues, session.timbreResponse)
                                       : std::vector<TimbreLayerRange>{};
    const juce::String stem = layered ? layerOpcodeStem (session) : juce::String();

    for (const auto& vl : velocityLayers)
    {
        sfz << "<group>\n";
        sfz << "lovel=" << vl.loVel << "\n";
        sfz << "hivel=" << vl.hiVel << "\n\n";

        for (const auto& nl : noteLayers)
        {
            for (int rr = 1; rr <= rrCount; ++rr)
            {
                // Without layering: emit one region per cell. With layering:
                // emit N regions sharing the same key/velocity range, each
                // pointing at its own layer-tagged WAV with crossfade ranges.
                const int numRegions = layered ? static_cast<int> (timbreRanges.size()) : 1;
                for (int li = 0; li < numRegions; ++li)
                {
                    const std::optional<int> layerValueOpt = layered
                        ? std::optional<int> (timbreRanges[(std::size_t) li].value)
                        : std::nullopt;

                    const auto fileName = makeSampleFilename (
                        session.instrumentName, nl.pitchKeycenter, vl.velocity, rr,
                        layerValueOpt, session.outputFormat);

                    sfz << "<region>\n";
                    sfz << "sample="          << fileName << "\n";
                    sfz << "pitch_keycenter=" << nl.pitchKeycenter << "\n";
                    sfz << "lokey="           << nl.loKey << "\n";
                    sfz << "hikey="           << nl.hiKey << "\n";

                    if (rrCount > 1)
                    {
                        const double lo01 = (double) (rr - 1) / rrCount;
                        const double hi01 = (double) rr       / rrCount;
                        sfz << "lorand=" << juce::String (lo01, 4) << "\n";
                        sfz << "hirand=" << juce::String (hi01, 4) << "\n";
                    }

                    if (layered)
                    {
                        const auto& tr = timbreRanges[(std::size_t) li];
                        sfz << "xfin_lo_"  << stem << "=" << tr.xfinLo  << "\n";
                        sfz << "xfin_hi_"  << stem << "=" << tr.xfinHi  << "\n";
                        sfz << "xfout_lo_" << stem << "=" << tr.xfoutLo << "\n";
                        sfz << "xfout_hi_" << stem << "=" << tr.xfoutHi << "\n";
                    }

                    if (session.oneShot)
                    {
                        // one_shot per region (overrides the global no_loop)
                        // makes sfizz play the WAV to its end and ignore Note Off; the
                        // exporter skips loop_start/loop_end/loop_crossfade entirely so
                        // any auto-detected loop info is ignored when oneShot is on.
                        sfz << "loop_mode=one_shot\n";
                    }
                    else
                    {
                        const auto it = loopInfo.find (fileName);
                        if (it != loopInfo.end() && it->second.hasLoop)
                        {
                            sfz << "loop_mode=loop_continuous\n";
                            sfz << "loop_start=" << it->second.loopStart << "\n";
                            sfz << "loop_end="   << it->second.loopEnd   << "\n";
                            // No runtime `loop_crossfade`. SearchXFade now
                            // BAKES a linear crossfade into the WAV at export (above),
                            // so the seam is already smooth on disk — that beats the
                            // runtime opcode (bump at short lengths, phase-cancellation
                            // at long ones) and plays identically in sfizz + Sforzando.
                        }
                    }

                    sfz << "\n";
                }
            }
        }
    }

    return sfz;
}

SfzExporter::Result SfzExporter::exportToSfz (const SamplingSession& session)
{
    Result result;

    if (! session.isValid())
    {
        result.errorMessage = "Invalid sampling session.";
        return result;
    }

    const auto folder = session.outputFolder.getChildFile (session.instrumentName);
    const auto created = folder.createDirectory();
    if (! created.wasOk())
    {
        result.errorMessage = "Cannot create output folder: " + folder.getFullPathName();
        return result;
    }

    LoopInfoByFilename loopInfo;
    // One-shot suppresses any loop analysis — the writer emits loop_mode=one_shot
    // per region and ignores `loopInfo` entirely, so analyzing each WAV would be
    // wasted work.
    if (session.loopMode != SamplingSession::LoopMode::None && ! session.oneShot)
    {
        const auto velocityLayers = buildVelocityLayers (session.velocities);
        const auto noteLayers     = buildNoteLayers (session.notes.notes());
        const int  rrCount        = juce::jmax (1, session.roundRobins);

        const bool layered = session.layerSource != SamplingSession::LayerSource::None
                              && ! session.layerValues.empty();

        // Loop analysis runs on the FIRST layer's WAV per cell (typically the
        // brightest, lowest mod value). The detected loop points then apply
        // to every other layer's WAV at SFZ-write time below — different
        // per-layer loops would create pitch glitches at crossfade boundaries.
        std::vector<int> firstLayerValue;
        if (layered)
        {
            auto sorted = session.layerValues;
            std::sort (sorted.begin(), sorted.end());
            firstLayerValue.push_back (sorted.front());
        }

        for (const auto& vl : velocityLayers)
            for (const auto& nl : noteLayers)
                for (int rr = 1; rr <= rrCount; ++rr)
                {
                    const std::optional<int> firstLayerOpt = layered
                        ? std::optional<int> (firstLayerValue.front())
                        : std::nullopt;

                    const auto firstFile = makeSampleFilename (
                        session.instrumentName, nl.pitchKeycenter, vl.velocity, rr,
                        firstLayerOpt, session.outputFormat);
                    const auto wavFile = folder.getChildFile (firstFile);
                    if (! wavFile.existsAsFile())
                        continue;

                    // Shared with the audition path so search-window
                    // semantics, envelope-override gating, and reader-failure
                    // fallbacks stay in one place.
                    const auto loop = analyzeLoopForCell (session, wavFile);
                    if (! loop.hasLoop)
                        continue;

                    // SearchXFade bakes the crossfade straight into each
                    // WAV (in place) so the pack loops seamlessly with no runtime
                    // loop_crossfade. Other loop modes keep a hard loop.
                    const bool bake = (session.loopMode == SamplingSession::LoopMode::SearchXFade);

                    // Apply the same loop info to every layer's WAV name for this cell.
                    if (layered)
                    {
                        for (int v : session.layerValues)
                        {
                            const auto file = makeSampleFilename (
                                session.instrumentName, nl.pitchKeycenter, vl.velocity, rr,
                                std::optional<int> (v), session.outputFormat);
                            loopInfo[file] = loop;
                            if (bake)
                            {
                                const auto wav = folder.getChildFile (file);
                                if (wav.existsAsFile())
                                    bakeLoopFile (wav, wav, loop.loopStart, loop.loopEnd,
                                                  session.loopCrossfadeSeconds);
                            }
                        }
                    }
                    else
                    {
                        loopInfo[firstFile] = loop;
                        if (bake)
                            bakeLoopFile (wavFile, wavFile, loop.loopStart, loop.loopEnd,
                                          session.loopCrossfadeSeconds);
                    }
                }
    }

    const auto sfzFile = folder.getChildFile (session.instrumentName + ".sfz");
    const auto text    = generateSfzText (session, loopInfo);

    if (! sfzFile.replaceWithText (text))
    {
        result.errorMessage = "Cannot write SFZ file: " + sfzFile.getFullPathName();
        return result;
    }

    result.sfzFile = sfzFile;

    if (session.bundleFormat == SamplingSession::BundleFormat::SfzBundle)
    {
        juce::String bundleError;
        if (! writePortableBundle (session, folder, sfzFile, result.bundleFile, bundleError))
        {
            result.errorMessage = bundleError;
            return result;
        }
    }

    result.success = true;
    return result;
}

juce::String SfzExporter::buildAuditionSfzText (const SamplingSession& session,
                                                 const juce::File& wavFile,
                                                 int midiNote,
                                                 int /*velocity*/,
                                                 std::optional<int> /*layerValue*/)
{
    juce::String sfz;

    sfz << "// Sfizioso Autosampler - " << session.instrumentName << " (audition)\n";
    sfz << "// Generated by Sfizioso Autosampler\n\n";

    // Same `<global>` block as the full pack — that's the whole
    // point of the audition. ampeg_release, velocity curve, default loop_mode
    // all flow through identically so the audition exposes any global-block
    // bug the way the DAW would.
    writeGlobalBlock (sfz, session);

    // Single cell: one group spanning the full velocity range. Layered
    // crossfades require at least two regions to do anything, so the
    // audition deliberately drops xfin/xfout opcodes — a single layer can't
    // crossfade with itself.
    sfz << "<group>\n";
    sfz << "lovel=1\n";
    sfz << "hivel=127\n\n";

    // Resolve the loop up front so we can bake the crossfade into a
    // sibling WAV and point the audition at it — the audition then sounds exactly
    // like the exported pack (seamless, no runtime loop_crossfade).
    const auto loop = session.oneShot ? LoopPoints{} : analyzeLoopForCell (session, wavFile);
    const bool bakeXfade = loop.hasLoop
                        && ! session.oneShot
                        && session.loopMode == SamplingSession::LoopMode::SearchXFade;

    juce::File sampleFile = wavFile;
    if (bakeXfade)
    {
        const auto baked = wavFile.getSiblingFile (
            wavFile.getFileNameWithoutExtension() + "_loop.wav");
        if (bakeLoopFile (wavFile, baked, loop.loopStart, loop.loopEnd, session.loopCrossfadeSeconds))
            sampleFile = baked;
    }

    sfz << "<region>\n";
    sfz << "sample="          << sampleFile.getFullPathName() << "\n";
    sfz << "pitch_keycenter=" << midiNote << "\n";
    sfz << "lokey=0\n";
    sfz << "hikey=127\n";

    if (session.oneShot)
    {
        sfz << "loop_mode=one_shot\n";
    }
    else if (loop.hasLoop)
    {
        sfz << "loop_mode=loop_continuous\n";
        sfz << "loop_start=" << loop.loopStart << "\n";
        sfz << "loop_end="   << loop.loopEnd   << "\n";
        // No loop_crossfade — SearchXFade baked it into sampleFile above; other
        // loop modes use a hard loop, same as the pack.
    }

    sfz << "\n";
    return sfz;
}

} // namespace samplemachine
