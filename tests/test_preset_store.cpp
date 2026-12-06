// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/PresetStore.h"
#include "dubli/ScaleTables.h"

#include <algorithm>
#include <clocale>
#include <filesystem>
#include <fstream>
#include <locale>
#include <string>

using namespace dubli;

namespace
{
std::string testDirectory()
{
    return (std::filesystem::current_path() / "dubli-preset-test").string();
}

void clearTestDirectory()
{
    std::error_code error;
    std::filesystem::remove_all (testDirectory(), error);
}
} // namespace

TEST_CASE ("every scale reports its pitch classes")
{
    struct Case { ScaleType type; std::vector<int> expected; };

    const std::vector<Case> cases =
    {
        { ScaleType::major,           { 0, 2, 4, 5, 7, 9, 11 } },
        { ScaleType::minor,           { 0, 2, 3, 5, 7, 8, 10 } },
        { ScaleType::majorPentatonic, { 0, 2, 4, 7, 9 } },
        { ScaleType::blues,           { 0, 3, 5, 6, 7, 10 } },
        { ScaleType::chromatic,       { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } }
    };

    for (const auto& c : cases)
    {
        int out[12] = {};
        const auto count = scalePitchClasses (c.type, 0, out, 12);

        CHECK (count == static_cast<int> (c.expected.size()));

        for (int i = 0; i < count; ++i)
            CHECK (out[i] == c.expected[static_cast<std::size_t> (i)]);
    }
}

TEST_CASE ("a root transposes the pitch classes")
{
    int out[12] = {};
    const auto count = scalePitchClasses (ScaleType::major, 7, out, 12);

    CHECK (count == 7);
    CHECK (out[0] == 7);    // G
    CHECK (out[1] == 9);    // A
    CHECK (out[6] == 6);    // F sharp, wrapped round
}

TEST_CASE ("a short output buffer is not overrun")
{
    int out[3] = { -1, -1, -1 };
    const auto count = scalePitchClasses (ScaleType::major, 0, out, 3);

    CHECK (count == 3);
    CHECK (out[0] == 0);
    CHECK (out[1] == 2);
    CHECK (out[2] == 4);
}

TEST_CASE ("the scale table agrees with the mapper's own view")
{
    // getScale is what ScaleMapper snaps with, so the two must not drift.
    for (int type = 0; type <= static_cast<int> (ScaleType::blues); ++type)
    {
        const auto scale = getScale (static_cast<ScaleType> (type));

        int out[12] = {};
        const auto count = scalePitchClasses (static_cast<ScaleType> (type), 0, out, 12);

        CHECK (count == scale.count);

        for (int i = 0; i < count; ++i)
            CHECK (out[i] == scale.degrees[i]);
    }
}

TEST_CASE ("a preset round-trips through the store")
{
    clearTestDirectory();

    PresetStore store (testDirectory());

    const PresetValues values =
    {
        { "inputGainDb", 6.5f },
        { "sensitivity", 0.75f },
        { "latencyMode", 2.0f }
    };

    REQUIRE (store.save ("My take", values));
    CHECK (store.exists ("My take"));

    PresetValues loaded;
    REQUIRE (store.load ("My take", loaded));

    REQUIRE (loaded.size() == values.size());

    for (std::size_t i = 0; i < values.size(); ++i)
    {
        CHECK (loaded[i].first == values[i].first);
        CHECK (loaded[i].second == doctest::Approx (values[i].second));
    }

    clearTestDirectory();
}

TEST_CASE ("a name with awkward characters still lists under its display name")
{
    clearTestDirectory();

    PresetStore store (testDirectory());

    const PresetValues values { { "sensitivity", 0.5f } };

    REQUIRE (store.save ("Vocal — stable / take 2", values));

    const auto names = store.list();

    REQUIRE (names.size() == 1);
    CHECK (names[0] == "Vocal — stable / take 2");

    clearTestDirectory();
}

TEST_CASE ("ensureBuiltins writes the shipped presets once")
{
    clearTestDirectory();

    PresetStore store (testDirectory());
    store.ensureBuiltins();

    const auto first = store.list();
    CHECK (first.size() == builtinPresets().size());

    store.ensureBuiltins();
    CHECK (store.list().size() == first.size());

    clearTestDirectory();
}

TEST_CASE ("a malformed line does not lose the rest of a preset")
{
    clearTestDirectory();

    PresetStore store (testDirectory());

    const auto path = testDirectory() + "/broken" ".dubli-preset";
    std::filesystem::create_directories (testDirectory());

    {
        std::ofstream file (path, std::ios::trunc);
        file << "Broken\n";
        file << "sensitivity=0.5\n";
        file << "this-is-not-a-pair\n";
        file << "hpfHz=not-a-number\n";
        file << "gateThresholdDb=nan\n";
        file << "transpose=inf\n";
        file << "inputGainDb=3\n";
    }

    PresetValues loaded;
    REQUIRE (store.load ("Broken", loaded));

    REQUIRE (loaded.size() == 2);
    CHECK (loaded[0].first == "sensitivity");
    CHECK (loaded[1].first == "inputGainDb");

    clearTestDirectory();
}

TEST_CASE ("loading a preset that does not exist fails cleanly")
{
    clearTestDirectory();

    PresetStore store (testDirectory());

    PresetValues loaded { { "keep", 1.0f } };
    CHECK_FALSE (store.load ("Nothing here", loaded));
    CHECK (loaded.size() == 1);   // untouched

    clearTestDirectory();
}

TEST_CASE ("a preset reads and writes the same in a decimal-comma locale")
{
    // A host may switch the whole process to the user's locale.
    const std::string previousC = std::setlocale (LC_ALL, nullptr);
    const auto previous = std::locale();

    try
    {
        std::locale::global (std::locale ("de_DE.UTF-8"));
    }
    catch (const std::runtime_error&)
    {
        return;   // this system has no such locale, so there is nothing to test
    }

    clearTestDirectory();

    PresetStore store (testDirectory());

    REQUIRE (store.save ("Comma", { { "sensitivity", 0.75f }, { "pitchRangeHighHz", 1500.0f } }));

    PresetValues loaded;
    REQUIRE (store.load ("Comma", loaded));

    std::locale::global (previous);
    std::setlocale (LC_ALL, previousC.c_str());

    REQUIRE (loaded.size() == 2);
    CHECK (loaded[0].second == doctest::Approx (0.75f));
    CHECK (loaded[1].second == doctest::Approx (1500.0f));

    clearTestDirectory();
}
