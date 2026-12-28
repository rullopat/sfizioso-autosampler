#include "io/StandaloneMidiSink.h"

namespace samplemachine
{

StandaloneMidiSink::StandaloneMidiSink() = default;
StandaloneMidiSink::~StandaloneMidiSink() = default;

juce::Array<juce::MidiDeviceInfo> StandaloneMidiSink::getAvailableDevices() const
{
    return juce::MidiOutput::getAvailableDevices();
}

bool StandaloneMidiSink::openDevice (const juce::String& identifier)
{
    closeDevice();

    output = juce::MidiOutput::openDevice (identifier);
    if (output == nullptr)
        return false;

    currentIdentifier = identifier;
    for (const auto& info : getAvailableDevices())
        if (info.identifier == identifier)
            currentName = info.name;

    return true;
}

void StandaloneMidiSink::closeDevice()
{
    output.reset();
    currentIdentifier.clear();
    currentName.clear();
}

void StandaloneMidiSink::sendNoteOn (int channel, int noteNumber, juce::uint8 velocity)
{
    if (output == nullptr)
        return;
    output->sendMessageNow (juce::MidiMessage::noteOn (channel, noteNumber, velocity));
}

void StandaloneMidiSink::sendNoteOff (int channel, int noteNumber, juce::uint8 velocity)
{
    if (output == nullptr)
        return;
    output->sendMessageNow (juce::MidiMessage::noteOff (channel, noteNumber, velocity));
}

void StandaloneMidiSink::sendController (int channel, int ccNumber, int value)
{
    if (output == nullptr)
        return;
    output->sendMessageNow (juce::MidiMessage::controllerEvent (
        channel,
        juce::jlimit (0, 127, ccNumber),
        juce::jlimit (0, 127, value)));
}

void StandaloneMidiSink::sendChannelAftertouch (int channel, int value)
{
    if (output == nullptr)
        return;
    output->sendMessageNow (juce::MidiMessage::channelPressureChange (
        channel,
        juce::jlimit (0, 127, value)));
}

} // namespace samplemachine
