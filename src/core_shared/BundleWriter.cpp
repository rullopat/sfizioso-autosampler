#include "BundleWriter.h"

#include <cstring>

namespace samplemachine
{
namespace
{

using sfzbundle::BundleEntry;
using sfzbundle::BundleEntryType;
using sfzbundle::BundleHeader;
using sfzbundle::kBundleFlagFlacInside;
using sfzbundle::kBundleMagic;
using sfzbundle::kBundleVersion;

BundleEntryType sampleTypeForFile (const juce::File& file)
{
    if (file.hasFileExtension ("flac"))
        return BundleEntryType::SampleFlac;
    return BundleEntryType::SampleWav;
}

void writeNameField (std::uint8_t (&dst)[232], const juce::String& name, juce::String& error)
{
    const auto utf8 = name.toRawUTF8();
    const auto len = std::strlen (utf8);
    if (len > sizeof (dst) - 1)
    {
        error = "Bundle entry name too long: " + name;
        return;
    }

    std::memset (dst, 0, sizeof (dst));
    std::memcpy (dst, utf8, len);
}

} // namespace

void BundleWriter::addSfz (const juce::String& name, const juce::String& text)
{
    const auto utf8 = text.toRawUTF8();
    addBytes (BundleEntryType::SfzText, name, utf8, std::strlen (utf8));
}

bool BundleWriter::addSample (const juce::String& name, const juce::File& path, juce::String& error)
{
    if (! path.existsAsFile())
    {
        error = "Sample file not found: " + path.getFullPathName();
        return false;
    }

    juce::MemoryBlock bytes;
    if (! path.loadFileAsData (bytes))
    {
        error = "Cannot read sample file: " + path.getFullPathName();
        return false;
    }

    addBytes (sampleTypeForFile (path), name, bytes.getData(), bytes.getSize());
    return true;
}

void BundleWriter::addMetadata (const juce::String& name, const juce::var& json)
{
    const auto text = juce::JSON::toString (json, true);
    const auto utf8 = text.toRawUTF8();
    addBytes (BundleEntryType::MetadataJson, name, utf8, std::strlen (utf8));
}

void BundleWriter::addLogoPng (const juce::String& name, const juce::MemoryBlock& bytes)
{
    if (bytes.getSize() > 0)
        addBytes (BundleEntryType::LogoPng, name, bytes.getData(), bytes.getSize());
}

bool BundleWriter::writeToFile (const juce::File& outPath, juce::String& error) const
{
    if (entries.empty())
    {
        error = "Bundle has no entries";
        return false;
    }

    BundleHeader header {};
    header.magic      = kBundleMagic;
    header.version    = kBundleVersion;
    header.flags      = 0;
    header.entryCount = static_cast<std::uint32_t> (entries.size());
    header.headerSize = static_cast<std::uint32_t> (sizeof (BundleHeader));
    header.entrySize  = static_cast<std::uint32_t> (sizeof (BundleEntry));

    for (const auto& e : entries)
        if (e.type == BundleEntryType::SampleFlac)
            header.flags |= kBundleFlagFlacInside;

    const std::uint64_t headerBytes = sizeof (BundleHeader);
    const std::uint64_t tableBytes  = sizeof (BundleEntry) * entries.size();
    std::uint64_t offsetCursor = headerBytes + tableBytes;

    std::vector<BundleEntry> table (entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        auto& entry = table[i];
        std::memset (&entry, 0, sizeof (entry));
        entry.type   = static_cast<std::uint16_t> (entries[i].type);
        entry.offset = offsetCursor;
        entry.length = entries[i].payload.size();
        writeNameField (entry.name, entries[i].name, error);
        if (error.isNotEmpty())
            return false;
        offsetCursor += entries[i].payload.size();
    }

    if (! outPath.getParentDirectory().createDirectory().wasOk())
    {
        error = "Cannot create bundle output folder: " + outPath.getParentDirectory().getFullPathName();
        return false;
    }

    outPath.deleteFile();
    auto out = outPath.createOutputStream();
    if (out == nullptr)
    {
        error = "Cannot write bundle file: " + outPath.getFullPathName();
        return false;
    }

    if (! out->write (&header, sizeof (header)))
    {
        error = "Cannot write bundle header: " + outPath.getFullPathName();
        return false;
    }

    if (! table.empty()
        && ! out->write (table.data(), static_cast<std::size_t> (tableBytes)))
    {
        error = "Cannot write bundle table: " + outPath.getFullPathName();
        return false;
    }

    for (const auto& e : entries)
        if (! e.payload.empty()
            && ! out->write (e.payload.data(), e.payload.size()))
        {
            error = "Cannot write bundle payload: " + outPath.getFullPathName();
            return false;
        }

    out->flush();

    return true;
}

void BundleWriter::addBytes (sfzbundle::BundleEntryType type,
                             const juce::String& name,
                             const void* data, std::size_t size)
{
    Entry entry;
    entry.type = type;
    entry.name = name;
    if (data != nullptr && size > 0)
    {
        const auto* first = static_cast<const std::uint8_t*> (data);
        entry.payload.assign (first, first + size);
    }
    entries.push_back (std::move (entry));
}

} // namespace samplemachine
