#pragma once

#include "Common.h"

namespace df
{
// One recorded hit
struct Layer
{
    juce::AudioBuffer<float> audio;   // 1 or 2 channels
    double sampleRate = 44100.0;
};

// All velocity layers for one pad, quietest first
struct PadSamples
{
    std::vector<std::unique_ptr<Layer>> layers;
};

struct Kit
{
    juce::String name;
    std::array<PadSamples, NumPads> pads;
};

namespace KitLoader
{
    // Folder that holds one sub-folder per kit
    juce::File getKitsFolder();

    // Built-in kit made from synthesized sounds, so the app works before any samples are added
    std::shared_ptr<Kit> makeBuiltInKit();

    // Loads a kit from a folder of audio files named like snare_01.wav, snare_02.wav, kick.wav.
    // 'report' gets a short summary of what was found.
    std::shared_ptr<Kit> loadFromFolder (const juce::File& folder, juce::String& report);
}
}
