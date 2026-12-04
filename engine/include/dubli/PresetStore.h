// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace dubli
{

/** A preset, as a set of parameter values by id. Storing values rather than a
    typed struct means a preset covers every parameter the shell exposes,
    including the ones the engine never sees. */
using PresetValues = std::vector<std::pair<std::string, float>>;

/** Presets on disk, one small text file each.

    Framework-free and only ever touched from the message thread. */
class PresetStore
{
public:
    explicit PresetStore (std::string directory);

    /** Creates the directory and writes the built-in presets if they are
        missing. Safe to call every launch. */
    void ensureBuiltins();

    /** Display names, sorted. */
    std::vector<std::string> list() const;

    bool exists (const std::string& name) const;

    bool load (const std::string& name, PresetValues& values) const;

    bool save (const std::string& name, const PresetValues& values);

private:
    std::string pathFor (const std::string& name) const;

    std::string directory;
};

/** The presets that ship with the product. */
struct BuiltinPreset
{
    const char* name;
    PresetValues values;
};

const std::vector<BuiltinPreset>& builtinPresets();

} // namespace dubli
