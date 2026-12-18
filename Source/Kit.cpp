#include "Kit.h"

#include <algorithm>
#include <functional>

namespace df
{
namespace
{
    constexpr double synthRate = 44100.0;
    constexpr double twoPi = 6.283185307179586;

    // Builds a mono layer from a function of time. The function gets the sample index and time in seconds.
    std::unique_ptr<Layer> makeSynthLayer (double seconds, const std::function<float (int, double)>& fn)
    {
        auto layer = std::make_unique<Layer>();
        layer->sampleRate = synthRate;

        const int numSamples = (int) (seconds * synthRate);
        layer->audio.setSize (1, numSamples);
        auto* data = layer->audio.getWritePointer (0);

        for (int i = 0; i < numSamples; ++i)
            data[i] = fn (i, (double) i / synthRate);

        // short fade at the end so the sound never ends on a click
        const int fade = std::min (numSamples, (int) (0.005 * synthRate));

        for (int i = 0; i < fade; ++i)
            data[numSamples - 1 - i] *= (float) i / (float) fade;

        // normalise the peak
        const float peak = layer->audio.getMagnitude (0, numSamples);

        if (peak > 0.0001f)
            layer->audio.applyGain (0.9f / peak);

        return layer;
    }

    std::unique_ptr<Layer> synthKick()
    {
        double phase = 0.0;
        juce::Random rng (11);

        return makeSynthLayer (0.5, [=] (int, double t) mutable
        {
            const double freq = 48.0 + 110.0 * std::exp (-t * 38.0);
            phase += twoPi * freq / synthRate;
            const float body = (float) (std::sin (phase) * std::exp (-t * 9.0));
            const float click = (rng.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-t * 400.0) * 0.5f;
            return std::tanh (1.6f * (body + click));
        });
    }

    std::unique_ptr<Layer> synthSnare()
    {
        juce::Random rng (22);
        float prev = 0.0f;

        return makeSynthLayer (0.4, [=] (int, double t) mutable
        {
            const float tone = (float) (std::sin (twoPi * 190.0 * t) * 0.6 + std::sin (twoPi * 330.0 * t) * 0.3)
                               * (float) std::exp (-t * 24.0);
            const float n = rng.nextFloat() * 2.0f - 1.0f;
            const float hp = n - prev * 0.6f;   // simple high-pass, brighter noise
            prev = n;
            return tone * 0.7f + hp * (float) std::exp (-t * 17.0);
        });
    }

    std::unique_ptr<Layer> synthRim()
    {
        juce::Random rng (33);

        return makeSynthLayer (0.12, [=] (int, double t) mutable
        {
            const float tone = (float) std::sin (twoPi * 1750.0 * t) * (float) std::exp (-t * 170.0);
            const float n = (rng.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-t * 320.0);
            return tone + n * 0.6f;
        });
    }

    std::unique_ptr<Layer> synthTom (double baseFreq)
    {
        double phase = 0.0;
        juce::Random rng (44);

        return makeSynthLayer (0.6, [=] (int, double t) mutable
        {
            const double freq = baseFreq * (1.0 + 0.5 * std::exp (-t * 22.0));
            phase += twoPi * freq / synthRate;
            const float body = (float) (std::sin (phase) * std::exp (-t * 7.5));
            const float click = (rng.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-t * 300.0) * 0.25f;
            return body + click;
        });
    }

    std::unique_ptr<Layer> synthHat (double seconds, double decay)
    {
        juce::Random rng (55);
        float prev1 = 0.0f, prev2 = 0.0f;

        return makeSynthLayer (seconds, [=] (int, double t) mutable
        {
            const float n = rng.nextFloat() * 2.0f - 1.0f;
            const float hp = n - 2.0f * prev1 + prev2;   // second order difference, strong high-pass
            prev2 = prev1;
            prev1 = n;
            return hp * (float) std::exp (-t * decay);
        });
    }

    std::unique_ptr<Layer> synthCymbal (double seconds, double decay, double partialScale)
    {
        juce::Random rng (66);
        float prev1 = 0.0f, prev2 = 0.0f;

        return makeSynthLayer (seconds, [=] (int, double t) mutable
        {
            const float n = rng.nextFloat() * 2.0f - 1.0f;
            const float hp = n - 1.8f * prev1 + 0.8f * prev2;
            prev2 = prev1;
            prev1 = n;

            const float metal = (float) (std::sin (twoPi * 3100.0 * t) + std::sin (twoPi * 4650.0 * t)
                                         + std::sin (twoPi * 6020.0 * t)) * (float) partialScale;

            return (hp * 0.6f + metal * 0.15f) * (float) std::exp (-t * decay);
        });
    }

    std::unique_ptr<Layer> synthPedalChick()
    {
        juce::Random rng (77);

        return makeSynthLayer (0.1, [=] (int, double t) mutable
        {
            const float thud = (float) std::sin (twoPi * 130.0 * t) * (float) std::exp (-t * 60.0);
            const float n = (rng.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-t * 90.0);
            return thud * 0.8f + n * 0.5f;
        });
    }

    std::unique_ptr<Layer> synthBell()
    {
        return makeSynthLayer (1.4, [=] (int, double t)
        {
            const float tone = (float) (std::sin (twoPi * 2350.0 * t) + 0.7 * std::sin (twoPi * 3520.0 * t)
                                        + 0.5 * std::sin (twoPi * 5190.0 * t));
            return tone * (float) std::exp (-t * 4.2);
        });
    }

    bool nameMatchesPad (const juce::File& file, const juce::String& padName)
    {
        const auto name = file.getFileNameWithoutExtension().toLowerCase();
        return name == padName || name.startsWith (padName + "_") || name.startsWith (padName + "-");
    }
}

//==============================================================================
juce::File KitLoader::getKitsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("DrumForge")
               .getChildFile ("Kits");
}

std::shared_ptr<Kit> KitLoader::makeBuiltInKit()
{
    auto kit = std::make_shared<Kit>();
    kit->name = "Built-in synth kit";

    kit->pads[Kick].layers.push_back (synthKick());
    kit->pads[Snare].layers.push_back (synthSnare());
    kit->pads[Rim].layers.push_back (synthRim());
    kit->pads[Tom1].layers.push_back (synthTom (190.0));
    kit->pads[Tom2].layers.push_back (synthTom (145.0));
    kit->pads[Tom3].layers.push_back (synthTom (105.0));
    kit->pads[HiHat].layers.push_back (synthHat (0.22, 40.0));
    kit->pads[Crash].layers.push_back (synthCymbal (2.2, 2.4, 0.5));
    kit->pads[Ride].layers.push_back (synthCymbal (1.6, 3.2, 0.9));
    kit->pads[HiHatOpen].layers.push_back (synthHat (1.1, 4.5));
    kit->pads[HiHatPedal].layers.push_back (synthPedalChick());
    kit->pads[RideBell].layers.push_back (synthBell());

    return kit;
}

std::shared_ptr<Kit> KitLoader::loadFromFolder (const juce::File& folder, juce::String& report)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    auto kit = std::make_shared<Kit>();
    kit->name = folder.getFileName();

    juce::Array<juce::File> allFiles;
    folder.findChildFiles (allFiles, juce::File::findFiles, false, "*");

    std::sort (allFiles.begin(), allFiles.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFileName().compareNatural (b.getFileName()) < 0;
    });

    int padsWithSound = 0;
    juce::StringArray missing;

    for (int pad = 0; pad < NumPads; ++pad)
    {
        const juce::String padName (padInfo (pad).fileName);

        for (const auto& file : allFiles)
        {
            if (! nameMatchesPad (file, padName))
                continue;

            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

            if (reader == nullptr || reader->lengthInSamples <= 0)
                continue;

            // cap at 12 seconds so a long file can't use huge amounts of memory
            const auto maxLength = (juce::int64) (reader->sampleRate * 12.0);
            const int length = (int) std::min (reader->lengthInSamples, maxLength);
            const int channels = reader->numChannels >= 2 ? 2 : 1;

            auto layer = std::make_unique<Layer>();
            layer->sampleRate = reader->sampleRate;
            layer->audio.setSize (channels, length);
            reader->read (&layer->audio, 0, length, 0, true, channels > 1);

            kit->pads[(size_t) pad].layers.push_back (std::move (layer));
        }

        if (! kit->pads[(size_t) pad].layers.empty())
            ++padsWithSound;
        else
            missing.add (padInfo (pad).label);
    }

    report = juce::String (padsWithSound) + " of " + juce::String ((int) NumPads) + " pads have samples.";

    if (missing.size() > 0)
        report << " No files for: " << missing.joinIntoString (", ") << ".";

    return kit;
}

} // namespace df
