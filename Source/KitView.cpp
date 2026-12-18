#include "KitView.h"

#include <algorithm>

namespace
{
    // Position and size as fractions of the drawing area (the area has a 1.4 : 1 shape)
    struct PadShape
    {
        float cx, cy, w, h;
        bool cymbal;
    };

    const PadShape shapes[df::NumPads] = {
        { 0.50f, 0.70f, 0.20f, 0.32f, false },   // Kick
        { 0.32f, 0.58f, 0.15f, 0.17f, false },   // Snare
        { 0.19f, 0.77f, 0.09f, 0.11f, false },   // Rim
        { 0.43f, 0.37f, 0.13f, 0.18f, false },   // Tom 1
        { 0.59f, 0.37f, 0.13f, 0.18f, false },   // Tom 2
        { 0.76f, 0.63f, 0.16f, 0.22f, false },   // Tom 3
        { 0.11f, 0.45f, 0.14f, 0.10f, true  },   // Hi-hat
        { 0.23f, 0.17f, 0.17f, 0.12f, true  },   // Crash
        { 0.80f, 0.21f, 0.19f, 0.13f, true  },   // Ride
        { 0.11f, 0.29f, 0.14f, 0.10f, true  },   // Hat open
        { 0.07f, 0.66f, 0.10f, 0.13f, false },   // Hat pedal
        { 0.87f, 0.31f, 0.10f, 0.08f, true  },   // Ride bell
    };

    constexpr float aspect = 1.4f;
}

KitView::KitView (df::DrumEngine& engineToUse) : engine (engineToUse) {}

juce::Rectangle<float> KitView::getPadBounds (int pad) const
{
    const auto area = getLocalBounds().toFloat().reduced (8.0f);
    const float canvasW = std::min (area.getWidth(), area.getHeight() * aspect);
    const float canvasH = canvasW / aspect;
    const float originX = area.getX() + (area.getWidth() - canvasW) * 0.5f;
    const float originY = area.getY() + (area.getHeight() - canvasH) * 0.5f;

    const auto& s = shapes[pad];
    const float w = s.w * canvasW;
    const float h = s.h * canvasH;

    return { originX + s.cx * canvasW - w * 0.5f,
             originY + s.cy * canvasH - h * 0.5f,
             w, h };
}

int KitView::getPadAt (juce::Point<float> position) const
{
    // later pads are drawn on top, so test them first
    for (int pad = df::NumPads - 1; pad >= 0; --pad)
    {
        const auto b = getPadBounds (pad);
        const float dx = (position.x - b.getCentreX()) / (b.getWidth() * 0.5f);
        const float dy = (position.y - b.getCentreY()) / (b.getHeight() * 0.5f);

        if (dx * dx + dy * dy <= 1.0f)
            return pad;
    }

    return -1;
}

void KitView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff12151a));

    for (int pad = 0; pad < df::NumPads; ++pad)
    {
        const auto b = getPadBounds (pad);
        const bool cymbal = shapes[pad].cymbal;

        const auto base = cymbal ? juce::Colour (0xff5a4f2a) : juce::Colour (0xff2f3947);
        g.setColour (base);
        g.fillEllipse (b);

        // hit glow
        if (level[(size_t) pad] > 0.0f)
        {
            g.setColour (juce::Colour (0xffff9a2e).withAlpha (juce::jlimit (0.0f, 1.0f, level[(size_t) pad])));
            g.fillEllipse (b);
        }

        // outline
        if (learning && waiting == pad)
        {
            g.setColour (juce::Colour (0xffff7a1a));
            g.drawEllipse (b, 4.0f);
        }
        else if (pad == selectedPad)
        {
            g.setColour (juce::Colours::white);
            g.drawEllipse (b, 3.0f);
        }
        else
        {
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawEllipse (b, 1.5f);
        }

        // label with the mapped note
        juce::String text = df::padInfo (pad).label;
        const auto notes = engine.getNotesForPad (pad);

        if (notes.size() > 0)
        {
            juce::StringArray noteText;

            for (int n : notes)
                noteText.add (juce::String (n));

            text << "\nnote " << noteText.joinIntoString (",");
        }
        else
        {
            text << "\nno note";
        }

        g.setColour (juce::Colours::white);
        g.setFont (13.0f);
        g.drawFittedText (text, b.toNearestInt().reduced (2), juce::Justification::centred, 2);
    }
}

void KitView::mouseDown (const juce::MouseEvent& e)
{
    const int pad = getPadAt (e.position);

    if (pad >= 0 && onPadClicked != nullptr)
        onPadClicked (pad);
}

void KitView::setSelectedPad (int pad)
{
    selectedPad = pad;
    repaint();
}

void KitView::setLearnState (bool isLearning, int waitingPad)
{
    learning = isLearning;
    waiting = waitingPad;
    repaint();
}

void KitView::tick()
{
    bool changed = false;

    for (int pad = 0; pad < df::NumPads; ++pad)
    {
        const float hit = engine.padFlash[(size_t) pad].exchange (0.0f);
        const float before = level[(size_t) pad];
        float now = std::max (hit, before * 0.86f);

        if (now < 0.02f)
            now = 0.0f;

        level[(size_t) pad] = now;

        if (now != before)
            changed = true;
    }

    if (changed)
        repaint();
}
