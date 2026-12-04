// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/Types.h"

namespace dubli
{

/** The intervals of a scale, as semitone offsets from its root. */
struct ScaleDefinition
{
    const int* degrees;
    int        count;
};

/** The scale table, shared by the mapper and by anything that needs to know
    which pitch classes a scale contains. */
ScaleDefinition getScale (ScaleType type) noexcept;

/** Writes the pitch classes of a scale, offset by the root, into out.
    Returns how many were written, at most maxOut. */
int scalePitchClasses (ScaleType type, int root, int* out, int maxOut) noexcept;

} // namespace dubli
