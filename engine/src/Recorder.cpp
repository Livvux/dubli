// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/Recorder.h"

#include <fstream>

namespace dubli
{

Recorder::Recorder (int queueCapacity)
    : queue (queueCapacity > 0 ? queueCapacity : 8192)
{
}

void Recorder::start (double newSampleRate)
{
    sampleRate = newSampleRate;
    dropped    = 0;
    origin     = -1;

    writer.clear();

    MidiEvent discarded;

    while (queue.pop (discarded))
    {
    }

    // Last, so the first events of the new take are not discarded above.
    recording = true;
}

void Recorder::stop() noexcept
{
    recording = false;
}

bool Recorder::record (const MidiEvent& event) noexcept
{
    if (! isRecording())
        return false;

    if (! queue.push (event))
    {
        dropped.fetch_add (1, std::memory_order_relaxed);
        return false;
    }

    return true;
}

int Recorder::drain()
{
    auto moved = 0;
    MidiEvent event;

    while (queue.pop (event))
    {
        if (origin < 0)
            origin = event.sampleIndex;

        event.sampleIndex -= origin;
        writer.addEvent (event);
        ++moved;
    }

    return moved;
}

std::vector<std::uint8_t> Recorder::build() const
{
    return writer.build (sampleRate);
}

bool Recorder::writeToFile (const std::string& path) const
{
    const auto bytes = build();

    std::ofstream file (path, std::ios::binary | std::ios::trunc);

    if (! file.is_open())
        return false;

    file.write (reinterpret_cast<const char*> (bytes.data()),
                static_cast<std::streamsize> (bytes.size()));

    return file.good();
}

} // namespace dubli
