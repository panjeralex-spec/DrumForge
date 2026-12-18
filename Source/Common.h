#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

namespace df
{
//==============================================================================
// Pads. New pads are added at the end so saved settings keep working.
enum PadId
{
    Kick = 0,
    Snare,
    Rim,
    Tom1,
    Tom2,
    Tom3,
    HiHat,          // closed hi-hat
    Crash,
    Ride,
    HiHatOpen,      // open hi-hat
    HiHatPedal,     // foot "chick" when the pedal is pressed
    RideBell,
    NumPads
};

struct PadInfo
{
    const char* fileName;   // sample files for this pad start with this name
    const char* label;
    int defaultNote;        // General MIDI starting point, fix it with Learn mode
};

inline const PadInfo& padInfo (int pad)
{
    static const PadInfo infos[NumPads] = {
        { "kick",  "Kick",   36 },
        { "snare", "Snare",  38 },
        { "rim",   "Rim",    37 },
        { "tom1",  "Tom 1",  48 },
        { "tom2",  "Tom 2",  45 },
        { "tom3",  "Tom 3",  43 },
        { "hihat", "Hi-hat", 42 },
        { "crash", "Crash",  49 },
        { "ride",  "Ride",   51 },
        { "hihatopen",  "Hat open",  46 },
        { "hihatpedal", "Hat pedal", 44 },
        { "ridebell",   "Ride bell", 53 },
    };
    return infos[juce::jlimit (0, (int) NumPads - 1, pad)];
}

//==============================================================================
// Per-pad sound settings. Written by the UI thread, read by the audio thread.
struct PadParams
{
    std::atomic<float> volumeDb   { 0.0f };    // -24 .. +12
    std::atomic<float> pitchSemis { 0.0f };    // -12 .. +12
    std::atomic<float> lowDb      { 0.0f };    // low shelf at 120 Hz
    std::atomic<float> midDb      { 0.0f };    // peak filter
    std::atomic<float> midFreq    { 1000.0f }; // 200 .. 8000 Hz
    std::atomic<float> highDb     { 0.0f };    // high shelf at 6 kHz
    std::atomic<float> drive      { 0.0f };    // 0 .. 1 saturation
    std::atomic<float> comp       { 0.0f };    // 0 .. 1 compressor amount
    std::atomic<float> reverbSend { 0.0f };    // 0 .. 1

    void reset()
    {
        volumeDb = 0.0f;  pitchSemis = 0.0f;  lowDb = 0.0f;  midDb = 0.0f;
        midFreq = 1000.0f;  highDb = 0.0f;  drive = 0.0f;  comp = 0.0f;  reverbSend = 0.0f;
    }
};

//==============================================================================
// Raw MIDI event passed between threads
struct MidiEvt
{
    juce::uint8 status = 0;
    juce::uint8 d1 = 0;
    juce::uint8 d2 = 0;
};

// Single producer, single consumer lock-free queue
template <typename T, int Capacity>
class SpscQueue
{
public:
    bool push (const T& value)
    {
        const int w = writeIndex.load (std::memory_order_relaxed);
        const int next = (w + 1) % Capacity;

        if (next == readIndex.load (std::memory_order_acquire))
            return false;   // full, drop the event

        items[(size_t) w] = value;
        writeIndex.store (next, std::memory_order_release);
        return true;
    }

    bool pop (T& value)
    {
        const int r = readIndex.load (std::memory_order_relaxed);

        if (r == writeIndex.load (std::memory_order_acquire))
            return false;   // empty

        value = items[(size_t) r];
        readIndex.store ((r + 1) % Capacity, std::memory_order_release);
        return true;
    }

private:
    std::array<T, (size_t) Capacity> items {};
    std::atomic<int> writeIndex { 0 };
    std::atomic<int> readIndex { 0 };
};

} // namespace df
