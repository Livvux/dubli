// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/NoteMath.h"

#include <cstring>

using namespace dubli;

TEST_CASE ("midiToHz hits the reference pitches")
{
    CHECK (midiToHz (69.0f) == doctest::Approx (440.0f));
    CHECK (midiToHz (57.0f) == doctest::Approx (220.0f));
    CHECK (midiToHz (81.0f) == doctest::Approx (880.0f));
    CHECK (midiToHz (60.0f) == doctest::Approx (261.6256f).epsilon (1e-4));
}

TEST_CASE ("hzToMidi inverts midiToHz across the useful range")
{
    for (int note = 24; note <= 108; ++note)
        CHECK (hzToMidi (midiToHz (static_cast<float> (note)))
               == doctest::Approx (static_cast<float> (note)).epsilon (1e-4));
}

TEST_CASE ("hzToMidi rejects non-positive frequencies")
{
    CHECK (hzToMidi (0.0f) < 0.0f);
    CHECK (hzToMidi (-10.0f) < 0.0f);
}

TEST_CASE ("centsBetween measures octaves and semitones")
{
    CHECK (centsBetween (880.0f, 440.0f) == doctest::Approx (1200.0f));
    CHECK (centsBetween (440.0f, 880.0f) == doctest::Approx (-1200.0f));
    CHECK (centsBetween (midiToHz (61.0f), midiToHz (60.0f)) == doctest::Approx (100.0f).epsilon (1e-3));
    CHECK (centsBetween (0.0f, 440.0f) == 0.0f);
    CHECK (centsBetween (440.0f, 0.0f) == 0.0f);
}

TEST_CASE ("centsBetweenMidi measures semitones directly")
{
    CHECK (centsBetweenMidi (61.0f, 60.0f) == doctest::Approx (100.0f));
    CHECK (centsBetweenMidi (60.0f, 61.0f) == doctest::Approx (-100.0f));
    CHECK (centsBetweenMidi (69.0f, 69.0f) == 0.0f);

    // It must agree with the frequency form for the same two pitches.
    CHECK (centsBetweenMidi (76.02f, 69.0f)
           == doctest::Approx (centsBetween (midiToHz (76.02f), midiToHz (69.0f))).epsilon (1e-3));
}

TEST_CASE ("roundMidi rounds to nearest and clamps to the MIDI range")
{
    CHECK (roundMidi (60.4f) == 60);
    CHECK (roundMidi (60.6f) == 61);
    CHECK (roundMidi (60.5f) == 61);
    CHECK (roundMidi (-5.0f) == 0);
    CHECK (roundMidi (200.0f) == 127);
}

TEST_CASE ("noteName formats note names")
{
    char buffer[8] = {};

    noteName (60, buffer, sizeof (buffer));
    CHECK (std::strcmp (buffer, "C4") == 0);

    noteName (61, buffer, sizeof (buffer));
    CHECK (std::strcmp (buffer, "C#4") == 0);

    noteName (69, buffer, sizeof (buffer));
    CHECK (std::strcmp (buffer, "A4") == 0);

    noteName (0, buffer, sizeof (buffer));
    CHECK (std::strcmp (buffer, "C-1") == 0);

    noteName (127, buffer, sizeof (buffer));
    CHECK (std::strcmp (buffer, "G9") == 0);

    noteName (-1, buffer, sizeof (buffer));
    CHECK (buffer[0] == '\0');
}
