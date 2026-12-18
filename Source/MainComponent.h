#pragma once

#include "DrumEngine.h"
#include "KitView.h"
#include "PadEditor.h"

class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct MasterRow
    {
        juce::Label label;
        juce::Slider slider;
    };

    void timerCallback() override;

    void scanKits();
    void loadSelectedKit();
    void openAudioSettings();
    void setLearning (bool shouldLearn);
    void padClicked (int pad);

    void appendLog (const juce::String& line);
    juce::String describeEvent (const df::MidiEvt& e) const;
    void updateAudioLabel();

    juce::File getSettingsFile() const;
    std::unique_ptr<juce::XmlElement> loadSettings();   // returns the saved audio device state, if any
    void saveSettings();
    void addMasterRow (const juce::String& name, double low, double high, double step,
                       const juce::String& suffix, double value, std::function<void (float)> setter);

    df::DrumEngine engine;
    juce::AudioDeviceManager deviceManager;
    juce::AudioSourcePlayer player;

    KitView kitView { engine };
    PadEditor padEditor { engine };

    juce::ComboBox kitBox;
    juce::TextButton rescanButton { "Rescan kits" };
    juce::TextButton folderButton { "Open kits folder" };
    juce::TextButton audioButton { "Audio / MIDI settings" };
    juce::TextButton learnButton { "Learn" };
    juce::TextButton resetNotesButton { "Reset notes" };

    juce::Label infoLabel;
    juce::Label audioLabel;
    juce::Label masterTitle;
    std::vector<std::unique_ptr<MasterRow>> masterRows;
    juce::TextEditor logBox;

    juce::Array<juce::File> kitFolders;
    juce::String currentKitName = "Built-in synth kit";

    bool learning = false;
    int learnWaitingPad = -1;
    int tickCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
