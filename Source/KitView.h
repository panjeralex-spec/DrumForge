#pragma once

#include "DrumEngine.h"

// Drum kit picture. Pads light up when hit, click a pad to select it.
class KitView : public juce::Component
{
public:
    explicit KitView (df::DrumEngine& engineToUse);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;

    void setSelectedPad (int pad);
    int getSelectedPad() const { return selectedPad; }

    // 'waitingPad' is the pad that is waiting for a hit in learn mode, or -1
    void setLearnState (bool isLearning, int waitingPad);

    // Call about 60 times a second. Pulls hit levels from the engine and fades them out.
    void tick();

    std::function<void (int pad)> onPadClicked;

private:
    juce::Rectangle<float> getPadBounds (int pad) const;
    int getPadAt (juce::Point<float> position) const;

    df::DrumEngine& engine;
    int selectedPad = 0;
    bool learning = false;
    int waiting = -1;
    std::array<float, df::NumPads> level {};
};
