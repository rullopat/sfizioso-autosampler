#include "io/HostedPluginMidiSink.h"
#include "io/HostedPluginEngine.h"

namespace samplemachine
{

void HostedPluginMidiSink::sendNoteOn (int channel, int noteNumber, juce::uint8 velocity)
{
    engine.pushNoteOn (channel, noteNumber, velocity);
}

void HostedPluginMidiSink::sendNoteOff (int channel, int noteNumber, juce::uint8 velocity)
{
    engine.pushNoteOff (channel, noteNumber, velocity);
}

void HostedPluginMidiSink::sendController (int channel, int ccNumber, int value)
{
    engine.pushController (channel, ccNumber, value);
}

void HostedPluginMidiSink::sendChannelAftertouch (int channel, int value)
{
    engine.pushChannelAftertouch (channel, value);
}

} // namespace samplemachine
