// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/ScriptedEstimator.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

ScriptedEstimator::ScriptedEstimator (std::vector<PitchEstimate> scriptIn)
    : script (std::move (scriptIn))
{
    if (script.empty())
        script.push_back (PitchEstimate{});
}

void ScriptedEstimator::prepare (double sampleRate, int)
{
    hopSize = std::max (16, static_cast<int> (std::lround (128.0 * sampleRate / 48000.0)));
    nextIndex = 0;
    samplesSinceHop = 0;
}

int ScriptedEstimator::process (const float* mono, int numSamples, int64_t startSample,
                                PitchEstimate* out, int maxOut)
{
    static_cast<void> (mono);

    if (out == nullptr || numSamples <= 0 || maxOut <= 0)
        return 0;

    auto produced = 0;

    for (int i = 0; i < numSamples; ++i)
    {
        if (++samplesSinceHop < hopSize)
            continue;

        samplesSinceHop = 0;

        if (produced >= maxOut)
            break;

        const auto index = std::min (nextIndex, script.size() - 1);

        out[produced] = script[index];
        out[produced].sampleIndex = startSample + i + 1;

        ++nextIndex;
        ++produced;
    }

    return produced;
}

} // namespace dubli
