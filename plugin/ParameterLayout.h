// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace dubli
{

/** Builds the plugin's parameters from the framework-free descriptor table, in
    the table's order, so parameter IDs stay stable for saved sessions. */
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace dubli
