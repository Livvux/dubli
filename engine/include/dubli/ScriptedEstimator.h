// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/PitchEstimator.h"

#include <vector>

namespace dubli
{

/** A PitchEstimator that ignores the audio and replays a canned estimate
    sequence, one estimate per hop. It exists so tests can prove the engine
    depends only on the PitchEstimator interface, and so a future model backend
    has a reference implementation to match. */
class ScriptedEstimator : public PitchEstimator
{
public:
    /** @param script one estimate per hop; the final entry repeats forever */
    explicit ScriptedEstimator (std::vector<PitchEstimate> script);

    void prepare (double sampleRate, int maxBlockSize) override;

    void setSettings (const PitchEstimatorSettings&) noexcept override {}

    int process (const float* mono, int numSamples, int64_t startSample,
                 PitchEstimate* out, int maxOut) override;

    int getHopSize() const noexcept override { return hopSize; }

    int latencySamples() const override { return hopSize; }

    const char* name() const override { return "scripted"; }

private:
    std::vector<PitchEstimate> script;
    std::size_t nextIndex = 0;
    int     hopSize = 128;
    int64_t samplesSinceHop = 0;
};

} // namespace dubli
