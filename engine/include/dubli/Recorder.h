// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/SmfWriter.h"
#include "dubli/SpscQueue.h"
#include "dubli/Types.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace dubli
{

/** Captures a take of MIDI events and writes it to a Standard MIDI File.

    The audio thread calls record(), which only pushes into a lock-free queue.
    The message thread calls drain() to move queued events into the writer, and
    writeToFile() when the take is finished. Recording belongs to the standalone
    app; in the plugin the DAW records the MIDI instead. */
class Recorder
{
public:
    explicit Recorder (int queueCapacity = 8192);

    /** Starts a new take, discarding anything still queued. */
    void start (double sampleRate);

    void stop() noexcept;
    bool isRecording() const noexcept { return recording.load (std::memory_order_relaxed); }

    /** Audio thread. Returns false when the queue is full. */
    bool record (const MidiEvent& event) noexcept;

    /** Message thread. Moves queued events into the writer and returns how many
        were moved. The take starts at its first event, not when the device did. */
    int drain();

    /** Message thread. The take as a MIDI file. */
    std::vector<std::uint8_t> build() const;

    /** Message thread. Returns false when the file could not be written. */
    bool writeToFile (const std::string& path) const;

    std::size_t getEventCount() const noexcept { return writer.getEventCount(); }
    int getDroppedCount() const noexcept { return dropped.load (std::memory_order_relaxed); }

private:
    SpscQueue<MidiEvent> queue;
    SmfWriter writer;

    double sampleRate = 48000.0;
    std::int64_t origin = -1;   ///< sample position of the take's first event
    // Both are shared between the audio and the message thread.
    std::atomic<bool> recording { false };
    std::atomic<int>  dropped   { 0 };
};

} // namespace dubli
