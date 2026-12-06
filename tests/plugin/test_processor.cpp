// SPDX-License-Identifier: AGPL-3.0-only
//
// No stuck notes through the plugin processor: every way a host can interrupt
// a sung note must end it with a note-off on the host's MIDI bus.

#include <doctest/doctest.h>

#include "PluginProcessor.h"
#include "signals.h"

#include <thread>
#include <vector>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int    blockSize  = 256;

struct FakePlayHead : juce::AudioPlayHead
{
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        return info;
    }
};

struct Counts
{
    int ons = 0;
    int offs = 0;
};

Counts count (const juce::MidiBuffer& midi)
{
    Counts counts;

    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        counts.ons  += message.isNoteOn() ? 1 : 0;
        counts.offs += message.isNoteOff() ? 1 : 0;
    }

    return counts;
}

/** A processor with a note sounding. */
struct Rig
{
    DubliProcessor processor;
    FakePlayHead playHead;
    juce::AudioBuffer<float> audio { 2, blockSize };
    std::vector<float> tone = std::vector<float> (24000);
    int position = 0;

    Rig()
    {
        processor.setPlayHead (&playHead);
        processor.setRateAndBufferSizeDetails (sampleRate, blockSize);
        processor.prepareToPlay (sampleRate, blockSize);
        test::addVoiceLike (tone, 0, 24000, sampleRate, 220.0, 0.3f);
    }

    /** Feeds the next block of the tone, or silence once it has run out. */
    juce::MidiBuffer block (bool bypassed = false)
    {
        audio.clear();

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize && position + i < static_cast<int> (tone.size()); ++i)
                audio.setSample (ch, i, tone[static_cast<std::size_t> (position + i)]);

        position += blockSize;

        juce::MidiBuffer midi;

        if (bypassed)
            processor.processBlockBypassed (audio, midi);
        else
            processor.processBlock (audio, midi);

        return midi;
    }

    void singUntilNoteOn()
    {
        auto ons = 0;

        for (int i = 0; i < 40 && ons == 0; ++i)
            ons += count (block()).ons;

        REQUIRE (ons == 1);
    }
};
} // namespace

TEST_CASE ("stopping the transport ends a held note in that block")
{
    Rig rig;
    rig.singUntilNoteOn();

    rig.playHead.playing = false;
    const auto counts = count (rig.block());

    CHECK (counts.offs == 1);
}

TEST_CASE ("bypass ends a held note in the first bypassed block")
{
    Rig rig;
    rig.singUntilNoteOn();

    CHECK (count (rig.block (true)).offs == 1);
}

TEST_CASE ("restoring state from another thread ends a held note in the next block")
{
    Rig rig;
    rig.singUntilNoteOn();

    juce::MemoryBlock state;
    rig.processor.getStateInformation (state);

    std::thread hostThread ([&] { rig.processor.setStateInformation (state.getData(), static_cast<int> (state.getSize())); });
    hostThread.join();

    CHECK (count (rig.block()).offs == 1);
}

TEST_CASE ("release and re-prepare end a held note in the first block afterwards")
{
    Rig rig;
    rig.singUntilNoteOn();

    rig.processor.releaseResources();
    rig.processor.prepareToPlay (sampleRate, blockSize);

    CHECK (count (rig.block()).offs == 1);
}
