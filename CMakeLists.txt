#pragma once

#include "DrumEngine.h"

// Sliders for the selected pad: volume, pitch, EQ, drive, compressor, reverb send
class PadEditor : public juce::Component
{
public:
    explicit PadEditor (df::DrumEngine& engineToUse);

    void setPad (int pad);
    void resized() override;

private:
    struct Row
    {
        juce::Label label;
        juce::Slider slider;
        std::atomic<float> df::PadParams::* member = nullptr;
        double defaultValue = 0.0;
    };

    void addRow (const juce::String& name, std::atomic<float> df::PadParams::* member,
                 double low, double high, double step, const juce::String& suffix, double defaultValue);

    df::DrumEngine& engine;
    int pad = 0;
    bool updating = false;
    juce::Label title;
    std::vector<std::unique_ptr<Row>> rows;
};
