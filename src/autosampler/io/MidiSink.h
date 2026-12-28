#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace samplemachine
{

class MidiSink
{
public:
    virtual ~MidiSink() = default;

    virtual void sendNoteOn  (int channel, int noteNumber, juce::uint8 velocity) = 0;
    virtual void sendNoteOff (int channel, int noteNumber, juce::uint8 velocity = 0) = 0;

    // Send a CC (Continuous Controller) value on the given MIDI channel.
    // value is clamped to 0..127 by the caller. Used by timbre-layer
    // captures to hold a CC value (or mod wheel) for the duration of a layer.
    virtual void sendController (int channel, int ccNumber, int value) = 0;

    // Send a Channel Aftertouch (channel pressure) message on the given MIDI
    // channel. value is clamped to 0..127. Timbre layering uses this to hold the
    // pressure value during timbre-layered captures (e.g. Moog Messenger
    // filter sweeps recorded at multiple aftertouch values).
    virtual void sendChannelAftertouch (int channel, int value) = 0;
};

} // namespace samplemachine
