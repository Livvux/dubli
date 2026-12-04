// SPDX-License-Identifier: AGPL-3.0-only
//
// Measures what the engine costs to run in real time and fails if it is over
// budget. Run it on a quiet machine; CI uses a looser budget because shared
// runners are noisy.
//
//   dubli_bench [--budget <percent-of-one-core>] [--seconds <n>]

#include "dubli/Engine.h"
#include "dubli/AdaptiveYinEstimator.h"
#include "signals.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int    blockSize  = 64;

struct CountingSink : MidiEventSink
{
    int count = 0;

    void handle (const MidiEvent&) override { ++count; }
};
} // namespace

int main (int argc, char** argv)
{
    auto budgetPercent = 10.0;
    auto seconds       = 20;

    for (int i = 1; i + 1 < argc; ++i)
    {
        if (std::strcmp (argv[i], "--budget") == 0)
            budgetPercent = std::atof (argv[++i]);
        else if (std::strcmp (argv[i], "--seconds") == 0)
            seconds = std::atoi (argv[++i]);
    }

    const auto totalSamples = static_cast<int> (sampleRate * seconds);

    // A realistic workload: the pitch changes every half second, with vibrato
    // and a little noise, so no stage gets to sit idle.
    std::vector<float> audio (static_cast<std::size_t> (totalSamples));

    const double notes[] = { 146.83, 196.0, 220.0, 261.63, 329.63, 392.0, 440.0, 523.25, 659.25 };
    const auto noteCount = static_cast<int> (sizeof (notes) / sizeof (notes[0]));

    auto index = 0;

    for (int offset = 0; offset < totalSamples; offset += 24000, ++index)
        dubli::test::addVoiceLike (audio, offset, 24000, sampleRate,
                                   notes[index % noteCount], 0.3f, 12, 15.0, 5.5, 0.005f, 4321u);

    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (EngineParams{});

    CountingSink sink;

    engine.process (audio.data(), blockSize, 0, sink);   // warm-up

    const auto start = std::chrono::steady_clock::now();

    for (int offset = 0; offset < totalSamples; offset += blockSize)
    {
        const auto count = std::min (blockSize, totalSamples - offset);
        engine.process (audio.data() + offset, count, offset, sink);
    }

    const auto elapsed = std::chrono::steady_clock::now() - start;
    const auto elapsedSeconds = std::chrono::duration<double> (elapsed).count();
    const auto percent = 100.0 * elapsedSeconds / static_cast<double> (seconds);

    std::printf ("audio            : %d s at %.0f Hz, %d-sample blocks\n", seconds, sampleRate, blockSize);
    std::printf ("events emitted   : %d\n", sink.count);
    std::printf ("wall time        : %.3f s\n", elapsedSeconds);
    std::printf ("real-time cost   : %.2f%% of one core (budget %.1f%%)\n", percent, budgetPercent);

    if (percent <= budgetPercent)
    {
        std::printf ("RESULT           : PASS\n");
        return 0;
    }

    std::printf ("RESULT           : FAIL — over budget\n");
    return 1;
}
