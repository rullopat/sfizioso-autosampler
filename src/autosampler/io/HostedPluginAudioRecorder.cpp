#include "io/HostedPluginAudioRecorder.h"
#include "io/HostedPluginEngine.h"

namespace samplemachine
{

bool HostedPluginAudioRecorder::startRecording (const juce::File& outputFile,
                                                  SamplingSession::OutputFormat format,
                                                  int bitDepth)
{
    return engine.startRecording (outputFile, format, bitDepth);
}

void HostedPluginAudioRecorder::stopRecording()
{
    engine.stopRecording();
}

bool HostedPluginAudioRecorder::isRecording() const
{
    return engine.isRecording();
}

float HostedPluginAudioRecorder::getPeakLevel (int channel) const
{
    return engine.getPeakLevel (channel);
}

int HostedPluginAudioRecorder::getNumChannels() const
{
    return engine.getNumChannels();
}

void HostedPluginAudioRecorder::setInputGainDb (float dB)
{
    engine.setInputGainDb (dB);
}

} // namespace samplemachine
