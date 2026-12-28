#include <catch2/catch_test_macros.hpp>

#include "core/NoteRange.h"

using samplemachine::NoteRange;

TEST_CASE ("NoteRange::allKeys covers A0..C8 (88 keys)", "[NoteRange]")
{
    auto r = NoteRange::allKeys();
    REQUIRE (r.mode() == NoteRange::Mode::AllKeys);
    REQUIRE (r.lowNote()  == 21);
    REQUIRE (r.highNote() == 108);
    REQUIRE (r.size() == 88);
}

TEST_CASE ("NoteRange::range is inclusive chromatic", "[NoteRange]")
{
    auto r = NoteRange::range (60, 72);
    REQUIRE (r.size() == 13);
    REQUIRE (r.notes().front() == 60);
    REQUIRE (r.notes().back()  == 72);

    for (std::size_t i = 1; i < r.notes().size(); ++i)
        REQUIRE (r.notes()[i] - r.notes()[i - 1] == 1);
}

TEST_CASE ("NoteRange::range with single note", "[NoteRange]")
{
    auto r = NoteRange::range (60, 60);
    REQUIRE (r.size() == 1);
    REQUIRE (r.notes()[0] == 60);
}

TEST_CASE ("NoteRange::range with high < low is empty", "[NoteRange]")
{
    auto r = NoteRange::range (72, 60);
    REQUIRE (r.isEmpty());
}

TEST_CASE ("NoteRange::interval steps by N semitones", "[NoteRange]")
{
    SECTION ("step divides range cleanly")
    {
        auto r = NoteRange::interval (60, 72, 3);
        REQUIRE (r.notes() == std::vector<int> { 60, 63, 66, 69, 72 });
    }

    SECTION ("step does not divide cleanly — high note still included")
    {
        auto r = NoteRange::interval (60, 71, 3);
        REQUIRE (r.notes() == std::vector<int> { 60, 63, 66, 69, 71 });
    }

    SECTION ("step of 1 equals chromatic range")
    {
        auto r = NoteRange::interval (60, 65, 1);
        REQUIRE (r.size() == 6);
    }

    SECTION ("invalid step returns empty")
    {
        REQUIRE (NoteRange::interval (60, 72, 0).isEmpty());
        REQUIRE (NoteRange::interval (60, 72, -1).isEmpty());
    }
}

TEST_CASE ("NoteRange::explicitList sorts, dedupes, and clamps to MIDI range", "[NoteRange]")
{
    auto r = NoteRange::explicitList ({ 60, 72, 60, 200, -5, 48 });
    REQUIRE (r.notes() == std::vector<int> { 48, 60, 72 });
}

TEST_CASE ("NoteRange::explicitList with all-invalid input is empty", "[NoteRange]")
{
    auto r = NoteRange::explicitList ({ -1, 128, 200 });
    REQUIRE (r.isEmpty());
}
