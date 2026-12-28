#pragma once

#include "io/MidiSink.h"
#include <juce_audio_devices/juce_audio_devices.h>

#include <memory>

namespace samplemachine
{

class StandaloneMidiSink : public MidiSink
{
public:
    StandaloneMidiSink();
    ~StandaloneMidiSink() override;

    juce::Array<juce::MidiDeviceInfo> getAvailableDevices() const;

    bool openDevice (const juce::String& identifier);
    void closeDevice();

    [[nodiscard]] bool isOpen() const noexcept                      { return output != nullptr; }
    [[nodiscard]] juce::String getCurrentDeviceIdentifier() const   { return currentIdentifier; }
    [[nodiscard]] juce::String getCurrentDeviceName() const         { return currentName; }

    void sendNoteOn       (int channel, int noteNumber, juce::uint8 velocity) override;
    void sendNoteOff      (int channel, int noteNumber, juce::uint8 velocity = 0) override;
    void sendController   (int channel, int ccNumber, int value) override;
    void sendChannelAftertouch (int channel, int value) override;

private:
    std::unique_ptr<juce::MidiOutput> output;
    juce::String currentIdentifier;
    juce::String currentName;
};

} // namespace samplemachine
