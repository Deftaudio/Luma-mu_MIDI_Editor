#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// Lock-free single-producer / single-consumer queue of short MIDI messages
// (up to 3 bytes), safe to use from the audio thread on either side.
template <int Capacity>
class MidiFifo
{
public:
    // Returns false when full (the message is dropped).
    bool push (const juce::MidiMessage& m)
    {
        if (m.getRawDataSize() > 3 || m.isSysEx())
            return false;
        auto* d = m.getRawData();
        uint32_t packed = (uint32_t) d[0] | ((uint32_t) (m.getRawDataSize() > 1 ? d[1] : 0) << 8)
                        | ((uint32_t) (m.getRawDataSize() > 2 ? d[2] : 0) << 16) | ((uint32_t) m.getRawDataSize() << 24);
        return pushPacked (packed);
    }

    bool pushBytes (const uint8_t* data, int size)
    {
        if (size < 1 || size > 3)
            return false;
        uint32_t packed = (uint32_t) data[0] | ((uint32_t) (size > 1 ? data[1] : 0) << 8)
                        | ((uint32_t) (size > 2 ? data[2] : 0) << 16) | ((uint32_t) size << 24);
        return pushPacked (packed);
    }

    // Calls fn (const uint8_t* bytes, int size) for every queued message.
    template <typename Fn>
    void drain (Fn&& fn)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        auto visit = [&] (int start, int count)
        {
            for (int i = start; i < start + count; ++i)
            {
                const uint32_t p = buffer[(size_t) i];
                const uint8_t bytes[3] { (uint8_t) p, (uint8_t) (p >> 8), (uint8_t) (p >> 16) };
                fn (bytes, (int) (p >> 24));
            }
        };
        visit (scope.startIndex1, scope.blockSize1);
        visit (scope.startIndex2, scope.blockSize2);
    }

    void clear() { drain ([] (const uint8_t*, int) {}); }

private:
    bool pushPacked (uint32_t packed)
    {
        const auto scope = fifo.write (1);
        if (scope.blockSize1 + scope.blockSize2 == 0)
            return false;
        buffer[(size_t) (scope.blockSize1 ? scope.startIndex1 : scope.startIndex2)] = packed;
        return true;
    }

    juce::AbstractFifo fifo { Capacity };
    std::array<uint32_t, (size_t) Capacity> buffer {};
};
