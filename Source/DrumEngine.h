#pragma once

#include "Common.h"
#include "Kit.h"

namespace df
{
//==============================================================================
// Simple biquad filter (RBJ cookbook), stereo, no allocation
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1[2] = { 0.0f, 0.0f };
    float z2[2] = { 0.0f, 0.0f };

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }

    void setIdentity() { b0 = 1.0f; b1 = b2 = a1 = a2 = 0.0f; }

    float process (int ch, float x) noexcept
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }

    void setPeak (double sampleRate, double freq, double gainDb, double q);
    void setLowShelf (double sampleRate, double freq, double gainDb);
    void setHighShelf (double sampleRate, double freq, double gainDb);

private:
    void setNormalised (double nb0, double nb1, double nb2, double na0, double na1, double na2);
};

//==============================================================================
class DrumEngine : public juce::AudioSource,
                   public juce::MidiInputCallback
{
public:
    DrumEngine();
    ~DrumEngine() override;

    //==========================================================================
    // AudioSource (audio thread)
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override {}
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override;

    // MidiInputCallback (MIDI thread)
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;

    //==========================================================================
    // Called from the UI thread
    void setKit (std::shared_ptr<Kit> newKit);

    // Plays a pad as if it was hit (used when clicking pads on screen)
    void hitPadFromUi (int pad, int velocity);

    // Learn mode: the next note-on is assigned to this pad. -1 = not learning.
    void setLearnPad (int pad) { learnPad.store (pad); }
    int getLearnPad() const    { return learnPad.load(); }

    int getPadForNote (int note) const;
    void setNoteForPad (int pad, int note);         // replaces the notes of this pad with one note
    void resetNoteMap();
    juce::Array<int> getNotesForPad (int pad) const;

    //==========================================================================
    // Hi-hat pedal. The pedal is a MIDI controller (CC 4 on many kits). -1 = none.
    std::atomic<int> hatCc { 4 };
    std::atomic<bool> hatInvert { false };      // flips which end of the pedal counts as closed
    std::atomic<bool> learnHatCc { false };     // the next CC message becomes the pedal controller
    std::atomic<int> hatValue { -1 };           // last pedal value 0..127, -1 = nothing received yet

    // 1 = pedal down (closed), 0 = pedal up (open). 1 when no pedal data has arrived.
    float getHatClosedness() const;

    //==========================================================================
    // Choke: a MIDI message (aftertouch or controller) that silences a cymbal. One rule per pad.
    void setLearnChokePad (int pad)  { learnChokePad.store (pad); }
    int getLearnChokePad() const     { return learnChokePad.load(); }
    void clearChokeRules();
    bool getChokeRule (int pad, int& type, int& data1) const;   // type is the MIDI status nibble, 0 = none
    void setChokeRule (int pad, int type, int data1);

    //==========================================================================
    // Record and replay. A take stores hits, hi-hat pedal moves and chokes with exact timing.
    // Commands are queued from the UI and applied by the audio thread at the next block.
    enum class TakeState { Idle = 0, Recording, Playing };

    void requestRecord()  { takeCommand.store (1); }
    void requestPlay()    { takeCommand.store (2); }
    void requestStop()    { takeCommand.store (3); }

    TakeState getTakeState() const   { return (TakeState) takeState.load(); }
    double getTakeSeconds() const;          // position while recording or playing
    double getTakeLengthSeconds() const;    // length of the stored take
    int getTakeEventCount() const            { return takeCount.load(); }

    // These only work while idle (they return false otherwise)
    bool saveTake (const juce::File& file) const;
    bool loadTake (const juce::File& file);

    // Metronome click, heard in the headphones but not written to the WAV file
    std::atomic<bool> metronomeOn { false };
    std::atomic<float> bpm { 100.0f };

    // Writes the engine output to a 24-bit WAV file until stopped
    bool startWavCapture (const juce::File& file);
    void stopWavCapture();
    bool isWavCapturing() const              { return wavActive.load(); }

    //==========================================================================
    // Settings shared with the audio thread
    std::array<PadParams, NumPads> pads;
    std::atomic<float> masterDb      { 0.0f };    // -24 .. +6
    std::atomic<float> velocityCurve { 1.0f };    // 0.4 .. 2.0, lower = louder soft hits
    std::atomic<float> reverbRoom    { 0.35f };   // 0 .. 1
    std::atomic<float> reverbReturn  { 0.5f };    // 0 .. 1

    // Hit strength per pad for the on-screen kit, 0 .. 1. The UI reads and clears these.
    std::array<std::atomic<float>, NumPads> padFlash;

    // Raw MIDI messages for the log, filled by the MIDI thread, read by the UI thread
    SpscQueue<MidiEvt, 1024> logQueue;

private:
    static constexpr int chunkSize = 64;     // events are applied at least this often
    static constexpr int maxVoices = 96;

    struct Voice
    {
        const juce::AudioBuffer<float>* buffer = nullptr;
        double position = 0.0;
        double rate = 1.0;
        float gain = 0.0f;
        int pad = 0;
        int age = 0;
        bool active = false;
        bool fading = false;       // being choked, fades out quickly
        float fadeLevel = 1.0f;
    };

    struct PadDsp
    {
        Biquad low, mid, high;
        float env = 0.0f;
        int tailSamples = 0;       // keeps the pad's effects running after the last hit
        float lastLow = 1000.0f, lastMid = 1000.0f, lastMidFreq = 0.0f, lastHigh = 1000.0f;
    };

    void handleControlMessage (int type, const MidiEvt& e);   // MIDI thread
    float closednessFromValue (int value) const;

    void drainEvents();
    void triggerNote (int pad, int velocity);                 // applies the hi-hat pedal logic
    void trigger (int pad, int velocity, float extraGain = 1.0f);
    bool hasSamples (int pad) const;
    void chokePad (int pad, bool wholeGroup = true);       // false = only voices of exactly this pad
    static bool inChokeGroup (int a, int b);
    void mixVoices (int numSamples);
    void processPad (int pad, int numSamples, float* mixL, float* mixR, float* sendL, float* sendR);

    // kit hand-over between UI and audio threads
    juce::SpinLock kitLock;
    std::shared_ptr<Kit> incomingKit;      // touched under kitLock
    std::atomic<bool> kitPending { false };
    std::shared_ptr<Kit> activeKit;        // audio thread only

    // MIDI mapping
    std::array<std::atomic<int>, 128> noteToPad;
    std::atomic<int> learnPad { -1 };

    // choke rules, written by the MIDI and UI threads, read by the MIDI thread
    std::array<std::atomic<int>, NumPads> chokeType;
    std::array<std::atomic<int>, NumPads> chokeData1;
    std::array<std::atomic<bool>, NumPads> chokeArmed;
    std::array<std::atomic<bool>, NumPads> pendingChoke;    // MIDI thread -> audio thread
    std::atomic<int> learnChokePad { -1 };
    std::atomic<bool> closeOpenHat { false };               // pedal was pushed down, silence the open hat
    std::atomic<float> prevClosedness { 1.0f };
    std::atomic<int> hatValueLive { -1 };                   // real pedal position, kept even while a take replays

    //==========================================================================
    // take recording and replay
    struct TakeEvent
    {
        juce::uint32 time = 0;      // samples since the take started, at the rate it was recorded
        juce::uint8 kind = 0;       // TakeHit, TakePedal or TakeChoke
        juce::uint8 a = 0;          // hit: pad, pedal: value, choke: pad
        juce::uint8 b = 0;          // hit: velocity
        juce::uint8 spare = 0;
    };

    enum TakeKind : juce::uint8 { TakeHit = 1, TakePedal = 2, TakeChoke = 3 };

    static constexpr int maxTakeEvents = 100000;
    static constexpr double takeTailSeconds = 3.0;    // replay keeps running this long after the last moment

    void applyTakeCommand();
    void recordEvent (int kind, int a, int b);
    void playTakeEvents();
    void advanceTake (int numSamples);
    void endTake();
    void addMetronome (float* left, float* right, int numSamples);
    void applyPedalValue (int value);

    std::vector<TakeEvent> take;                       // sized once, so the audio thread never allocates
    std::atomic<int> takeCount { 0 };
    std::atomic<int> takeRate { 44100 };
    std::atomic<juce::int64> takeLength { 0 };         // samples at takeRate
    std::atomic<int> takeState { 0 };                  // written by the audio thread only
    std::atomic<int> takeCommand { 0 };                // 0 none, 1 record, 2 play, 3 stop
    std::atomic<juce::int64> takePosShared { 0 };

    juce::int64 takePos = 0;                           // audio thread
    int playIndex = 0;
    double replayRatio = 1.0;
    int lastRecordedHat = -2;

    // metronome (audio thread)
    double metroCountdown = 0.0;
    int metroBeat = 0;
    int clickRemaining = 0;
    int clickTotal = 1;
    double clickPhase = 0.0;
    double clickFreq = 1000.0;

    // WAV capture
    juce::TimeSliceThread writerThread { "DrumForge WAV writer" };
    juce::SpinLock writerLock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;   // under writerLock
    std::atomic<bool> wavActive { false };

    SpscQueue<MidiEvt, 256> midiQueue;     // MIDI thread -> audio thread
    SpscQueue<MidiEvt, 64> uiQueue;        // UI thread -> audio thread (d1 = pad, d2 = velocity)

    // audio thread state
    double deviceRate = 44100.0;
    float fadeStep = 0.01f;                // fade level lost per sample when a voice is choked
    std::array<Voice, maxVoices> voices;
    std::array<PadDsp, NumPads> dsp;
    std::array<juce::AudioBuffer<float>, NumPads> padBus;
    juce::AudioBuffer<float> mixBuffer;    // 4 channels: mixL, mixR, sendL, sendR
    juce::Reverb reverb;
    float lastRoom = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumEngine)
};

// Folder where takes and WAV files are saved
juce::File getTakesFolder();

} // namespace df
