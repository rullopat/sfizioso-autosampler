#pragma once

#include <sfzbundle/Format.h>

#include <juce_core/juce_core.h>

#include <cstdint>
#include <vector>

namespace samplemachine
{

class BundleWriter
{
public:
    void addSfz (const juce::String& name, const juce::String& text);
    bool addSample (const juce::String& name, const juce::File& path, juce::String& error);
    void addMetadata (const juce::String& name, const juce::var& json);
    void addLogoPng (const juce::String& name, const juce::MemoryBlock& bytes);

    bool writeToFile (const juce::File& outPath, juce::String& error) const;

private:
    struct Entry
    {
        sfzbundle::BundleEntryType type = sfzbundle::BundleEntryType::Unknown;
        juce::String name;
        std::vector<std::uint8_t> payload;
    };

    void addBytes (sfzbundle::BundleEntryType type, const juce::String& name,
                   const void* data, std::size_t size);

    std::vector<Entry> entries;
};

} // namespace samplemachine
