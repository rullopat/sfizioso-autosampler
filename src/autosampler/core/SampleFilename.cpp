#include "core/SampleFilename.h"

namespace samplemachine
{

juce::String midiNoteName (int midiNote, int octaveOfMiddleC)
{
    static const char* const names[] =
        { "C", "Cs", "D", "Ds", "E", "F", "Fs", "G", "Gs", "A", "As", "B" };

    const int n      = juce::jlimit (0, 127, midiNote);
    const int octave = n / 12 + (octaveOfMiddleC - 5);
    return juce::String (names[n % 12]) + juce::String (octave);
}

juce::String makeSampleFilename (const juce::String& instrumentName,
                                 int midiNote,
                                 int velocity,
                                 int rrOneBased,
                                 std::optional<int> layerValue,
                                 SamplingSession::OutputFormat format)
{
    juce::String base = instrumentName
         + "_"   + midiNoteName (midiNote)
         + "_v"  + juce::String (velocity)
         + "_rr" + juce::String (rrOneBased);

    if (layerValue.has_value())
        base += "_t" + juce::String (*layerValue);

    return base + (format == SamplingSession::OutputFormat::Flac ? ".flac" : ".wav");
}

} // namespace samplemachine
