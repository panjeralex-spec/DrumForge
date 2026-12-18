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
    void updateHatLabel();
    juce::String describeChokeRule (int type, int data1) const;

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
    juce::TextButton hatLearnButton { "Learn hi-hat pedal" };
    juce::TextButton invertButton { "Invert pedal" };
    juce::TextButton chokeLearnButton { "Learn choke" };
    juce::TextButton chokeClearButton { "Clear chokes" };

    juce::Label infoLabel;
    juce::Label audioLabel;
    juce::Label hatLabel;
    juce::Label masterTitle;
    std::vector<std::unique_ptr<MasterRow>> masterRows;
    juce::TextEditor logBox;

    juce::Array<juce::File> kitFolders;
    juce::String currentKitName = "Built-in synth kit";

    bool learning = false;
    int learnWaitingPad = -1;
    bool hatLearnWaiting = false;
    int chokeWaitingPad = -1;
    juce::String lastHatText;
    int tickCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
