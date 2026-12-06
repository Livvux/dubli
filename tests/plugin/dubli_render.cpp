// SPDX-License-Identifier: AGPL-3.0-only
//
// Renders a raw mono float32 file through the real plugin processor, block by
// block as the standalone app's audio callback does, and prints every MIDI
// event with its absolute sample position. The browser build is checked against
// this output (web/parity.sh), so the reference is the code a host loads.
//
//   dubli_render <input.f32> <sampleRate> <blockSize> <output.f32> [id=value ...]

#include "PluginProcessor.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 5)
    {
        std::fprintf (stderr, "usage: dubli_render <input.f32> <sampleRate> <blockSize> <output.f32> [id=value ...]\n");
        return 2;
    }

    const juce::ScopedJuceInitialiser_GUI juce;

    std::ifstream file (argv[1], std::ios::binary);
    const std::vector<char> raw ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
    std::vector<float> input (raw.size() / sizeof (float));
    std::memcpy (input.data(), raw.data(), input.size() * sizeof (float));

    const auto sampleRate = std::atof (argv[2]);
    const auto blockSize  = std::atoi (argv[3]);

    dubli::DubliProcessor processor;

    for (int i = 5; i < argc; ++i)
    {
        const std::string assignment (argv[i]);
        const auto equals = assignment.find ('=');
        auto* parameter = processor.apvts.getParameter (assignment.substr (0, equals));

        if (equals == std::string::npos || parameter == nullptr)
        {
            std::fprintf (stderr, "unknown parameter: %s\n", argv[i]);
            return 2;
        }

        parameter->setValueNotifyingHost (parameter->convertTo0to1 (std::stof (assignment.substr (equals + 1))));
    }

    processor.prepareToPlay (sampleRate, blockSize);

    // One channel, as the standalone hands a mono input to processBlock.
    juce::AudioBuffer<float> buffer (1, blockSize);
    juce::MidiBuffer midi;
    std::vector<float> output;
    output.reserve (input.size());

    for (std::size_t start = 0; start < input.size(); start += static_cast<std::size_t> (blockSize))
    {
        const auto count = static_cast<int> (std::min<std::size_t> (static_cast<std::size_t> (blockSize), input.size() - start));

        buffer.setSize (1, count, false, false, true);
        buffer.copyFrom (0, 0, input.data() + start, count);
        midi.clear();

        processor.processBlock (buffer, midi);

        for (const auto metadata : midi)
        {
            const auto* data = metadata.getMessage().getRawData();
            std::printf ("%lld %d %d %d\n", static_cast<long long> (start) + metadata.samplePosition,
                         data[0], data[1], data[2]);
        }

        output.insert (output.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + count);
    }

    std::ofstream out (argv[4], std::ios::binary);
    out.write (reinterpret_cast<const char*> (output.data()), static_cast<std::streamsize> (output.size() * sizeof (float)));

    return 0;
}
