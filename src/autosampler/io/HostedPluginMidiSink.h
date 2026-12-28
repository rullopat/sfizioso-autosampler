#pragma once

#include "io/MidiSink.h"

namespace samplemachine
{

class HostedPluginEngine;

class HostedPluginMidiSink : public MidiSink
{
public:
    explicit HostedPluginMidiSink (HostedPluginEngine& e) : engine (e) {}

    void sendNoteOn       (int channel, int noteNumber, juce::uint8 velocity) override;
    void sendNoteOff      (int channel, int noteNumber, juce::uint8 velocity = 0) override;
    void sendController   (int channel, int ccNumber, int value) override;
    void sendChannelAftertouch (int channel, int value) override;

private:
    HostedPluginEngine& engine;
};

} // namespace samplemachine
