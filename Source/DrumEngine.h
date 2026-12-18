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
    ~DrumEngine() override = default;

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
    };

    struct PadDsp
    {
        Biquad low, mid, high;
        float env = 0.0f;
        int tailSamples = 0;       // keeps the pad's effects running after the last hit
        float lastLow = 1000.0f, lastMid = 1000.0f, lastMidFreq = 0.0f, lastHigh = 1000.0f;
    };

    void drainEvents();
    void trigger (int pad, int velocity);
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

    SpscQueue<MidiEvt, 256> midiQueue;     // MIDI thread -> audio thread
    SpscQueue<MidiEvt, 64> uiQueue;        // UI thread -> audio thread (d1 = pad, d2 = velocity)

    // audio thread state
    double deviceRate = 44100.0;
    std::array<Voice, maxVoices> voices;
    std::array<PadDsp, NumPads> dsp;
    std::array<juce::AudioBuffer<float>, NumPads> padBus;
    juce::AudioBuffer<float> mixBuffer;    // 4 channels: mixL, mixR, sendL, sendR
    juce::Reverb reverb;
    float lastRoom = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumEngine)
};

} // namespace df
