// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/InputConditioner.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

namespace
{
constexpr float pi = 3.14159265358979323846f;
constexpr float butterworthQ = 0.70710678f;
constexpr float maxSample = 1.0e4f;   // +80 dBFS: no real signal, but its square still fits a float
} // namespace

void InputConditioner::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;

    const auto fs = static_cast<float> (sampleRate);
    const auto onePole = [fs] (float seconds) { return 1.0f - std::exp (-1.0f / (seconds * fs)); };

    // The gate level is a symmetric 10 ms RMS follower. An asymmetric
    // fast-attack / slow-release envelope rides a couple of dB above the true
    // RMS on tonal signals, which would make the gate threshold disagree with
    // the meter the user is looking at.
    gateCoeff      = onePole (0.010f);
    peakDecayCoeff = std::exp (-1.0f / (0.25f * fs));
    meterCoeff     = onePole (0.100f);   // 100 ms

    reset();
}

void InputConditioner::reset() noexcept
{
    z1 = z2 = 0.0f;
    lastHpfHz = -1.0f;

    levelSquared = 0.0f;
    levelDb      = -100.0f;
    gateOpen     = false;

    peakLinear   = 0.0f;
    peakDb       = -100.0f;
    meterSquared = 0.0f;
    rmsDb        = -100.0f;
}

void InputConditioner::updateCoefficients (float hpfHz) noexcept
{
    lastHpfHz = hpfHz;

    const auto fs = static_cast<float> (sampleRate);
    const auto fc = std::clamp (hpfHz, 10.0f, fs * 0.45f);

    const auto w0    = 2.0f * pi * fc / fs;
    const auto cosW0 = std::cos (w0);
    const auto alpha = std::sin (w0) / (2.0f * butterworthQ);
    const auto a0    = 1.0f + alpha;

    b0 = ((1.0f + cosW0) * 0.5f) / a0;
    b1 = -(1.0f + cosW0) / a0;
    b2 = ((1.0f + cosW0) * 0.5f) / a0;
    a1 = (-2.0f * cosW0) / a0;
    a2 = (1.0f - alpha) / a0;
}

void InputConditioner::process (float* samples, int numSamples, const EngineParams& params) noexcept
{
    if (samples == nullptr || numSamples <= 0)
        return;

    if (params.hpfHz != lastHpfHz)
        updateCoefficients (params.hpfHz);

    const auto gain = std::pow (10.0f, params.inputGainDb / 20.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        auto x = samples[i] * gain;

        // A host can hand over NaN, infinity or garbage far past full scale.
        // Let in once, it stays in the filter and the level followers for good.
        if (! (std::fabs (x) < maxSample))
            x = 0.0f;

        const auto y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        x = y;

        samples[i] = x;

        const auto squared = x * x;

        levelSquared += (squared - levelSquared) * gateCoeff;

        peakLinear    = std::max (std::fabs (x), peakLinear * peakDecayCoeff);
        meterSquared += (squared - meterSquared) * meterCoeff;
    }

    levelDb = 10.0f * std::log10 (levelSquared + 1.0e-20f);
    peakDb  = 20.0f * std::log10 (peakLinear + 1.0e-10f);
    rmsDb   = 10.0f * std::log10 (meterSquared + 1.0e-20f);

    const auto closeThreshold = params.gateThresholdDb - gateHysteresisDb;

    if (! gateOpen && levelDb >= params.gateThresholdDb)
        gateOpen = true;
    else if (gateOpen && levelDb < closeThreshold)
        gateOpen = false;
}

} // namespace dubli
