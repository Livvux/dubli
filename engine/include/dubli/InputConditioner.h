// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/EngineParams.h"

namespace dubli
{

/** Gain, high-pass, noise gate and metering.

    The gate and the meters observe the conditioned signal, but the audio is
    never muted here: gating affects note tracking only, so the dry signal still
    reaches the output for monitoring and recording. */
class InputConditioner
{
public:
    /** The gate closes this far below the level at which it opens. */
    static constexpr float gateHysteresisDb = 3.0f;

    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /** Conditions the block in place and updates the gate and the meters. */
    void process (float* samples, int numSamples, const EngineParams& params) noexcept;

    bool  isGateOpen() const noexcept { return gateOpen; }
    float getLevelDb() const noexcept { return levelDb; }  ///< smoothed level driving the gate
    float getPeakDb() const noexcept  { return peakDb; }   ///< metered peak, for the UI
    float getRmsDb() const noexcept   { return rmsDb; }    ///< metered RMS, for the UI

private:
    void updateCoefficients (float hpfHz) noexcept;

    double sampleRate = 48000.0;

    // 2nd-order Butterworth high-pass, transposed direct form II
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;
    float lastHpfHz = -1.0f;

    // gate envelope
    float levelSquared = 0.0f;
    float levelDb      = -100.0f;
    bool  gateOpen     = false;

    // meters
    float peakLinear   = 0.0f;
    float peakDb       = -100.0f;
    float meterSquared = 0.0f;
    float rmsDb        = -100.0f;

    // one-pole coefficients, derived from the sample rate in prepare()
    float gateCoeff     = 0.0f;
    float peakDecayCoeff = 0.0f;
    float meterCoeff    = 0.0f;
};

} // namespace dubli
