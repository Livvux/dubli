// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace dubli
{

/** Everything the interface needs to know about the shell around the engine.

    The standalone fills this in from the device manager; the plugin leaves the
    device fields empty and sets standalone to false, which is how the interface
    knows to show "set by the DAW" instead of pickers. */
struct ShellState
{
    bool standalone = false;

    std::vector<std::string> inputDevices;
    std::vector<std::string> outputDevices;
    std::vector<std::string> inputChannels;
    std::vector<int>         activeInputChannels;
    std::vector<double>      sampleRates;
    std::vector<int>         bufferSizes;

    std::string inputDevice;
    std::string outputDevice;
    double      sampleRate = 0.0;
    int         bufferSize = 0;
    int         inputLatencySamples  = 0;
    int         outputLatencySamples = 0;

    /** name, identifier */
    std::vector<std::pair<std::string, std::string>> midiOutputs;
    std::string midiOutput;

    std::vector<std::string> presets;
    std::string currentPreset;
    bool recording = false;

    std::vector<int> scalePitchClasses;

    /** False until the standalone input has been calibrated once, which opens
        the calibration on first launch. The plugin's input belongs to the DAW,
        so it never asks by itself. */
    bool calibrated = true;
};

/** A command from the interface. Loose on purpose: it arrives as JSON. */
struct ShellCommand
{
    std::string     type;
    std::string     text;
    std::vector<int> channels;
    double          number = 0.0;
};

} // namespace dubli
