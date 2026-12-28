#include "io/HostedPluginEngine.h"
#include "io/AudioRecorder.h"

namespace samplemachine
{

void HostedPluginEngine::setInputGainDb (float dB)
{
    inputGainLinear.store (AudioRecorder::dbToLinear (dB), std::memory_order_relaxed);
}

HostedPluginEngine::HostedPluginEngine (juce::AudioDeviceManager& dm)
    : deviceManager (dm)
{
    juce::addDefaultFormatsToManager (formatManager);
    writerBackgroundThread.startThread();
}

HostedPluginEngine::~HostedPluginEngine()
{
    deviceManager.removeAudioCallback (this);

    stopRecording();
    writerBackgroundThread.stopThread (2000);

    unloadPlugin();
}

bool HostedPluginEngine::loadPluginFromFile (const juce::File& pluginFile, juce::String& errorOut)
{
    juce::OwnedArray<juce::PluginDescription> descriptions;

    for (auto* fmt : formatManager.getFormats())
        fmt->findAllTypesForFile (descriptions, pluginFile.getFullPathName());

    if (descriptions.isEmpty())
    {
        errorOut = "No AU/VST3 plugin found at " + pluginFile.getFullPathName();
        return false;
    }

    const double sr        = sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0;
    const int    bs        = blockSize.load() > 0    ? blockSize.load() : 512;

    juce::String createErr;
    auto newPlugin = formatManager.createPluginInstance (
        *descriptions[0],
        sr,
        bs,
        createErr);

    if (newPlugin == nullptr)
    {
        errorOut = "Could not load plugin: " + createErr;
        return false;
    }

    if (! newPlugin->acceptsMidi())
    {
        errorOut = "Plugin doesn't accept MIDI input — Sfizioso Autosampler can't drive it.";
        return false;
    }

    newPlugin->enableAllBuses();
    newPlugin->setPlayHead (&playHead);
    newPlugin->prepareToPlay (sr, bs);

    {
        const juce::ScopedLock l (pluginLock);
        plugin = std::move (newPlugin);
        currentPluginName = descriptions[0]->name;
    }

    return true;
}

void HostedPluginEngine::unloadPlugin()
{
    const juce::ScopedLock l (pluginLock);
    if (plugin != nullptr)
    {
        plugin->releaseResources();
        plugin.reset();
    }
    currentPluginName.clear();
}

juce::String HostedPluginEngine::getCurrentPluginName() const
{
    const juce::ScopedLock l (pluginLock);
    return currentPluginName;
}

juce::AudioPluginInstance* HostedPluginEngine::getPluginInstance() const noexcept
{
    const juce::ScopedLock l (pluginLock);
    return plugin.get();
}

void HostedPluginEngine::pushNoteOn (int channel, int note, juce::uint8 velocity)
{
    const juce::ScopedLock l (midiLock);
    pendingMidi.addEvent (juce::MidiMessage::noteOn (channel, note, velocity), 0);
}

void HostedPluginEngine::pushNoteOff (int channel, int note, juce::uint8 velocity)
{
    const juce::ScopedLock l (midiLock);
    pendingMidi.addEvent (juce::MidiMessage::noteOff (channel, note, velocity), 0);
}

void HostedPluginEngine::pushController (int channel, int ccNumber, int value)
{
    const juce::ScopedLock l (midiLock);
    pendingMidi.addEvent (juce::MidiMessage::controllerEvent (
        channel,
        juce::jlimit (0, 127, ccNumber),
        juce::jlimit (0, 127, value)), 0);
}

void HostedPluginEngine::pushChannelAftertouch (int channel, int value)
{
    const juce::ScopedLock l (midiLock);
    pendingMidi.addEvent (juce::MidiMessage::channelPressureChange (
        channel,
        juce::jlimit (0, 127, value)), 0);
}

bool HostedPluginEngine::startRecording (const juce::File& outputFile,
                                            SamplingSession::OutputFormat format,
                                            int bitDepth)
{
    stopRecording();

    const double sr    = sampleRate.load();
    const int    chans = numOutputChannels.load();

    if (sr <= 0.0 || chans < 1)
        return false;

    outputFile.deleteFile();

    auto stream = outputFile.createOutputStream();
    if (stream == nullptr)
        return false;

    // Same polymorphic-format pattern as StandaloneAudioRecorder.
    // Both writers wrap a ThreadedWriter, so the heavier FLAC encode runs
    // off the audio thread.
    std::unique_ptr<juce::AudioFormat> fmt;
    if (format == SamplingSession::OutputFormat::Flac)
        fmt = std::make_unique<juce::FlacAudioFormat>();
    else
        fmt = std::make_unique<juce::WavAudioFormat>();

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

    stream.release();

    const juce::ScopedLock lock (writerLock);
    writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w, writerBackgroundThread, 32768);
    return true;
}

void HostedPluginEngine::stopRecording()
{
    const juce::ScopedLock l (writerLock);
    writer.reset();
}

bool HostedPluginEngine::isRecording() const
{
    const juce::ScopedLock l (writerLock);
    return writer != nullptr;
}

float HostedPluginEngine::getPeakLevel (int channel) const
{
    if (channel == 0) return peakLeft.load (std::memory_order_relaxed);
    if (channel == 1) return peakRight.load (std::memory_order_relaxed);
    return 0.0f;
}

int HostedPluginEngine::getNumChannels() const
{
    return numOutputChannels.load();
}

void HostedPluginEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const double sr    = device->getCurrentSampleRate();
    const int    bs    = device->getCurrentBufferSizeSamples();
    const int    outs  = juce::jmin (2, device->getActiveOutputChannels().countNumberOfSetBits());

    sampleRate.store (sr);
    blockSize.store (bs);
    numOutputChannels.store (outs);

    playHead.setSampleRate (sr);

    renderBuffer.setSize (juce::jmax (2, outs), bs, false, true, true);

    const juce::ScopedLock l (pluginLock);
    if (plugin != nullptr)
    {
        plugin->setPlayHead (&playHead);
        plugin->prepareToPlay (sr, bs);
    }
}

void HostedPluginEngine::audioDeviceStopped()
{
    sampleRate.store (0.0);
    numOutputChannels.store (0);
    peakLeft.store (0.0f);
    peakRight.store (0.0f);

    const juce::ScopedLock l (pluginLock);
    if (plugin != nullptr)
        plugin->releaseResources();
}

void HostedPluginEngine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                                           int numInputChannels,
                                                           float* const* outputChannelData,
                                                           int numOutputChannels,
                                                           int numSamples,
                                                           const juce::AudioIODeviceCallbackContext& context)
{
    juce::ignoreUnused (inputChannelData, numInputChannels, context);

    auto computePeak = [] (const float* d, int n) -> float
    {
        if (d == nullptr || n <= 0) return 0.0f;
        float p = 0.0f;
        for (int i = 0; i < n; ++i)
            p = juce::jmax (p, std::abs (d[i]));
        return p;
    };

    juce::MidiBuffer midiToProcess;
    {
        const juce::ScopedLock l (midiLock);
        midiToProcess.swapWith (pendingMidi);
    }

    // Pin the plugin's render buffer to exactly stereo + numSamples. JUCE
    // plugins use buffer.getNumSamples() to know how many samples to render,
    // so it MUST match numSamples exactly — otherwise the plugin advances
    // its internal clock further than the host consumes and we get
    // sample-level discontinuities (crackle) at every callback boundary.
    // Channel count is pinned at 2 because every synth we host is stereo;
    // we don't want the plugin's bus layout to vary with the device's output
    // channel count, and we don't want a real-time reallocation the first
    // callback on a >2-channel output device.
    constexpr int pluginChans = 2;
    if (renderBuffer.getNumChannels() != pluginChans || renderBuffer.getNumSamples() != numSamples)
        renderBuffer.setSize (pluginChans, numSamples, false, true, true);

    renderBuffer.clear();

    {
        const juce::ScopedLock l (pluginLock);
        if (plugin != nullptr)
            plugin->processBlock (renderBuffer, midiToProcess);
    }

    playHead.advance (numSamples);

    // Apply input gain trim in-place so monitoring + metering +
    // writing all see the post-gain signal. Multiply by 1.0 is a no-op fast
    // path that matters for the default trim setting.
    const float gain = inputGainLinear.load (std::memory_order_relaxed);
    if (gain != 1.0f)
    {
        for (int ch = 0; ch < renderBuffer.getNumChannels(); ++ch)
            juce::FloatVectorOperations::multiply (renderBuffer.getWritePointer (ch), gain, numSamples);
    }

    peakLeft.store  (renderBuffer.getNumChannels() >= 1
                       ? computePeak (renderBuffer.getReadPointer (0), numSamples) : 0.0f,
                     std::memory_order_relaxed);
    peakRight.store (renderBuffer.getNumChannels() >= 2
                       ? computePeak (renderBuffer.getReadPointer (1), numSamples) : 0.0f,
                     std::memory_order_relaxed);

    {
        const juce::ScopedLock l (writerLock);
        if (writer != nullptr && renderBuffer.getNumChannels() >= 1)
        {
            const float* channels[2] = {
                renderBuffer.getReadPointer (0),
                renderBuffer.getNumChannels() >= 2 ? renderBuffer.getReadPointer (1) : nullptr
            };
            writer->write (channels, numSamples);
        }
    }

    // Mirror plugin output to the device's outputs for monitoring.
    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] == nullptr)
            continue;

        const int srcCh = juce::jmin (ch, renderBuffer.getNumChannels() - 1);
        if (srcCh < 0)
        {
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);
            continue;
        }

        juce::FloatVectorOperations::copy (outputChannelData[ch],
                                           renderBuffer.getReadPointer (srcCh),
                                           numSamples);
    }
}

} // namespace samplemachine
