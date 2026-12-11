// SPDX-License-Identifier: AGPL-3.0-only
//
// No stuck notes through the plugin processor: every way a host can interrupt
// a sung note must end it with a note-off on the host's MIDI bus.

#include <doctest/doctest.h>

#include "PluginProcessor.h"
#include "alloc_counter.h"
#include "signals.h"

#include <algorithm>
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

TEST_CASE ("processing allocates nothing and stays inside the MIDI buffer hosts reserve")
{
    Rig rig;

    // Chords, bend, the monitor synth and pass-through, so every output path runs.
    for (const auto& [id, value] : { std::pair { "noteMode", 1.0f }, { "chordType", 1.0f },
                                     { "bendRangeSemitones", 12.0f }, { "monitorSynth", 1.0f },
                                     { "inputPassThrough", 1.0f } })
    {
        auto* parameter = rig.processor.apvts.getParameter (id);
        REQUIRE (parameter != nullptr);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    }

    rig.tone.assign (static_cast<std::size_t> (sampleRate * 10), 0.0f);
    const double notes[] = { 220.0, 261.63, 329.63, 392.0, 440.0, 523.25 };

    for (std::size_t offset = 0, i = 0; offset < rig.tone.size(); offset += 24000, ++i)
        test::addVoiceLike (rig.tone, static_cast<int> (offset), 24000, sampleRate, notes[i % 6], 0.3f);

    // JUCE's VST3 and AU wrappers, and the standalone, reserve 2048 bytes. The
    // buffer grows with realloc, which the allocation counter cannot see, so
    // check that no block needs more.
    constexpr int reserved = 2048;
    juce::MidiBuffer midi;
    midi.ensureSize (reserved);

    auto events = 0;
    auto largest = 0;
    auto process = [&]
    {
        for (int ch = 0; ch < 2; ++ch)
            rig.audio.copyFrom (ch, 0, rig.tone.data() + rig.position, blockSize);

        rig.position += blockSize;
        midi.clear();
        rig.processor.processBlock (rig.audio, midi);
        events += midi.getNumEvents();
        largest = std::max (largest, midi.data.size());
    };

    process();   // warm-up
    test::resetAllocationCount();

    while (rig.position + blockSize <= static_cast<int> (rig.tone.size()))
        process();

    CHECK (test::allocationCount() == 0);
    CHECK (events > 20);
    CHECK (largest <= reserved);
}

TEST_CASE ("the monitor synth is silent when switched back on after a note ended unheard")
{
    Rig rig;

    auto set = [&] (const char* id, float value)
    {
        auto* parameter = rig.processor.apvts.getParameter (id);
        REQUIRE (parameter != nullptr);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    };

    set ("inputPassThrough", 0.0f);
    set ("monitorSynth", 1.0f);
    rig.singUntilNoteOn();

    // Off while the note sounds; the voice then ends with nobody listening.
    set ("monitorSynth", 0.0f);

    for (int i = 0; i < 200; ++i)
        rig.block();

    set ("monitorSynth", 1.0f);
    rig.block();

    CHECK (rig.audio.getMagnitude (0, 0, blockSize) < 1.0e-4f);
}

TEST_CASE ("a mono input on a stereo output ignores the spare channel's garbage")
{
    for (const auto bypassed : { false, true })
    {
        Rig rig;

        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        REQUIRE (rig.processor.setBusesLayout (layout));

        auto ons = 0;

        // Hosts leave whatever was in memory in the channel that has no input.
        for (int i = 0; i < 40; ++i)
        {
            rig.audio.clear();

            for (int s = 0; s < blockSize; ++s)
            {
                rig.audio.setSample (0, s, rig.tone[static_cast<std::size_t> (i * blockSize + s)]);
                rig.audio.setSample (1, s, (s % 2 == 0) ? 0.9f : -0.9f);
            }

            juce::MidiBuffer midi;

            if (bypassed)
                rig.processor.processBlockBypassed (rig.audio, midi);
            else
                rig.processor.processBlock (rig.audio, midi);

            ons += count (midi).ons;

            REQUIRE (std::equal (rig.audio.getReadPointer (0), rig.audio.getReadPointer (0) + blockSize,
                                 rig.audio.getReadPointer (1)));
        }

        CAPTURE (bypassed);
        CHECK (ons == (bypassed ? 0 : 1));
    }
}

TEST_CASE ("state that is not Dubli's is ignored and the next save still works")
{
    DubliProcessor processor;

    auto* gain = processor.apvts.getParameter ("inputGainDb");
    REQUIRE (gain != nullptr);
    gain->setValueNotifyingHost (gain->convertTo0to1 (12.0f));

    juce::MemoryBlock foreign;
    juce::AudioProcessor::copyXmlToBinary (juce::XmlElement ("SomeOtherPlugin"), foreign);
    processor.setStateInformation (foreign.getData(), static_cast<int> (foreign.getSize()));

    const char garbage[] = "not a state at all";
    processor.setStateInformation (garbage, static_cast<int> (sizeof (garbage)));

    CHECK (gain->convertFrom0to1 (gain->getValue()) == doctest::Approx (12.0f));

    juce::MemoryBlock saved;
    processor.getStateInformation (saved);
    CHECK (saved.getSize() > 0);

    DubliProcessor restored;
    restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));

    auto* restoredGain = restored.apvts.getParameter ("inputGainDb");
    CHECK (restoredGain->convertFrom0to1 (restoredGain->getValue()) == doctest::Approx (12.0f));
}

TEST_CASE ("hosts show parameter values with their unit and a few decimals")
{
    DubliProcessor processor;

    const auto text = [&processor] (const char* id)
    {
        auto* parameter = processor.apvts.getParameter (id);
        REQUIRE (parameter != nullptr);
        return parameter->getText (parameter->getValue(), 0) + "|" + parameter->getLabel();
    };

    CHECK (text ("gateThresholdDb") == "-45.0|dB");
    CHECK (text ("hpfHz") == "70|Hz");
    CHECK (text ("sensitivity") == "0.60|");
    CHECK (text ("bendDeadZoneCents") == "8|cents");
    CHECK (text ("bendRangeSemitones") == "2|st");

    // A value typed into the host, unit and all, still reads back.
    auto* gate = processor.apvts.getParameter ("gateThresholdDb");
    CHECK (gate->convertFrom0to1 (gate->getValueForText ("-30 dB")) == doctest::Approx (-30.0f));
}

TEST_CASE ("a block larger than the host announced is processed whole")
{
    DubliProcessor processor;
    processor.setRateAndBufferSizeDetails (sampleRate, 64);
    processor.prepareToPlay (sampleRate, 64);

    std::vector<float> tone (4096);
    test::addVoiceLike (tone, 0, 4096, sampleRate, 220.0, 0.3f);

    juce::AudioBuffer<float> audio (2, 4096);
    juce::MidiBuffer midi;

    for (int ch = 0; ch < 2; ++ch)
        audio.copyFrom (ch, 0, tone.data(), 4096);

    processor.processBlock (audio, midi);

    CHECK (count (midi).ons == 1);
}

TEST_CASE ("the editor's size travels with the session")
{
    DubliProcessor processor;
    processor.editorWidth  = 1200;
    processor.editorHeight = 800;

    juce::MemoryBlock saved;
    processor.getStateInformation (saved);

    DubliProcessor restored;
    restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));

    CHECK (restored.editorWidth == 1200);
    CHECK (restored.editorHeight == 800);

    // A session saved before the size was kept opens at the default.
    juce::MemoryBlock older;
    juce::AudioProcessor::copyXmlToBinary (*processor.apvts.copyState().createXml(), older);
    restored.setStateInformation (older.getData(), static_cast<int> (older.getSize()));

    CHECK (restored.editorWidth == 0);
}
