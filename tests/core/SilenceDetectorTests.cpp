#include <catch2/catch_test_macros.hpp>

#include "core/SilenceDetector.h"

using samplemachine::SilenceDetector;

TEST_CASE ("SilenceDetector starts not silent", "[SilenceDetector]")
{
    SilenceDetector d;
    d.configure (0.001f, 1000);
    REQUIRE_FALSE (d.isSilent());
    REQUIRE (d.getSilentMs() == 0);
}

TEST_CASE ("SilenceDetector accumulates below-threshold time slices", "[SilenceDetector]")
{
    SilenceDetector d;
    d.configure (0.01f, 500);

    d.pushPeak (0.005f, 100);
    REQUIRE (d.getSilentMs() == 100);
    REQUIRE_FALSE (d.isSilent());

    d.pushPeak (0.005f, 200);
    REQUIRE (d.getSilentMs() == 300);
    REQUIRE_FALSE (d.isSilent());

    d.pushPeak (0.005f, 300);
    REQUIRE (d.getSilentMs() == 600);
    REQUIRE (d.isSilent());
}

TEST_CASE ("SilenceDetector resets count on above-threshold sample", "[SilenceDetector]")
{
    SilenceDetector d;
    d.configure (0.01f, 500);

    d.pushPeak (0.005f, 400);
    REQUIRE (d.getSilentMs() == 400);

    d.pushPeak (0.5f, 100);
    REQUIRE (d.getSilentMs() == 0);
    REQUIRE_FALSE (d.isSilent());

    d.pushPeak (0.005f, 600);
    REQUIRE (d.isSilent());
}

TEST_CASE ("SilenceDetector reset() clears state", "[SilenceDetector]")
{
    SilenceDetector d;
    d.configure (0.01f, 500);

    d.pushPeak (0.005f, 1000);
    REQUIRE (d.isSilent());

    d.reset();
    REQUIRE_FALSE (d.isSilent());
    REQUIRE (d.getSilentMs() == 0);
}

TEST_CASE ("SilenceDetector treats peak equal to threshold as audible", "[SilenceDetector]")
{
    SilenceDetector d;
    d.configure (0.01f, 500);

    d.pushPeak (0.01f, 1000);
    REQUIRE (d.getSilentMs() == 0);
    REQUIRE_FALSE (d.isSilent());
}

TEST_CASE ("SilenceDetector configure() resets count", "[SilenceDetector]")
{
    SilenceDetector d;
    d.configure (0.01f, 500);
    d.pushPeak (0.005f, 400);
    REQUIRE (d.getSilentMs() == 400);

    d.configure (0.02f, 1000);
    REQUIRE (d.getSilentMs() == 0);
    REQUIRE_FALSE (d.isSilent());
}
