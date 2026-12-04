// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/Types.h"

namespace dubli
{

/** Settings an estimator may need while running. */
struct PitchEstimatorSettings
{
    float pitchRangeLowHz  = 65.0f;
    float pitchRangeHighHz = 1500.0f;
    float minConfidence    = 0.7f;
};

/** Produces one pitch estimate per analysis hop.

    Implementations must not allocate, lock or touch the UI in process(): the
    audio thread owns that call. */
class PitchEstimator
{
public:
    virtual ~PitchEstimator() = default;

    virtual void prepare (double sampleRate, int maxBlockSize) = 0;

    /** Cheap: may be called while running, must not reallocate. */
    virtual void setSettings (const PitchEstimatorSettings& settings) noexcept = 0;

    /** Consumes a block of mono samples and writes at most maxOut estimates into
        the caller's preallocated buffer, returning how many were written. The
        caller must size the buffer for the worst case (block size / hop + 1). */
    virtual int process (const float* mono, int numSamples, int64_t startSample,
                         PitchEstimate* out, int maxOut) = 0;

    /** Samples between two estimates. */
    virtual int getHopSize() const = 0;

    /** Analysis latency of the most recent estimate, in samples. */
    virtual int latencySamples() const = 0;

    virtual const char* name() const = 0;
};

} // namespace dubli
