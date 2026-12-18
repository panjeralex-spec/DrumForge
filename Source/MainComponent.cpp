#include "MainComponent.h"

#include <algorithm>

MainComponent::MainComponent()
{
    // top bar
    addAndMakeVisible (kitBox);
    addAndMakeVisible (rescanButton);
    addAndMakeVisible (folderButton);
    addAndMakeVisible (audioButton);
    addAndMakeVisible (learnButton);
    addAndMakeVisible (resetNotesButton);

    learnButton.setClickingTogglesState (true);
    learnButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff7a1a));

    kitBox.onChange = [this] { loadSelectedKit(); saveSettings(); };
    rescanButton.onClick = [this] { scanKits(); };
    folderButton.onClick = [this]
    {
        auto folder = df::KitLoader::getKitsFolder();
        folder.createDirectory();
        folder.revealToUser();
    };
    audioButton.onClick = [this] { openAudioSettings(); };
    learnButton.onClick = [this] { setLearning (learnButton.getToggleState()); };
    resetNotesButton.onClick = [this]
    {
        engine.resetNoteMap();
        kitView.repaint();
        appendLog ("Notes reset to General MIDI defaults.");
        saveSettings();
    };

    // hi-hat pedal and choke
    addAndMakeVisible (hatLearnButton);
    addAndMakeVisible (invertButton);
    addAndMakeVisible (chokeLearnButton);
    addAndMakeVisible (chokeClearButton);

    invertButton.setClickingTogglesState (true);
    invertButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a7bd5));

    hatLearnButton.onClick = [this]
    {
        engine.learnHatCc.store (true);
        hatLearnWaiting = true;
        infoLabel.setText ("Move the hi-hat pedal up and down now.", juce::dontSendNotification);
    };

    invertButton.onClick = [this]
    {
        engine.hatInvert.store (invertButton.getToggleState());
        saveSettings();
    };

    chokeLearnButton.onClick = [this]
    {
        const int pad = kitView.getSelectedPad();
        chokeWaitingPad = pad;
        engine.setLearnChokePad (pad);
        infoLabel.setText (juce::String ("Now grab the ") + df::padInfo (pad).label
                               + " cymbal on your kit to choke it. The first control message it sends is learned.",
                           juce::dontSendNotification);
    };

    chokeClearButton.onClick = [this]
    {
        engine.clearChokeRules();
        chokeWaitingPad = -1;
        engine.setLearnChokePad (-1);
        appendLog ("All choke rules cleared.");
        saveSettings();
    };

    // record and replay
    addAndMakeVisible (recordButton);
    addAndMakeVisible (playButton);
    addAndMakeVisible (stopButton);
    addAndMakeVisible (loadTakeButton);
    addAndMakeVisible (takesFolderButton);
    addAndMakeVisible (wavButton);
    addAndMakeVisible (clickButton);
    addAndMakeVisible (bpmLabel);
    addAndMakeVisible (bpmSlider);
    addAndMakeVisible (takeLabel);

    recordButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd23b3b));
    playButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2f9e5b));

    wavButton.setClickingTogglesState (true);
    wavButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a7bd5));
    clickButton.setClickingTogglesState (true);
    clickButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a7bd5));

    bpmLabel.setText ("BPM", juce::dontSendNotification);
    bpmLabel.setJustificationType (juce::Justification::centredRight);
    bpmSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 22);
    bpmSlider.setRange (40.0, 240.0, 1.0);

    takeLabel.setJustificationType (juce::Justification::centredLeft);

    recordButton.onClick = [this] { startRecording(); };
    playButton.onClick = [this] { startPlayback(); };
    stopButton.onClick = [this] { engine.requestStop(); };
    loadTakeButton.onClick = [this] { loadTakeDialog(); };
    takesFolderButton.onClick = []
    {
        auto folder = df::getTakesFolder();
        folder.createDirectory();
        folder.revealToUser();
    };
    clickButton.onClick = [this]
    {
        engine.metronomeOn.store (clickButton.getToggleState());
        saveSettings();
    };
    wavButton.onClick = [this] { saveSettings(); };
    bpmSlider.onValueChange = [this] { engine.bpm.store ((float) bpmSlider.getValue()); };

    infoLabel.setJustificationType (juce::Justification::centredLeft);
    audioLabel.setJustificationType (juce::Justification::centredRight);
    hatLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (infoLabel);
    addAndMakeVisible (audioLabel);
    addAndMakeVisible (hatLabel);

    // kit picture and pad editor
    addAndMakeVisible (kitView);
    addAndMakeVisible (padEditor);
    kitView.onPadClicked = [this] (int pad) { padClicked (pad); };

    // master section
    masterTitle.setText ("Master", juce::dontSendNotification);
    masterTitle.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    addAndMakeVisible (masterTitle);

    // MIDI log
    logBox.setMultiLine (true, false);
    logBox.setReadOnly (true);
    logBox.setScrollbarsShown (true);
    logBox.setCaretVisible (false);
    addAndMakeVisible (logBox);

    // saved settings (pad sliders, notes, master values) and the saved audio device state
    const bool firstRun = ! getSettingsFile().existsAsFile();
    auto deviceState = loadSettings();
    invertButton.setToggleState (engine.hatInvert.load(), juce::dontSendNotification);
    clickButton.setToggleState (engine.metronomeOn.load(), juce::dontSendNotification);
    bpmSlider.setValue (engine.bpm.load(), juce::dontSendNotification);

    addMasterRow ("Volume", -24.0, 6.0, 0.1, " dB", engine.masterDb.load(),
                  [this] (float v) { engine.masterDb.store (v); });
    addMasterRow ("Velocity curve", 0.4, 2.0, 0.01, "", engine.velocityCurve.load(),
                  [this] (float v) { engine.velocityCurve.store (v); });
    addMasterRow ("Reverb room", 0.0, 1.0, 0.01, "", engine.reverbRoom.load(),
                  [this] (float v) { engine.reverbRoom.store (v); });
    addMasterRow ("Reverb level", 0.0, 1.0, 0.01, "", engine.reverbReturn.load(),
                  [this] (float v) { engine.reverbReturn.store (v); });

    padEditor.setPad (0);
    kitView.setSelectedPad (0);

    // kit
    scanKits();

    // audio and MIDI
    const auto error = deviceManager.initialise (0, 2, deviceState.get(), true);

    if (error.isNotEmpty())
        appendLog ("Audio device problem: " + error);

    if (firstRun)
        for (const auto& device : juce::MidiInput::getAvailableDevices())
            deviceManager.setMidiInputDeviceEnabled (device.identifier, true);

    deviceManager.addAudioCallback (&player);
    player.setSource (&engine);
    deviceManager.addMidiInputDeviceCallback ({}, &engine);

    updateAudioLabel();

    if (juce::MidiInput::getAvailableDevices().isEmpty())
        appendLog ("No MIDI input found. Plug in the kit with the USB cable, then open Audio / MIDI settings.");

    updateHatLabel();

    setSize (1120, 800);
    startTimerHz (60);
}

MainComponent::~MainComponent()
{
    stopTimer();
    saveSettings();

    deviceManager.removeMidiInputDeviceCallback ({}, &engine);
    deviceManager.removeAudioCallback (&player);
    player.setSource (nullptr);
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0d1014));
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (10);

    auto top = area.removeFromTop (32);
    kitBox.setBounds (top.removeFromLeft (230));
    top.removeFromLeft (6);
    rescanButton.setBounds (top.removeFromLeft (100));
    top.removeFromLeft (6);
    folderButton.setBounds (top.removeFromLeft (120));
    top.removeFromLeft (6);
    audioButton.setBounds (top.removeFromLeft (160));
    top.removeFromLeft (6);
    learnButton.setBounds (top.removeFromLeft (80));
    top.removeFromLeft (6);
    resetNotesButton.setBounds (top.removeFromLeft (100));

    area.removeFromTop (6);
    auto second = area.removeFromTop (32);
    hatLearnButton.setBounds (second.removeFromLeft (150));
    second.removeFromLeft (6);
    invertButton.setBounds (second.removeFromLeft (110));
    second.removeFromLeft (16);
    chokeLearnButton.setBounds (second.removeFromLeft (120));
    second.removeFromLeft (6);
    chokeClearButton.setBounds (second.removeFromLeft (120));

    area.removeFromTop (6);
    auto third = area.removeFromTop (32);
    recordButton.setBounds (third.removeFromLeft (90));
    third.removeFromLeft (6);
    playButton.setBounds (third.removeFromLeft (80));
    third.removeFromLeft (6);
    stopButton.setBounds (third.removeFromLeft (80));
    third.removeFromLeft (16);
    loadTakeButton.setBounds (third.removeFromLeft (110));
    third.removeFromLeft (6);
    takesFolderButton.setBounds (third.removeFromLeft (150));
    third.removeFromLeft (16);
    wavButton.setBounds (third.removeFromLeft (100));
    third.removeFromLeft (6);
    clickButton.setBounds (third.removeFromLeft (80));
    third.removeFromLeft (10);
    bpmLabel.setBounds (third.removeFromLeft (40));
    bpmSlider.setBounds (third.removeFromLeft (260));

    area.removeFromTop (4);
    auto info = area.removeFromTop (24);
    infoLabel.setBounds (info.removeFromLeft (info.getWidth() / 2));
    audioLabel.setBounds (info);
    hatLabel.setBounds (area.removeFromTop (22));
    takeLabel.setBounds (area.removeFromTop (22));

    area.removeFromBottom (0);
    logBox.setBounds (area.removeFromBottom (150));
    area.removeFromBottom (6);

    auto right = area.removeFromRight (juce::jmax (330, (int) (area.getWidth() * 0.42f)));
    area.removeFromRight (8);
    kitView.setBounds (area);

    auto masterArea = right.removeFromBottom (30 + 4 * 28);
    padEditor.setBounds (right);

    masterTitle.setBounds (masterArea.removeFromTop (30));

    for (auto& row : masterRows)
    {
        auto line = masterArea.removeFromTop (28);
        row->label.setBounds (line.removeFromLeft (96));
        row->slider.setBounds (line);
    }
}

//==============================================================================
void MainComponent::addMasterRow (const juce::String& name, double low, double high, double step,
                                  const juce::String& suffix, double value, std::function<void (float)> setter)
{
    auto row = std::make_unique<MasterRow>();

    row->label.setText (name, juce::dontSendNotification);
    row->label.setJustificationType (juce::Justification::centredLeft);

    row->slider.setSliderStyle (juce::Slider::LinearHorizontal);
    row->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 22);
    row->slider.setRange (low, high, step);
    row->slider.setTextValueSuffix (suffix);
    row->slider.setValue (value, juce::dontSendNotification);
    row->slider.onValueChange = [s = &row->slider, setter]
    {
        setter ((float) s->getValue());
    };

    addAndMakeVisible (row->label);
    addAndMakeVisible (row->slider);
    masterRows.push_back (std::move (row));
}

//==============================================================================
void MainComponent::scanKits()
{
    kitBox.clear (juce::dontSendNotification);
    kitFolders.clear();

    kitBox.addItem ("Built-in synth kit", 1);

    auto kitsFolder = df::KitLoader::getKitsFolder();
    kitsFolder.createDirectory();

    juce::Array<juce::File> folders;
    kitsFolder.findChildFiles (folders, juce::File::findDirectories, false);

    std::sort (folders.begin(), folders.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFileName().compareNatural (b.getFileName()) < 0;
    });

    int id = 2;

    for (const auto& folder : folders)
    {
        kitBox.addItem (folder.getFileName(), id++);
        kitFolders.add (folder);
    }

    // pick the kit that was selected last time, otherwise the built-in kit
    int selectId = 1;

    for (int i = 0; i < kitBox.getNumItems(); ++i)
        if (kitBox.getItemText (i) == currentKitName)
            selectId = kitBox.getItemId (i);

    kitBox.setSelectedId (selectId, juce::dontSendNotification);
    loadSelectedKit();
}

void MainComponent::loadSelectedKit()
{
    const int id = kitBox.getSelectedId();

    if (id >= 2 && (id - 2) < kitFolders.size())
    {
        juce::String report;
        auto kit = df::KitLoader::loadFromFolder (kitFolders[id - 2], report);
        engine.setKit (kit);
        currentKitName = kitBox.getText();
        infoLabel.setText (currentKitName + ": " + report, juce::dontSendNotification);
    }
    else
    {
        engine.setKit (df::KitLoader::makeBuiltInKit());
        currentKitName = "Built-in synth kit";
        infoLabel.setText ("Built-in synth kit. Put sample folders in the kits folder to add more.",
                           juce::dontSendNotification);
    }
}

void MainComponent::openAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (deviceManager, 0, 0, 0, 2, true, false, true, false);
    selector->setSize (540, 560);

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (selector);
    options.dialogTitle = "Audio and MIDI settings";
    options.componentToCentreAround = this;
    options.dialogBackgroundColour = juce::Colour (0xff1a1d22);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.launchAsync();
}

void MainComponent::setLearning (bool shouldLearn)
{
    learning = shouldLearn;
    learnWaitingPad = -1;
    engine.setLearnPad (-1);
    kitView.setLearnState (learning, -1);

    if (learning)
        infoLabel.setText ("Learn mode: click a pad on screen, then hit the matching pad on your kit.",
                           juce::dontSendNotification);
    else
        infoLabel.setText (currentKitName, juce::dontSendNotification);
}

void MainComponent::padClicked (int pad)
{
    kitView.setSelectedPad (pad);
    padEditor.setPad (pad);

    if (learning)
    {
        learnWaitingPad = pad;
        engine.setLearnPad (pad);
        kitView.setLearnState (true, pad);
        infoLabel.setText (juce::String ("Now hit the pad for ") + df::padInfo (pad).label + " on your kit.",
                           juce::dontSendNotification);
    }
    else
    {
        engine.hitPadFromUi (pad, 100);
    }
}

//==============================================================================
juce::String MainComponent::describeEvent (const df::MidiEvt& e) const
{
    const int type = e.status & 0xF0;
    const int channel = (e.status & 0x0F) + 1;
    const int d1 = e.d1;
    const int d2 = e.d2;
    const juce::String ch = "ch " + juce::String (channel) + "  ";

    switch (type)
    {
        case 0x90:
        {
            if (d2 == 0)
                return ch + "note off  " + juce::String (d1);

            const int pad = engine.getPadForNote (d1);
            const juce::String padText = pad >= 0 ? juce::String (df::padInfo (pad).label) : juce::String ("not mapped");
            return ch + "note on   " + juce::String (d1) + "  velocity " + juce::String (d2) + "  (" + padText + ")";
        }

        case 0x80:  return ch + "note off  " + juce::String (d1);
        case 0xA0:  return ch + "poly aftertouch  note " + juce::String (d1) + " = " + juce::String (d2);
        case 0xB0:
        {
            const juce::String note = d1 == engine.hatCc.load() ? "  (hi-hat pedal)" : juce::String();
            return ch + "control change " + juce::String (d1) + " = " + juce::String (d2) + note;
        }

        case 0xC0:  return ch + "program change " + juce::String (d1);
        case 0xD0:  return ch + "channel aftertouch = " + juce::String (d1);
        case 0xE0:  return ch + "pitch bend " + juce::String (d2 * 128 + d1);
        default:    return "other message, status 0x" + juce::String::toHexString ((int) e.status);
    }
}

void MainComponent::appendLog (const juce::String& line)
{
    if (logBox.getTotalNumChars() > 20000)
        logBox.setText (logBox.getText().substring (10000), false);

    logBox.moveCaretToEnd();
    logBox.insertTextAtCaret (line + "\n");
}

void MainComponent::updateAudioLabel()
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        const double rate = device->getCurrentSampleRate();
        const int buffer = device->getCurrentBufferSizeSamples();
        const int outLatency = device->getOutputLatencyInSamples();
        const double ms = rate > 0.0 ? 1000.0 * (double) (buffer + outLatency) / rate : 0.0;

        audioLabel.setText (device->getTypeName() + ": " + device->getName() + ", "
                                + juce::String ((int) rate) + " Hz, buffer " + juce::String (buffer)
                                + " samples, about " + juce::String (ms, 1) + " ms",
                            juce::dontSendNotification);
    }
    else
    {
        audioLabel.setText ("No audio device. Open Audio / MIDI settings.", juce::dontSendNotification);
    }
}

juce::String MainComponent::describeChokeRule (int type, int data1) const
{
    switch (type)
    {
        case 0xA0:  return "poly aftertouch on note " + juce::String (data1);
        case 0xD0:  return "channel aftertouch";
        case 0xB0:  return "control change " + juce::String (data1);
        default:    return "message 0x" + juce::String::toHexString (type);
    }
}

void MainComponent::updateHatLabel()
{
    juce::String text;
    const int value = engine.hatValue.load();
    const int cc = engine.hatCc.load();

    if (value < 0)
        text = "Hi-hat pedal: no data yet from CC " + juce::String (cc) + ". Move the pedal, or use Learn hi-hat pedal.";
    else
        text = "Hi-hat pedal: " + juce::String (juce::roundToInt (engine.getHatClosedness() * 100.0f))
               + " percent closed (CC " + juce::String (cc) + ", value " + juce::String (value) + ")";

    if (text != lastHatText)
    {
        lastHatText = text;
        hatLabel.setText (text, juce::dontSendNotification);
    }
}

void MainComponent::timerCallback()
{
    kitView.tick();

    // MIDI log
    df::MidiEvt e;
    int lines = 0;

    while (lines < 40 && engine.logQueue.pop (e))
    {
        appendLog (describeEvent (e));
        ++lines;
    }

    // learn mode finished mapping a pad
    if (learning && learnWaitingPad >= 0 && engine.getLearnPad() < 0)
    {
        const auto notes = engine.getNotesForPad (learnWaitingPad);
        juce::String noteText = notes.size() > 0 ? juce::String (notes[0]) : juce::String ("none");

        appendLog (juce::String ("Learned: ") + df::padInfo (learnWaitingPad).label + " = note " + noteText);
        infoLabel.setText ("Learned. Click the next pad, or switch Learn off.", juce::dontSendNotification);

        learnWaitingPad = -1;
        kitView.setLearnState (true, -1);
        kitView.repaint();
        saveSettings();
    }

    // hi-hat pedal learn finished
    if (hatLearnWaiting && ! engine.learnHatCc.load())
    {
        hatLearnWaiting = false;
        appendLog ("Hi-hat pedal controller set to CC " + juce::String (engine.hatCc.load()));
        infoLabel.setText ("Hi-hat pedal learned. If open and closed sound swapped, click Invert pedal.",
                           juce::dontSendNotification);
        saveSettings();
    }

    // choke learn finished
    if (chokeWaitingPad >= 0 && engine.getLearnChokePad() < 0)
    {
        int type = 0, data1 = -1;

        if (engine.getChokeRule (chokeWaitingPad, type, data1))
        {
            appendLog (juce::String ("Choke learned for ") + df::padInfo (chokeWaitingPad).label
                       + ": " + describeChokeRule (type, data1));
            infoLabel.setText ("Choke learned. Hit the cymbal, then grab it to test.", juce::dontSendNotification);
        }

        chokeWaitingPad = -1;
        saveSettings();
    }

    ++tickCount;

    updateHatLabel();
    updateTakeUi();

    if (tickCount % 60 == 0)
        updateAudioLabel();

    if (tickCount % 1800 == 0)   // about every 30 seconds
        saveSettings();
}

//==============================================================================
namespace
{
    juce::String formatTime (double seconds)
    {
        const int t = (int) seconds;
        return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2);
    }
}

void MainComponent::flushPendingWav()
{
    if (wavStopTicks > 0)
    {
        engine.stopWavCapture();
        appendLog ("WAV saved: " + pendingWavFile.getFullPathName());
        wavStopTicks = 0;
    }
}

void MainComponent::startRecording()
{
    if (takeBusy || engine.getTakeState() != df::DrumEngine::TakeState::Idle)
    {
        infoLabel.setText ("Press Stop first.", juce::dontSendNotification);
        return;
    }

    flushPendingWav();

    takeStamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");

    if (wavButton.getToggleState())
    {
        pendingWavFile = df::getTakesFolder().getChildFile ("take-" + takeStamp + ".wav");

        if (! engine.startWavCapture (pendingWavFile))
            appendLog ("Could not create the WAV file, recording the take only.");
    }

    engine.requestRecord();
    takeBusy = true;
    takeIsRecording = true;
    takeSawActive = false;
    takeWaitTicks = 0;
    infoLabel.setText ("Recording. Play your kit, then press Stop.", juce::dontSendNotification);
}

void MainComponent::startPlayback()
{
    if (takeBusy || engine.getTakeState() != df::DrumEngine::TakeState::Idle)
    {
        infoLabel.setText ("Press Stop first.", juce::dontSendNotification);
        return;
    }

    if (engine.getTakeEventCount() <= 0)
    {
        infoLabel.setText ("No take yet. Press Record, or Load take.", juce::dontSendNotification);
        return;
    }

    flushPendingWav();

    takeStamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");

    if (wavButton.getToggleState())
    {
        pendingWavFile = df::getTakesFolder().getChildFile ("replay-" + takeStamp + ".wav");

        if (! engine.startWavCapture (pendingWavFile))
            appendLog ("Could not create the WAV file, playing without saving.");
    }

    engine.requestPlay();
    takeBusy = true;
    takeIsRecording = false;
    takeSawActive = false;
    takeWaitTicks = 0;
    infoLabel.setText ("Playing the take on the current kit.", juce::dontSendNotification);
}

void MainComponent::finishTake()
{
    takeBusy = false;

    if (takeIsRecording)
    {
        const int count = engine.getTakeEventCount();

        if (count > 0)
        {
            const auto file = df::getTakesFolder().getChildFile ("take-" + takeStamp + ".dtake");

            if (engine.saveTake (file))
                appendLog ("Take saved: " + file.getFullPathName() + " (" + juce::String (count) + " events, "
                           + formatTime (engine.getTakeLengthSeconds()) + ")");
            else
                appendLog ("The take could not be written to a file, but you can still press Play.");
        }
        else
        {
            appendLog ("Nothing was played, so no take file was made.");
        }

        if (engine.isWavCapturing())
            wavStopTicks = 150;        // about 2.5 seconds more, so cymbal and reverb tails are kept

        infoLabel.setText (currentKitName, juce::dontSendNotification);
    }
    else
    {
        if (engine.isWavCapturing())
        {
            engine.stopWavCapture();
            appendLog ("WAV saved: " + pendingWavFile.getFullPathName());
        }

        infoLabel.setText (currentKitName, juce::dontSendNotification);
    }
}

void MainComponent::loadTakeDialog()
{
    if (takeBusy || engine.getTakeState() != df::DrumEngine::TakeState::Idle)
    {
        infoLabel.setText ("Press Stop first.", juce::dontSendNotification);
        return;
    }

    auto folder = df::getTakesFolder();
    folder.createDirectory();

    fileChooser = std::make_unique<juce::FileChooser> ("Load a take", folder, "*.dtake");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();

        if (! file.existsAsFile())
            return;

        if (engine.loadTake (file))
        {
            bpmSlider.setValue (engine.bpm.load(), juce::dontSendNotification);
            appendLog ("Take loaded: " + file.getFileName() + " (" + juce::String (engine.getTakeEventCount())
                       + " events, " + formatTime (engine.getTakeLengthSeconds()) + ")");
        }
        else
        {
            appendLog ("Could not load " + file.getFileName() + ". It may be damaged or not a DrumForge take.");
        }
    });
}

void MainComponent::updateTakeUi()
{
    using State = df::DrumEngine::TakeState;
    const auto state = engine.getTakeState();

    recordButton.setToggleState (state == State::Recording, juce::dontSendNotification);
    playButton.setToggleState (state == State::Playing, juce::dontSendNotification);

    if (takeBusy)
    {
        if (state != State::Idle)
        {
            takeSawActive = true;
        }
        else if (takeSawActive)
        {
            finishTake();
        }
        else if (++takeWaitTicks > 120)       // about 2 seconds and the audio thread never started it
        {
            takeBusy = false;
            engine.stopWavCapture();
            appendLog ("The take did not start. Check that an audio device is running (Audio / MIDI settings).");
        }
    }

    if (wavStopTicks > 0 && --wavStopTicks == 0)
    {
        engine.stopWavCapture();
        appendLog ("WAV saved: " + pendingWavFile.getFullPathName());
    }

    juce::String text;

    if (state == State::Recording)
        text = "Recording " + formatTime (engine.getTakeSeconds()) + "  (" + juce::String (engine.getTakeEventCount()) + " events)";
    else if (state == State::Playing)
        text = "Playing " + formatTime (engine.getTakeSeconds()) + " of " + formatTime (engine.getTakeLengthSeconds());
    else if (engine.getTakeEventCount() > 0)
        text = "Take ready: " + juce::String (engine.getTakeEventCount()) + " events, " + formatTime (engine.getTakeLengthSeconds())
               + ". Press Play to replay it on the current kit.";
    else
        text = "No take yet. Press Record, play your kit, then press Stop. Takes are saved in the takes folder.";

    if (engine.isWavCapturing())
        text += "   (saving WAV)";

    if (text != lastTakeText)
    {
        lastTakeText = text;
        takeLabel.setText (text, juce::dontSendNotification);
    }
}

//==============================================================================
juce::File MainComponent::getSettingsFile() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("DrumForge")
               .getChildFile ("settings.xml");
}

std::unique_ptr<juce::XmlElement> MainComponent::loadSettings()
{
    auto root = juce::parseXML (getSettingsFile());

    if (root == nullptr || ! root->hasTagName ("DrumForge"))
        return nullptr;

    engine.masterDb.store ((float) root->getDoubleAttribute ("masterDb", 0.0));
    engine.velocityCurve.store ((float) root->getDoubleAttribute ("velocityCurve", 1.0));
    engine.reverbRoom.store ((float) root->getDoubleAttribute ("reverbRoom", 0.35));
    engine.reverbReturn.store ((float) root->getDoubleAttribute ("reverbReturn", 0.5));
    engine.hatCc.store (root->getIntAttribute ("hatCc", 4));
    engine.hatInvert.store (root->getBoolAttribute ("hatInvert", false));
    engine.bpm.store ((float) juce::jlimit (40.0, 240.0, root->getDoubleAttribute ("bpm", 100.0)));
    engine.metronomeOn.store (root->getBoolAttribute ("click", false));
    wavButton.setToggleState (root->getBoolAttribute ("saveWav", false), juce::dontSendNotification);

    const auto savedKit = root->getStringAttribute ("kit");

    if (savedKit.isNotEmpty())
        currentKitName = savedKit;

    for (auto* padXml : root->getChildWithTagNameIterator ("PAD"))
    {
        const auto name = padXml->getStringAttribute ("name");

        for (int pad = 0; pad < df::NumPads; ++pad)
        {
            if (name != df::padInfo (pad).fileName)
                continue;

            auto& p = engine.pads[(size_t) pad];
            p.volumeDb.store   ((float) padXml->getDoubleAttribute ("volumeDb", 0.0));
            p.pitchSemis.store ((float) padXml->getDoubleAttribute ("pitchSemis", 0.0));
            p.lowDb.store      ((float) padXml->getDoubleAttribute ("lowDb", 0.0));
            p.midDb.store      ((float) padXml->getDoubleAttribute ("midDb", 0.0));
            p.midFreq.store    ((float) padXml->getDoubleAttribute ("midFreq", 1000.0));
            p.highDb.store     ((float) padXml->getDoubleAttribute ("highDb", 0.0));
            p.drive.store      ((float) padXml->getDoubleAttribute ("drive", 0.0));
            p.comp.store       ((float) padXml->getDoubleAttribute ("comp", 0.0));
            p.reverbSend.store ((float) padXml->getDoubleAttribute ("reverbSend", 0.0));
        }
    }

    for (auto* noteXml : root->getChildWithTagNameIterator ("NOTE"))
    {
        const auto name = noteXml->getStringAttribute ("pad");
        const int note = noteXml->getIntAttribute ("note", -1);

        for (int pad = 0; pad < df::NumPads; ++pad)
            if (name == df::padInfo (pad).fileName)
                engine.setNoteForPad (pad, note);
    }

    for (auto* chokeXml : root->getChildWithTagNameIterator ("CHOKE"))
    {
        const auto name = chokeXml->getStringAttribute ("pad");

        for (int pad = 0; pad < df::NumPads; ++pad)
            if (name == df::padInfo (pad).fileName)
                engine.setChokeRule (pad, chokeXml->getIntAttribute ("type", 0), chokeXml->getIntAttribute ("data1", -1));
    }

    if (auto* deviceXml = root->getChildByName ("DEVICESETUP"))
        return std::make_unique<juce::XmlElement> (*deviceXml);

    return nullptr;
}

void MainComponent::saveSettings()
{
    juce::XmlElement root ("DrumForge");

    root.setAttribute ("kit", currentKitName);
    root.setAttribute ("masterDb", (double) engine.masterDb.load());
    root.setAttribute ("velocityCurve", (double) engine.velocityCurve.load());
    root.setAttribute ("reverbRoom", (double) engine.reverbRoom.load());
    root.setAttribute ("reverbReturn", (double) engine.reverbReturn.load());
    root.setAttribute ("hatCc", engine.hatCc.load());
    root.setAttribute ("hatInvert", engine.hatInvert.load() ? 1 : 0);
    root.setAttribute ("bpm", (double) engine.bpm.load());
    root.setAttribute ("click", engine.metronomeOn.load() ? 1 : 0);
    root.setAttribute ("saveWav", wavButton.getToggleState() ? 1 : 0);

    for (int pad = 0; pad < df::NumPads; ++pad)
    {
        const auto& p = engine.pads[(size_t) pad];
        auto* padXml = root.createNewChildElement ("PAD");

        padXml->setAttribute ("name", df::padInfo (pad).fileName);
        padXml->setAttribute ("volumeDb",   (double) p.volumeDb.load());
        padXml->setAttribute ("pitchSemis", (double) p.pitchSemis.load());
        padXml->setAttribute ("lowDb",      (double) p.lowDb.load());
        padXml->setAttribute ("midDb",      (double) p.midDb.load());
        padXml->setAttribute ("midFreq",    (double) p.midFreq.load());
        padXml->setAttribute ("highDb",     (double) p.highDb.load());
        padXml->setAttribute ("drive",      (double) p.drive.load());
        padXml->setAttribute ("comp",       (double) p.comp.load());
        padXml->setAttribute ("reverbSend", (double) p.reverbSend.load());
    }

    for (int note = 0; note < 128; ++note)
    {
        const int pad = engine.getPadForNote (note);

        if (pad >= 0)
        {
            auto* noteXml = root.createNewChildElement ("NOTE");
            noteXml->setAttribute ("note", note);
            noteXml->setAttribute ("pad", df::padInfo (pad).fileName);
        }
    }

    for (int pad = 0; pad < df::NumPads; ++pad)
    {
        int type = 0, data1 = -1;

        if (engine.getChokeRule (pad, type, data1))
        {
            auto* chokeXml = root.createNewChildElement ("CHOKE");
            chokeXml->setAttribute ("pad", df::padInfo (pad).fileName);
            chokeXml->setAttribute ("type", type);
            chokeXml->setAttribute ("data1", data1);
        }
    }

    if (auto state = deviceManager.createStateXml())
        root.addChildElement (state.release());

    const auto file = getSettingsFile();
    file.getParentDirectory().createDirectory();
    root.writeTo (file);
}
