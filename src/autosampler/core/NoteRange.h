#pragma once

#include <cstddef>
#include <vector>

namespace samplemachine
{

class NoteRange
{
public:
    enum class Mode
    {
        AllKeys,
        Range,
        Interval,
        ExplicitList
    };

    static NoteRange allKeys();
    static NoteRange range (int lowNote, int highNote);
    static NoteRange interval (int lowNote, int highNote, int stepSemitones);
    static NoteRange explicitList (std::vector<int> notes);

    [[nodiscard]] Mode mode() const noexcept                     { return modeValue; }
    [[nodiscard]] const std::vector<int>& notes() const noexcept { return noteValues; }
    [[nodiscard]] std::size_t size() const noexcept              { return noteValues.size(); }
    [[nodiscard]] bool isEmpty() const noexcept                  { return noteValues.empty(); }
    [[nodiscard]] int lowNote() const noexcept                   { return noteValues.empty() ? -1 : noteValues.front(); }
    [[nodiscard]] int highNote() const noexcept                  { return noteValues.empty() ? -1 : noteValues.back(); }

private:
    NoteRange (Mode m, std::vector<int> n) : modeValue (m), noteValues (std::move (n)) {}

    Mode modeValue;
    std::vector<int> noteValues;
};

} // namespace samplemachine
