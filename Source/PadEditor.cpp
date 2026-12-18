#include "PadEditor.h"

PadEditor::PadEditor (df::DrumEngine& engineToUse) : engine (engineToUse)
{
    title.setJustificationType (juce::Justification::centredLeft);
    title.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    addAndMakeVisible (title);

    addRow ("Volume",      &df::PadParams::volumeDb,   -24.0, 12.0, 0.1,  " dB", 0.0);
    addRow ("Pitch",       &df::PadParams::pitchSemis, -12.0, 12.0, 0.01, " st", 0.0);
    addRow ("Low 120 Hz",  &df::PadParams::lowDb,      -12.0, 12.0, 0.1,  " dB", 0.0);
    addRow ("Mid",         &df::PadParams::midDb,      -12.0, 12.0, 0.1,  " dB", 0.0);
    addRow ("Mid freq",    &df::PadParams::midFreq,    200.0, 8000.0, 1.0, " Hz", 1000.0);
    addRow ("High 6 kHz",  &df::PadParams::highDb,     -12.0, 12.0, 0.1,  " dB", 0.0);
    addRow ("Drive",       &df::PadParams::drive,      0.0, 1.0, 0.01, "", 0.0);
    addRow ("Compressor",  &df::PadParams::comp,       0.0, 1.0, 0.01, "", 0.0);
    addRow ("Reverb send", &df::PadParams::reverbSend, 0.0, 1.0, 0.01, "", 0.0);

    // the mid frequency slider is easier to use with a curve
    rows[4]->slider.setSkewFactorFromMidPoint (1500.0);

    setPad (0);
}

void PadEditor::addRow (const juce::String& name, std::atomic<float> df::PadParams::* member,
                        double low, double high, double step, const juce::String& suffix, double defaultValue)
{
    auto row = std::make_unique<Row>();
    row->member = member;
    row->defaultValue = defaultValue;

    row->label.setText (name, juce::dontSendNotification);
    row->label.setJustificationType (juce::Justification::centredLeft);

    row->slider.setSliderStyle (juce::Slider::LinearHorizontal);
    row->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 22);
    row->slider.setRange (low, high, step);
    row->slider.setTextValueSuffix (suffix);
    row->slider.setDoubleClickReturnValue (true, defaultValue);

    auto* r = row.get();

    row->slider.onValueChange = [this, r]
    {
        if (! updating)
            (engine.pads[(size_t) pad].*(r->member)).store ((float) r->slider.getValue());
    };

    addAndMakeVisible (row->label);
    addAndMakeVisible (row->slider);
    rows.push_back (std::move (row));
}

void PadEditor::setPad (int newPad)
{
    pad = juce::jlimit (0, (int) df::NumPads - 1, newPad);
    title.setText (juce::String (df::padInfo (pad).label) + " settings", juce::dontSendNotification);

    updating = true;

    for (auto& row : rows)
        row->slider.setValue ((double) (engine.pads[(size_t) pad].*(row->member)).load(), juce::dontSendNotification);

    updating = false;
}

void PadEditor::resized()
{
    auto area = getLocalBounds();
    title.setBounds (area.removeFromTop (30));
    area.removeFromTop (4);

    for (auto& row : rows)
    {
        auto line = area.removeFromTop (28);
        row->label.setBounds (line.removeFromLeft (96));
        row->slider.setBounds (line);
    }
}
