#include <catch2/catch_test_macros.hpp>

#include "BundleWriter.h"

#include <sfzbundle/Parser.h>

#include <juce_core/juce_core.h>

using samplemachine::BundleWriter;
using sfzbundle::BundleEntryType;
using sfzbundle::kBundleFlagEncrypted;
using sfzbundle::kBundleFlagFlacInside;

namespace
{

juce::File makeTempDir()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("sfizioso-autosampler-bundle-writer-test")
                   .getChildFile ("run-" + juce::String::toHexString (juce::Time::getMillisecondCounterHiRes()));
    REQUIRE (dir.createDirectory().wasOk());
    return dir;
}

} // namespace

TEST_CASE ("BundleWriter writes a plaintext portable sfzbundle with SFZ, metadata, and FLAC sample", "[BundleWriter]")
{
    const auto dir = makeTempDir();
    const auto flacFile = dir.getChildFile ("tone.flac");
    const std::uint8_t sampleBytes[] = { 'f', 'L', 'a', 'C', 0, 1, 2, 3 };
    REQUIRE (flacFile.replaceWithData (sampleBytes, sizeof (sampleBytes)));

    juce::DynamicObject::Ptr preset = new juce::DynamicObject();
    preset->setProperty ("id", "default");
    preset->setProperty ("name", "Tone");
    preset->setProperty ("sfz", "Tone.sfz");
    juce::Array<juce::var> presets;
    presets.add (juce::var (preset.get()));

    juce::DynamicObject::Ptr metadata = new juce::DynamicObject();
    metadata->setProperty ("presets", juce::var (presets));
    metadata->setProperty ("instrumentName", "Tone");

    BundleWriter writer;
    writer.addMetadata ("presets.json", juce::var (metadata.get()));
    writer.addSfz ("Tone.sfz", "<region>\nsample=tone.flac\n");

    juce::String error;
    REQUIRE (writer.addSample ("tone.flac", flacFile, error));

    const auto out = dir.getChildFile ("Tone.sfzbundle");
    REQUIRE (writer.writeToFile (out, error));

    juce::MemoryBlock bytes;
    REQUIRE (out.loadFileAsData (bytes));
    sfzbundle::BundleView bundle;
    REQUIRE (bundle.parse (bytes.getData(), bytes.getSize()));
    REQUIRE ((bundle.header().flags & kBundleFlagEncrypted) == 0);
    REQUIRE ((bundle.header().flags & kBundleFlagFlacInside) != 0);
    REQUIRE (bundle.header().entryCount == 3);
    REQUIRE (bundle.entries().size() == 3);

    REQUIRE (bundle.entries()[0].type == BundleEntryType::MetadataJson);
    REQUIRE (bundle.entries()[1].type == BundleEntryType::SfzText);
    REQUIRE (bundle.entries()[2].type == BundleEntryType::SampleFlac);
    REQUIRE (bundle.entries()[0].name == "presets.json");
    REQUIRE (bundle.entries()[1].name == "Tone.sfz");
    REQUIRE (bundle.entries()[2].name == "tone.flac");
}
