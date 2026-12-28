#include <PlayerEngine.h>
#include <sfizioso.hpp>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <map>

using namespace samplemachine;

namespace
{

class MemorySampleReader final : public sfizioso::SampleReader
{
public:
    void addSample (std::string path, const juce::MemoryBlock& bytes)
    {
        samples[std::move (path)] = std::vector<std::uint8_t> (
            static_cast<const std::uint8_t*> (bytes.getData()),
            static_cast<const std::uint8_t*> (bytes.getData()) + bytes.getSize());
    }

    sfizioso::SampleData read (const std::string& path) override
    {
        auto it = samples.find (path);
        if (it == samples.end())
            return {};

        return { it->second.data(), it->second.size() };
    }

private:
    std::map<std::string, std::vector<std::uint8_t>> samples;
};

juce::MemoryBlock makeSineWav()
{
    constexpr double sampleRate = 44100.0;
    constexpr int frames = 4096;

    juce::AudioBuffer<float> audio (1, frames);
    for (int i = 0; i < frames; ++i)
        audio.setSample (0, i, 0.35f * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / sampleRate));

    juce::MemoryBlock bytes;
    auto stream = std::make_unique<juce::MemoryOutputStream> (bytes, false);
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (stream.release(), sampleRate, 1, 16, {}, 0));

    REQUIRE (writer != nullptr);
    writer->writeFromAudioSampleBuffer (audio, 0, frames);
    writer.reset();

    return bytes;
}

float renderPeak (PlayerEngine& engine)
{
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, juce::uint8 (100)), 0);

    juce::AudioBuffer<float> buffer (2, 256);
    float peak = 0.0f;

    for (int block = 0; block < 12; ++block)
    {
        buffer.clear();
        juce::MidiBuffer blockMidi;
        if (block == 0)
            blockMidi.swapWith (midi);

        engine.processBlock (buffer, blockMidi);
        peak = std::max (peak, buffer.getMagnitude (0, buffer.getNumSamples()));
    }

    return peak;
}

} // namespace

TEST_CASE ("PlayerEngine renders identical samples from disk and SampleReader memory", "[player_core][sample_reader]")
{
    const auto wavBytes = makeSineWav();

    const auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("sfizioso-autosampler-sample-reader-test");
    REQUIRE (tempRoot.createDirectory().wasOk());
    const auto tempDir = tempRoot.getNonexistentChildFile ("run", "", false);
    REQUIRE (tempDir.createDirectory().wasOk());

    const auto sampleFile = tempDir.getChildFile ("tone.wav");
    REQUIRE (sampleFile.replaceWithData (wavBytes.getData(), wavBytes.getSize()));

    constexpr const char* sfzText = R"(
<region>
sample=tone.wav
pitch_keycenter=60
lokey=0
hikey=127
ampeg_attack=0.001
ampeg_release=0.02
volume=-6
)";

    PlayerEngine diskEngine;
    diskEngine.prepareToPlay (44100.0, 256);
    REQUIRE (diskEngine.loadSfzString (sfzText, tempDir.getChildFile ("preset.sfz").getFullPathName()));
    const float diskPeak = renderPeak (diskEngine);

    MemorySampleReader reader;
    reader.addSample ("tone.wav", wavBytes);

    PlayerEngine memoryEngine;
    memoryEngine.prepareToPlay (44100.0, 256);
    memoryEngine.setSampleReader (&reader);
    REQUIRE (memoryEngine.loadSfzString (sfzText, "/__memory__/preset.sfz"));
    const float memoryPeak = renderPeak (memoryEngine);

    CHECK (diskPeak > 0.01f);
    CHECK (memoryPeak > 0.01f);
    CHECK (std::abs (diskPeak - memoryPeak) < 0.0001f);

    tempDir.deleteRecursively();
}
