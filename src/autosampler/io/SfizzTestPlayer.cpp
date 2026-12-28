#include "io/SfizzTestPlayer.h"

#include "core/SfzExporter.h"

#include <sfizioso.hpp>

namespace samplemachine
{

SfizzTestPlayer::SfizzTestPlayer()
    : synth (std::make_unique<sfizioso::Sfizz>())
{
}

SfizzTestPlayer::~SfizzTestPlayer() = default;

bool SfizzTestPlayer::prepare (const SamplingSession& session,
                                const juce::File& wavFile,
                                int noteNumber,
                                std::optional<int> layerValue)
{
    if (synth == nullptr || ! wavFile.existsAsFile())
        return false;

    // Test → Play now uses the same SFZ generation surface as the
    // full pack. The audition SFZ shares the `<global>` block (ampeg_release,
    // velocity curve, default loop_mode) with what the DAW will load, so any
    // bug in that block is audible during the audition rather than only in
    // the DAW.
    const auto sfzText = SfzExporter::buildAuditionSfzText (
        session, wavFile, noteNumber, /*velocity*/ 100, layerValue);

    const auto virtualParent = wavFile.getParentDirectory().getFullPathName().toStdString();
    if (! synth->loadSfzString (virtualParent, sfzText.toStdString()))
        return false;

    // sfizz's globalVolume defaults to -7.35 dB (headroom against summing
    // clipping). The player processor overrides this via its Gain parameter;
    // for the test player we want unity so playback matches the recorded WAV
    // level — otherwise the audition is ~7 dB quieter than the captured audio.
    synth->setVolume (0.0f);

    return synth->getNumPreloadedSamples() > 0;
}

void SfizzTestPlayer::start (int noteNumber, int velocity, int sustainMs, int releaseMs)
{
    auditionComplete.store (false);
    noteOnDispatched.store (false);
    pendingVelocity.store  (juce::jlimit (1, 127, velocity));
    pendingSustainMs.store (juce::jmax (0, sustainMs));
    pendingReleaseMs.store (juce::jmax (0, releaseMs));
    pendingNoteOn.store    (juce::jlimit (0, 127, noteNumber));
}

void SfizzTestPlayer::release (int noteNumber)
{
    pendingNoteOff.store (juce::jlimit (0, 127, noteNumber));
}

void SfizzTestPlayer::allNotesOff()
{
    pendingAllOff.store (true);
}

bool SfizzTestPlayer::hasActiveVoices() const noexcept
{
    return activeVoiceCount.load() > 0;
}

bool SfizzTestPlayer::isPlaybackComplete() const noexcept
{
    // Order matters: the audio thread sets noteOnDispatched AFTER updating
    // activeVoiceCount, so if we read noteOnDispatched=true here we're
    // guaranteed to have observed the post-noteOn voice count.
    //
    // Also gate on auditionComplete so we never report complete
    // before sustainMs + releaseMs have elapsed — handles the edge case of a
    // captured WAV shorter than sustainMs (voice count would otherwise hit
    // zero early and cut the audition short).
    return noteOnDispatched.load()
        && auditionComplete.load()
        && activeVoiceCount.load() == 0;
}

void SfizzTestPlayer::audioDeviceIOCallbackWithContext (const float* const*,
                                                         int,
                                                         float* const* outputChannelData,
                                                         int numOutputChannels,
                                                         int numSamples,
                                                         const juce::AudioIODeviceCallbackContext&)
{
    if (synth == nullptr || numSamples <= 0 || numOutputChannels <= 0 || outputChannelData == nullptr)
        return;

    if (pendingAllOff.exchange (false))
    {
        synth->allSoundOff();
        scheduler.stop();
        activeNoteNumber = -1;
        auditionComplete.store (true);
    }

    const int noteOn = pendingNoteOn.exchange (-1);
    if (noteOn >= 0)
    {
        synth->noteOn (0, noteOn, pendingVelocity.load());
        activeNoteNumber = noteOn;

        const int sus = pendingSustainMs.exchange (-1);
        const int rel = pendingReleaseMs.exchange (-1);
        scheduler.start (sus >= 0 ? sus : 0, rel >= 0 ? rel : 0);
    }

    // Tick the scheduler by the block duration. Block-quantised is fine for
    // a 10 s sustain on a 256-sample block @ 48 kHz (~5 ms granularity).
    if (numSamples > 0 && currentSampleRate > 0.0)
    {
        const int deltaMs = static_cast<int> (
            (static_cast<double> (numSamples) * 1000.0) / currentSampleRate);
        const auto action = scheduler.advance (deltaMs);
        if (action == AuditionScheduler::Action::EmitNoteOff && activeNoteNumber >= 0)
        {
            synth->noteOff (0, activeNoteNumber, 0);
        }
        else if (action == AuditionScheduler::Action::Complete)
        {
            auditionComplete.store (true);
        }
    }

    // Manual release() (Stop button still maps to allSoundOff(); release()
    // remains for any future caller that wants explicit noteOff control).
    const int noteOff = pendingNoteOff.exchange (-1);
    if (noteOff >= 0)
        synth->noteOff (0, noteOff, 0);

    // sfizz expects a stereo pair of pointers. If the device is mono, render
    // into a scratch stereo buffer and downmix.
    if (numOutputChannels >= 2 && outputChannelData[0] != nullptr && outputChannelData[1] != nullptr)
    {
        float* outs[2] = { outputChannelData[0], outputChannelData[1] };
        synth->renderBlock (outs, static_cast<size_t> (numSamples), 1);
    }
    else if (outputChannelData[0] != nullptr)
    {
        juce::HeapBlock<float> scratch;
        scratch.allocate (static_cast<size_t> (numSamples) * 2, true);
        float* outs[2] = { scratch.getData(), scratch.getData() + numSamples };
        synth->renderBlock (outs, static_cast<size_t> (numSamples), 1);
        for (int i = 0; i < numSamples; ++i)
            outputChannelData[0][i] = 0.5f * (outs[0][i] + outs[1][i]);
    }

    activeVoiceCount.store (synth->getNumActiveVoices());

    // Mark the queued noteOn as dispatched AFTER activeVoiceCount is updated, so
    // isPlaybackComplete() never observes "dispatched=true && voices=0" until
    // the audio cb has actually run with the noteOn (closes the start-poll race).
    if (noteOn >= 0)
        noteOnDispatched.store (true);
}

void SfizzTestPlayer::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    if (synth == nullptr || device == nullptr)
        return;

    currentSampleRate = device->getCurrentSampleRate();
    synth->setSampleRate     (static_cast<float> (currentSampleRate));
    synth->setSamplesPerBlock (device->getCurrentBufferSizeSamples());
}

void SfizzTestPlayer::audioDeviceStopped()
{
    pendingNoteOn.store    (-1);
    pendingNoteOff.store   (-1);
    pendingAllOff.store    (false);
    pendingSustainMs.store (-1);
    pendingReleaseMs.store (-1);
    activeVoiceCount.store (0);
    noteOnDispatched.store (true);
    auditionComplete.store (true);
    scheduler.stop();
    activeNoteNumber = -1;
}

} // namespace samplemachine
