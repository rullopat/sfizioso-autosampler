#include "io/StandaloneAudioRecorder.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace samplemachine
{

void StandaloneAudioRecorder::setInputGainDb (float dB)
{
    inputGainLinear.store (AudioRecorder::dbToLinear (dB), std::memory_order_relaxed);
}

StandaloneAudioRecorder::StandaloneAudioRecorder (juce::AudioDeviceManager& dm)
    : deviceManager (dm)
{
    backgroundThread.startThread();
}

StandaloneAudioRecorder::~StandaloneAudioRecorder()
{
    deviceManager.removeAudioCallback (this);
    stopRecording();
    backgroundThread.stopThread (2000);
}

bool StandaloneAudioRecorder::startRecording (const juce::File& outputFile,
                                                SamplingSession::OutputFormat format,
                                                int bitDepth)
{
    stopRecording();

    const double sr     = currentSampleRate.load();
    const int    chans  = activeNumChannels.load();

    if (sr <= 0.0 || chans < 1)
        return false;

    outputFile.deleteFile();

    auto stream = outputFile.createOutputStream();
    if (stream == nullptr)
        return false;

    // Choose the writer's codec by session format. Quality option 5
    // matches the bundler's FLAC level (size/CPU sweet spot) and is a no-op
    // for the WAV path. ThreadedWriter wraps either format the same way, so
    // RT safety on the audio callback is unchanged.
    std::unique_ptr<juce::AudioFormat> fmt;
    if (format == SamplingSession::OutputFormat::Flac)
        fmt = std::make_unique<juce::FlacAudioFormat>();
    else
        fmt = std::make_unique<juce::WavAudioFormat>();

    // Writer bit depth is operator-chosen. FLAC tops out at 24, so
    // round any 32-bit-float request down to 24 for the FLAC path.
    int effectiveBitDepth = (bitDepth == 16 || bitDepth == 24 || bitDepth == 32) ? bitDepth : 24;
    if (format == SamplingSession::OutputFormat::Flac && effectiveBitDepth == 32)
        effectiveBitDepth = 24;
    auto* w = fmt->createWriterFor (stream.get(),
                                     sr,
                                     static_cast<unsigned int> (chans),
                                     effectiveBitDepth,
                                     {},
                                     5);
    if (w == nullptr)
        return false;

    stream.release();  // writer now owns the stream

    const juce::ScopedLock lock (writerLock);
    writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w, backgroundThread, 32768);
    return true;
}

void StandaloneAudioRecorder::stopRecording()
{
    const juce::ScopedLock lock (writerLock);
    writer.reset();
}

bool StandaloneAudioRecorder::isRecording() const
{
    const juce::ScopedLock lock (writerLock);
    return writer != nullptr;
}

float StandaloneAudioRecorder::getPeakLevel (int channel) const
{
    if (channel == 0) return peakLeft.load (std::memory_order_relaxed);
    if (channel == 1) return peakRight.load (std::memory_order_relaxed);
    return 0.0f;
}

int StandaloneAudioRecorder::getNumChannels() const
{
    return activeNumChannels.load();
}

void StandaloneAudioRecorder::audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                                                int numInputChannels,
                                                                float* const* outputChannelData,
                                                                int numOutputChannels,
                                                                int numSamples,
                                                                const juce::AudioIODeviceCallbackContext& context)
{
    juce::ignoreUnused (context);

    // Apply input gain to a scratch copy of the incoming buffers.
    // Output monitoring, peak metering, and the WAV writer all see the
    // post-gain signal, so the operator hears (and records) exactly what
    // the trim slider is set to.
    const float gain = inputGainLinear.load (std::memory_order_relaxed);

    if (gainScratch.getNumChannels() < numInputChannels
        || gainScratch.getNumSamples() < numSamples)
    {
        gainScratch.setSize (juce::jmax (gainScratch.getNumChannels(), numInputChannels),
                             juce::jmax (gainScratch.getNumSamples(),  numSamples),
                             false, false, true);
    }
    if (static_cast<int> (gainScratchPtrs.size()) < numInputChannels)
        gainScratchPtrs.resize (static_cast<size_t> (numInputChannels));

    for (int ch = 0; ch < numInputChannels; ++ch)
    {
        if (inputChannelData[ch] == nullptr)
        {
            gainScratchPtrs[(size_t) ch] = nullptr;
            continue;
        }
        auto* dst = gainScratch.getWritePointer (ch);
        juce::FloatVectorOperations::copyWithMultiply (dst, inputChannelData[ch], gain, numSamples);
        gainScratchPtrs[(size_t) ch] = dst;
    }

    // Pass post-gain input through to outputs so the user hears what's being recorded.
    // Falls back to silence if there's no matching input channel.
    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] == nullptr)
            continue;

        if (ch < numInputChannels && gainScratchPtrs[(size_t) ch] != nullptr)
            juce::FloatVectorOperations::copy (outputChannelData[ch], gainScratchPtrs[(size_t) ch], numSamples);
        else
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);
    }

    auto computePeak = [] (const float* d, int n) -> float
    {
        if (d == nullptr || n <= 0) return 0.0f;
        float p = 0.0f;
        for (int i = 0; i < n; ++i)
            p = juce::jmax (p, std::abs (d[i]));
        return p;
    };

    peakLeft.store  (numInputChannels >= 1 ? computePeak (gainScratchPtrs[0], numSamples) : 0.0f,
                     std::memory_order_relaxed);
    peakRight.store (numInputChannels >= 2 ? computePeak (gainScratchPtrs[1], numSamples) : 0.0f,
                     std::memory_order_relaxed);

    {
        const juce::ScopedLock lock (writerLock);
        if (writer != nullptr && numInputChannels >= 1)
            writer->write (gainScratchPtrs.data(), numSamples);
    }
}

void StandaloneAudioRecorder::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    currentSampleRate.store (device->getCurrentSampleRate());
    const int activeIns = device->getActiveInputChannels().countNumberOfSetBits();
    activeNumChannels.store (juce::jmin (activeIns, 2));
}

void StandaloneAudioRecorder::audioDeviceStopped()
{
    currentSampleRate.store (0.0);
    activeNumChannels.store (0);
    peakLeft.store (0.0f);
    peakRight.store (0.0f);
}

} // namespace samplemachine
