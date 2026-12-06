// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/PresetStore.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>

namespace dubli
{

namespace
{
constexpr const char* extension = ".dubli-preset";

/** Turns a display name into something safe to use as a file name. */
std::string sanitise (const std::string& name)
{
    std::string result;

    for (const auto character : name)
    {
        const auto isSafe = std::isalnum (static_cast<unsigned char> (character)) != 0
                         || character == '-' || character == '_' || character == ' ';

        result.push_back (isSafe ? character : '-');
    }

    // Collapse runs of dashes and trim, so the name stays readable.
    std::string collapsed;

    for (const auto character : result)
    {
        if (character == '-' && !collapsed.empty() && collapsed.back() == '-')
            continue;

        collapsed.push_back (character);
    }

    while (!collapsed.empty() && (collapsed.front() == '-' || collapsed.front() == ' '))
        collapsed.erase (collapsed.begin());

    while (!collapsed.empty() && (collapsed.back() == '-' || collapsed.back() == ' '))
        collapsed.pop_back();

    return collapsed.empty() ? std::string ("preset") : collapsed;
}

std::string trim (const std::string& text)
{
    const auto begin = text.find_first_not_of (" \t\r\n");
    const auto end   = text.find_last_not_of (" \t\r\n");

    if (begin == std::string::npos)
        return {};

    return text.substr (begin, end - begin + 1);
}
} // namespace

PresetStore::PresetStore (std::string directoryIn)
    : directory (std::move (directoryIn))
{
}

std::string PresetStore::pathFor (const std::string& name) const
{
    return directory + "/" + sanitise (name) + extension;
}

const std::vector<BuiltinPreset>& builtinPresets()
{
    static const std::vector<BuiltinPreset> presets =
    {
        { "Vocal - low latency",
          { { "latencyMode", 0.0f }, { "sensitivity", 0.7f }, { "stabilization", 0.5f },
            { "pitchRangeLowHz", 65.0f }, { "pitchRangeHighHz", 1500.0f } } },

        { "Vocal - stable",
          { { "latencyMode", 2.0f }, { "sensitivity", 0.5f }, { "stabilization", 0.85f },
            { "pitchRangeLowHz", 65.0f }, { "pitchRangeHighHz", 1500.0f } } },

        { "Guitar",
          { { "latencyMode", 1.0f }, { "hpfHz", 80.0f }, { "gateThresholdDb", -40.0f },
            { "pitchRangeLowHz", 80.0f }, { "pitchRangeHighHz", 1500.0f } } },

        { "Bass",
          { { "latencyMode", 2.0f }, { "hpfHz", 30.0f }, { "gateThresholdDb", -40.0f },
            { "pitchRangeLowHz", 40.0f }, { "pitchRangeHighHz", 800.0f },
            { "stabilization", 0.8f } } },

        { "Whistle / high voice",
          { { "latencyMode", 0.0f }, { "hpfHz", 200.0f }, { "pitchRangeLowHz", 300.0f },
            { "pitchRangeHighHz", 2500.0f } } }
    };

    return presets;
}

void PresetStore::ensureBuiltins()
{
    std::error_code error;
    std::filesystem::create_directories (directory, error);

    for (const auto& preset : builtinPresets())
        if (! exists (preset.name))
            save (preset.name, preset.values);
}

std::vector<std::string> PresetStore::list() const
{
    std::vector<std::string> names;

    std::error_code error;

    // Only the overloads that cannot throw: this runs in the plugin's
    // constructor, inside the host.
    for (std::filesystem::directory_iterator entry (directory, error), end; ! error && entry != end; entry.increment (error))
    {
        if (! entry->is_regular_file (error))
            continue;

        const auto path = entry->path();

        if (path.extension() != extension)
            continue;

        // The display name lives in the file, so the list does not depend on
        // how the name was sanitised for the file system.
        std::ifstream file (path);

        if (! file.is_open())
            continue;

        std::string line;
        std::getline (file, line);

        const auto name = trim (line);

        if (! name.empty())
            names.push_back (name);
    }

    std::sort (names.begin(), names.end());
    return names;
}

bool PresetStore::exists (const std::string& name) const
{
    std::error_code error;
    return std::filesystem::exists (pathFor (name), error);
}

bool PresetStore::load (const std::string& name, PresetValues& values) const
{
    std::ifstream file (pathFor (name));

    if (! file.is_open())
        return false;

    values.clear();

    std::string line;

    while (std::getline (file, line))
    {
        const auto trimmed = trim (line);

        if (trimmed.empty() || trimmed.front() == '#')
            continue;

        const auto separator = trimmed.find ('=');

        if (separator == std::string::npos)
            continue;

        const auto key = trim (trimmed.substr (0, separator));
        const auto text = trim (trimmed.substr (separator + 1));

        if (key.empty() || text.empty())
            continue;

        // The host's locale may use a decimal comma; the file never does. A
        // malformed line must not lose the rest of the preset.
        std::istringstream parser (text);
        parser.imbue (std::locale::classic());

        if (float value = 0.0f; parser >> value && std::isfinite (value))
            values.emplace_back (key, value);
    }

    return true;
}

bool PresetStore::save (const std::string& name, const PresetValues& values)
{
    std::error_code error;
    std::filesystem::create_directories (directory, error);

    std::ofstream file (pathFor (name), std::ios::trunc);

    if (! file.is_open())
        return false;

    file.imbue (std::locale::classic());

    // First line is the display name, which may contain characters the file
    // name cannot.
    file << name << "\n";
    file << "# Dubli preset\n";

    for (const auto& [key, value] : values)
        file << key << "=" << value << "\n";

    return file.good();
}

} // namespace dubli
