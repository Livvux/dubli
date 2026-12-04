// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/ScriptedEstimator.h"

#include <vector>

using namespace dubli;

namespace
{
std::vector<PitchEstimate> makeScript()
{
    std::vector<PitchEstimate> script (4);

    script[0].f0Hz = 220.0f; script[0].confidence = 0.9f;
    script[1].f0Hz = 330.0f; script[1].confidence = 0.8f;
    script[2].f0Hz = 0.0f;   script[2].confidence = 0.0f;
    script[3].f0Hz = 440.0f; script[3].confidence = 0.95f;

    return script;
}
} // namespace

TEST_CASE ("ScriptedEstimator replays one estimate per hop")
{
    ScriptedEstimator estimator (makeScript());
    estimator.prepare (48000.0, 64);

    const std::vector<float> silence (1024, 0.0f);
    PitchEstimate buffer[16];

    const auto produced = estimator.process (silence.data(), 1024, 0, buffer, 16);

    CHECK (produced == 8);                 // 1024 samples at a 128-sample hop
    CHECK (buffer[0].f0Hz == 220.0f);
    CHECK (buffer[1].f0Hz == 330.0f);
    CHECK (buffer[2].f0Hz == 0.0f);
    CHECK (buffer[3].f0Hz == 440.0f);
    CHECK (buffer[4].f0Hz == 440.0f);      // the last entry repeats
    CHECK (buffer[7].f0Hz == 440.0f);

    CHECK (buffer[0].sampleIndex == 128);
    CHECK (buffer[1].sampleIndex == 256);
    CHECK (buffer[7].sampleIndex == 1024);
}

TEST_CASE ("ScriptedEstimator continues across block boundaries")
{
    ScriptedEstimator estimator (makeScript());
    estimator.prepare (48000.0, 64);

    const std::vector<float> silence (1024, 0.0f);
    PitchEstimate buffer[16];

    auto total = 0;

    for (int offset = 0; offset < 1024; offset += 64)
        total += estimator.process (silence.data() + offset, 64, offset, buffer, 16);

    CHECK (total == 8);
}

TEST_CASE ("ScriptedEstimator respects the output capacity")
{
    ScriptedEstimator estimator (makeScript());
    estimator.prepare (48000.0, 64);

    const std::vector<float> silence (1024, 0.0f);
    PitchEstimate buffer[2];

    CHECK (estimator.process (silence.data(), 1024, 0, buffer, 2) == 2);
}

TEST_CASE ("an empty script still produces estimates")
{
    ScriptedEstimator estimator ({});
    estimator.prepare (48000.0, 64);

    const std::vector<float> silence (256, 0.0f);
    PitchEstimate buffer[4];

    CHECK (estimator.process (silence.data(), 256, 0, buffer, 4) == 2);
    CHECK (buffer[0].f0Hz == 0.0f);
}
