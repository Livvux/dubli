// SPDX-License-Identifier: AGPL-3.0-only
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <juce_events/juce_events.h>

int main (int argc, char** argv)
{
    // The processor's parameters and the preset store expect JUCE to be up.
    const juce::ScopedJuceInitialiser_GUI juce;

    doctest::Context context (argc, argv);
    return context.run();
}
