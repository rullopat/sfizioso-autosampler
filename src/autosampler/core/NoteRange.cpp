#include "core/NoteRange.h"

#include <algorithm>

namespace samplemachine
{

namespace
{
    constexpr int allKeysLow  = 21;   // A0
    constexpr int allKeysHigh = 108;  // C8

    std::vector<int> stepThroughRange (int low, int high, int step)
    {
        std::vector<int> result;
        if (low > high || step <= 0)
            return result;

        result.reserve (static_cast<std::size_t> ((high - low) / step + 2));
        for (int n = low; n <= high; n += step)
            result.push_back (n);

        if (! result.empty() && result.back() != high)
            result.push_back (high);

        return result;
    }
} // namespace

NoteRange NoteRange::allKeys()
{
    return NoteRange (Mode::AllKeys, stepThroughRange (allKeysLow, allKeysHigh, 1));
}

NoteRange NoteRange::range (int lowNote, int highNote)
{
    return NoteRange (Mode::Range, stepThroughRange (lowNote, highNote, 1));
}

NoteRange NoteRange::interval (int lowNote, int highNote, int stepSemitones)
{
    return NoteRange (Mode::Interval, stepThroughRange (lowNote, highNote, stepSemitones));
}

NoteRange NoteRange::explicitList (std::vector<int> notes)
{
    std::sort (notes.begin(), notes.end());
    notes.erase (std::unique (notes.begin(), notes.end()), notes.end());
    notes.erase (
        std::remove_if (notes.begin(), notes.end(),
                        [] (int n) { return n < 0 || n > 127; }),
        notes.end());
    return NoteRange (Mode::ExplicitList, std::move (notes));
}

} // namespace samplemachine
