#include "DrumEngine.h"

#include <algorithm>

namespace df
{
//==============================================================================
// Biquad (formulas from the RBJ audio EQ cookbook)

void Biquad::setNormalised (double nb0, double nb1, double nb2, double na0, double na1, double na2)
{
    const double inv = 1.0 / na0;
    b0 = (float) (nb0 * inv);
    b1 = (float) (nb1 * inv);
    b2 = (float) (nb2 * inv);
    a1 = (float) (na1 * inv);
    a2 = (float) (na2 * inv);
}

void Biquad::setPeak (double sampleRate, double freq, double gainDb, double q)
{
    freq = juce::jlimit (20.0, sampleRate * 0.45, freq);
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 6.283185307179586 * freq / sampleRate;
    const double cosw = std::cos (w0);
    const double alpha = std::sin (w0) / (2.0 * q);

    setNormalised (1.0 + alpha * A, -2.0 * cosw, 1.0 - alpha * A,
                   1.0 + alpha / A, -2.0 * cosw, 1.0 - alpha / A);
}

void Biquad::setLowShelf (double sampleRate, double freq, double gainDb)
{
    freq = juce::jlimit (20.0, sampleRate * 0.45, freq);
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 6.283185307179586 * freq / sampleRate;
    const double cosw = std::cos (w0);
    const double alpha = std::sin (w0) / 2.0 * std::sqrt (2.0);   // shelf slope = 1
    const double beta = 2.0 * std::sqrt (A) * alpha;

    setNormalised (A * ((A + 1.0) - (A - 1.0) * cosw + beta),
                   2.0 * A * ((A - 1.0) - (A + 1.0) * cosw),
                   A * ((A + 1.0) - (A - 1.0) * cosw - beta),
                   (A + 1.0) + (A - 1.0) * cosw + beta,
                   -2.0 * ((A - 1.0) + (A + 1.0) * cosw),
                   (A + 1.0) + (A - 1.0) * cosw - beta);
}

void Biquad::setHighShelf (double sampleRate, double freq, double gainDb)
{
    freq = juce::jlimit (20.0, sampleRate * 0.45, freq);
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 6.283185307179586 * freq / sampleRate;
    const double cosw = std::cos (w0);
    const double alpha = std::sin (w0) / 2.0 * std::sqrt (2.0);
    const double beta = 2.0 * std::sqrt (A) * alpha;

    setNormalised (A * ((A + 1.0) + (A - 1.0) * cosw + beta),
                   -2.0 * A * ((A - 1.0) + (A + 1.0) * cosw),
                   A * ((A + 1.0) + (A - 1.0) * cosw - beta),
                   (A + 1.0) - (A - 1.0) * cosw + beta,
                   2.0 * ((A - 1.0) - (A + 1.0) * cosw),
                   (A + 1.0) - (A - 1.0) * cosw - beta);
}

//==============================================================================
namespace
{
    // Transparent below 0.8, smoothly rounds off peaks above it
    inline float softClip (float x) noexcept
    {
        const float a = std::abs (x);

        if (a <= 0.8f)
            return x;

        const float y = 0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f);
        return x < 0.0f ? -y : y;
    }
}

//==============================================================================
DrumEngine::DrumEngine()
{
    for (auto& f : padFlash)
        f.store (0.0f);

    for (int pad = 0; pad < NumPads; ++pad)
    {
        chokeType[(size_t) pad].store (0);
        chokeData1[(size_t) pad].store (-1);
        chokeArmed[(size_t) pad].store (true);
        pendingChoke[(size_t) pad].store (false);
    }

    resetNoteMap();
    reverb.setSampleRate (deviceRate);

    take.resize ((size_t) maxTakeEvents);
    writerThread.startThread();
}

DrumEngine::~DrumEngine()
{
    stopWavCapture();
    writerThread.stopThread (2000);
}

//==============================================================================
float DrumEngine::closednessFromValue (int value) const
{
    const float c = juce::jlimit (0.0f, 1.0f, (float) value / 127.0f);
    return hatInvert.load() ? 1.0f - c : c;
}

float DrumEngine::getHatClosedness() const
{
    const int value = hatValue.load();
    return value < 0 ? 1.0f : closednessFromValue (value);
}

void DrumEngine::clearChokeRules()
{
    for (int pad = 0; pad < NumPads; ++pad)
        chokeType[(size_t) pad].store (0);
}

bool DrumEngine::getChokeRule (int pad, int& type, int& data1) const
{
    if (pad < 0 || pad >= NumPads)
        return false;

    type = chokeType[(size_t) pad].load();
    data1 = chokeData1[(size_t) pad].load();
    return type != 0;
}

void DrumEngine::setChokeRule (int pad, int type, int data1)
{
    if (pad < 0 || pad >= NumPads)
        return;

    chokeData1[(size_t) pad].store (data1);
    chokeArmed[(size_t) pad].store (false);
    chokeType[(size_t) pad].store (type);
}

bool DrumEngine::inChokeGroup (int a, int b)
{
    if (a == b)
        return true;

    return (a == Ride && b == RideBell) || (a == RideBell && b == Ride)
        || (a == HiHat && b == HiHatOpen) || (a == HiHatOpen && b == HiHat);
}

void DrumEngine::setKit (std::shared_ptr<Kit> newKit)
{
    {
        const juce::SpinLock::ScopedLockType lock (kitLock);
        incomingKit = std::move (newKit);
    }

    kitPending.store (true);
}

void DrumEngine::hitPadFromUi (int pad, int velocity)
{
    MidiEvt e;
    e.d1 = (juce::uint8) juce::jlimit (0, (int) NumPads - 1, pad);
    e.d2 = (juce::uint8) juce::jlimit (1, 127, velocity);
    uiQueue.push (e);
}

//==============================================================================
int DrumEngine::getPadForNote (int note) const
{
    if (note < 0 || note > 127)
        return -1;

    return noteToPad[(size_t) note].load();
}

void DrumEngine::setNoteForPad (int pad, int note)
{
    if (pad < 0 || pad >= NumPads || note < 0 || note > 127)
        return;

    for (auto& n : noteToPad)
        if (n.load() == pad)
            n.store (-1);

    noteToPad[(size_t) note].store (pad);
}

void DrumEngine::resetNoteMap()
{
    for (auto& n : noteToPad)
        n.store (-1);

    for (int pad = 0; pad < NumPads; ++pad)
        noteToPad[(size_t) padInfo (pad).defaultNote].store (pad);
}

juce::Array<int> DrumEngine::getNotesForPad (int pad) const
{
    juce::Array<int> notes;

    for (int note = 0; note < 128; ++note)
        if (noteToPad[(size_t) note].load() == pad)
            notes.add (note);

    return notes;
}

//==============================================================================
void DrumEngine::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    const auto* raw = message.getRawData();
    const int size = message.getRawDataSize();

    if (raw == nullptr || size < 1 || raw[0] >= 0xF8)   // ignore clock and active sensing
        return;

    MidiEvt e;
    e.status = raw[0];
    e.d1 = size > 1 ? (juce::uint8) (raw[1] & 0x7F) : (juce::uint8) 0;
    e.d2 = size > 2 ? (juce::uint8) (raw[2] & 0x7F) : (juce::uint8) 0;

    const int type = e.status & 0xF0;
    const bool isNoteOn = type == 0x90 && e.d2 > 0;

    if (isNoteOn)
    {
        const int learn = learnPad.load();

        if (learn >= 0)
        {
            setNoteForPad (learn, e.d1);
            learnPad.store (-1);
        }

        // a new hit on a pad re-arms its choke
        const int pad = noteToPad[(size_t) e.d1].load();

        if (pad >= 0)
            chokeArmed[(size_t) pad].store (true);

        midiQueue.push (e);
    }
    else if (type == 0xB0 || type == 0xA0 || type == 0xD0)
    {
        handleControlMessage (type, e);
    }

    logQueue.push (e);
}

void DrumEngine::handleControlMessage (int type, const MidiEvt& e)
{
    // learning the hi-hat pedal controller: the next CC message is the pedal
    if (type == 0xB0 && learnHatCc.load())
    {
        hatCc.store (e.d1);
        learnHatCc.store (false);
    }

    // hi-hat pedal position
    if (type == 0xB0 && (int) e.d1 == hatCc.load())
    {
        hatValueLive.store (e.d2);

        if (takeState.load() == (int) TakeState::Playing)
            return;                          // a take is replaying and drives the pedal for now

        hatValue.store (e.d2);

        const float closedness = closednessFromValue (e.d2);
        const float previous = prevClosedness.exchange (closedness);

        if (closedness >= 0.9f && previous < 0.6f)
            closeOpenHat.store (true);       // foot came down, the open hat stops ringing

        return;
    }

    // learning a choke message for a pad
    const int learnPadIndex = learnChokePad.load();

    if (learnPadIndex >= 0 && learnPadIndex < NumPads)
    {
        chokeData1[(size_t) learnPadIndex].store (type == 0xD0 ? -1 : (int) e.d1);
        chokeArmed[(size_t) learnPadIndex].store (false);
        chokeType[(size_t) learnPadIndex].store (type);
        learnChokePad.store (-1);
        return;
    }

    // choke rules: a matching message with a high value silences the pad
    const int value = type == 0xD0 ? (int) e.d1 : (int) e.d2;

    for (int pad = 0; pad < NumPads; ++pad)
    {
        if (chokeType[(size_t) pad].load() != type)
            continue;

        const int wanted = chokeData1[(size_t) pad].load();

        if (type != 0xD0 && wanted >= 0 && (int) e.d1 != wanted)
            continue;

        if (value >= 64)
        {
            if (chokeArmed[(size_t) pad].exchange (false))
                pendingChoke[(size_t) pad].store (true);
        }
        else if (value < 16)
        {
            chokeArmed[(size_t) pad].store (true);
        }
    }
}

//==============================================================================
void DrumEngine::prepareToPlay (int, double sampleRate)
{
    deviceRate = sampleRate;
    fadeStep = (float) (1.0 / (0.03 * sampleRate));   // choked sounds fade out in 30 ms
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    lastRoom = -1.0f;

    for (auto& bus : padBus)
        bus.setSize (2, chunkSize, false, true, false);

    mixBuffer.setSize (4, chunkSize, false, true, false);

    for (auto& v : voices)
        v.active = false;

    for (auto& d : dsp)
    {
        d.low.reset();
        d.mid.reset();
        d.high.reset();
        d.env = 0.0f;
        d.tailSamples = 0;
        d.lastLow = d.lastMid = d.lastHigh = 1000.0f;   // forces the filters to be set up
        d.lastMidFreq = 0.0f;
    }
}

void DrumEngine::drainEvents()
{
    if (closeOpenHat.exchange (false))
        chokePad (HiHatOpen, false);

    for (int pad = 0; pad < NumPads; ++pad)
    {
        if (pendingChoke[(size_t) pad].exchange (false))
        {
            recordEvent (TakeChoke, pad, 0);
            chokePad (pad);
        }
    }

    MidiEvt e;

    while (uiQueue.pop (e))
    {
        recordEvent (TakeHit, e.d1, e.d2);
        triggerNote (e.d1, e.d2);
    }

    while (midiQueue.pop (e))
    {
        const int pad = noteToPad[(size_t) (e.d1 & 0x7F)].load();

        if (pad >= 0)
        {
            recordEvent (TakeHit, pad, e.d2);
            triggerNote (pad, e.d2);
        }
    }
}

bool DrumEngine::hasSamples (int pad) const
{
    return activeKit != nullptr && ! activeKit->pads[(size_t) pad].layers.empty();
}

void DrumEngine::chokePad (int pad, bool wholeGroup)
{
    for (auto& voice : voices)
    {
        const bool affected = wholeGroup ? inChokeGroup (voice.pad, pad) : voice.pad == pad;

        if (voice.active && ! voice.fading && affected)
        {
            voice.fading = true;
            voice.fadeLevel = 1.0f;
        }
    }
}

void DrumEngine::triggerNote (int pad, int velocity)
{
    if (pad == HiHatPedal)
    {
        // foot down: the open hat stops, then the pedal "chick" plays
        chokePad (HiHatOpen, false);
        trigger (pad, velocity);
        return;
    }

    // the hi-hat pad picks closed or open from the pedal position, once the pedal has sent data
    if (pad == HiHat && hatValue.load() >= 0 && hasSamples (HiHatOpen))
    {
        const float closed = getHatClosedness();

        if (closed >= 0.85f)
        {
            chokePad (HiHatOpen, false);
            trigger (HiHat, velocity);
        }
        else if (closed <= 0.15f)
        {
            trigger (HiHatOpen, velocity);
        }
        else
        {
            // in between: blend closed and open, equal power
            const float t = (closed - 0.15f) / 0.7f;
            trigger (HiHat, velocity, std::sqrt (t));
            trigger (HiHatOpen, velocity, std::sqrt (1.0f - t));
        }

        return;
    }

    trigger (pad, velocity);
}

void DrumEngine::trigger (int pad, int velocity, float extraGain)
{
    if (pad < 0 || pad >= NumPads)
        return;

    velocity = juce::jlimit (1, 127, velocity);
    const float v = (float) velocity / 127.0f;
    padFlash[(size_t) pad].store (v);

    if (activeKit == nullptr)
        return;

    const auto& samples = activeKit->pads[(size_t) pad];
    const int numLayers = (int) samples.layers.size();

    if (numLayers == 0)
        return;

    const int layerIndex = juce::jlimit (0, numLayers - 1, ((velocity - 1) * numLayers) / 127);
    const Layer& layer = *samples.layers[(size_t) layerIndex];

    // find a free voice, or steal the oldest one
    Voice* slot = nullptr;

    for (auto& voice : voices)
    {
        if (! voice.active)
        {
            slot = &voice;
            break;
        }
    }

    if (slot == nullptr)
    {
        slot = &voices[0];

        for (auto& voice : voices)
            if (voice.age > slot->age)
                slot = &voice;
    }

    const float curve = velocityCurve.load();
    const float semis = pads[(size_t) pad].pitchSemis.load();

    slot->buffer = &layer.audio;
    slot->position = 0.0;
    slot->rate = std::pow (2.0, (double) semis / 12.0) * layer.sampleRate / deviceRate;
    slot->gain = 0.7f * std::pow (v, curve) * extraGain;
    slot->pad = pad;
    slot->age = 0;
    slot->fading = false;
    slot->fadeLevel = 1.0f;
    slot->active = true;
}

void DrumEngine::mixVoices (int numSamples)
{
    const int tail = (int) (deviceRate * 1.5);

    for (auto& voice : voices)
    {
        if (! voice.active)
            continue;

        const auto& buf = *voice.buffer;
        const int length = buf.getNumSamples();
        const float* srcL = buf.getReadPointer (0);
        const float* srcR = buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0);
        float* busL = padBus[(size_t) voice.pad].getWritePointer (0);
        float* busR = padBus[(size_t) voice.pad].getWritePointer (1);

        double pos = voice.position;
        const double rate = voice.rate;
        const float gain = voice.gain;
        float fade = voice.fadeLevel;
        const bool fading = voice.fading;

        for (int i = 0; i < numSamples; ++i)
        {
            const int idx = (int) pos;

            if (idx + 1 >= length)
            {
                voice.active = false;
                break;
            }

            if (fading)
            {
                fade -= fadeStep;

                if (fade <= 0.0f)
                {
                    voice.active = false;
                    break;
                }
            }

            const float frac = (float) (pos - (double) idx);
            const float g = gain * fade;
            busL[i] += (srcL[idx] + (srcL[idx + 1] - srcL[idx]) * frac) * g;
            busR[i] += (srcR[idx] + (srcR[idx + 1] - srcR[idx]) * frac) * g;
            pos += rate;
        }

        voice.position = pos;
        voice.fadeLevel = fade;
        dsp[(size_t) voice.pad].tailSamples = tail;
    }
}

void DrumEngine::processPad (int pad, int numSamples, float* mixL, float* mixR, float* sendL, float* sendR)
{
    auto& p = pads[(size_t) pad];
    auto& d = dsp[(size_t) pad];

    const float lowDb = p.lowDb.load();
    const float midDb = p.midDb.load();
    const float midFreq = p.midFreq.load();
    const float highDb = p.highDb.load();

    if (lowDb != d.lastLow)
    {
        d.low.setLowShelf (deviceRate, 120.0, lowDb);
        d.lastLow = lowDb;
    }

    if (midDb != d.lastMid || midFreq != d.lastMidFreq)
    {
        d.mid.setPeak (deviceRate, midFreq, midDb, 0.9);
        d.lastMid = midDb;
        d.lastMidFreq = midFreq;
    }

    if (highDb != d.lastHigh)
    {
        d.high.setHighShelf (deviceRate, 6000.0, highDb);
        d.lastHigh = highDb;
    }

    const bool useLow  = std::abs (lowDb)  > 0.05f;
    const bool useMid  = std::abs (midDb)  > 0.05f;
    const bool useHigh = std::abs (highDb) > 0.05f;

    const float drive = p.drive.load();
    const bool useDrive = drive > 0.005f;
    const float preGain = 1.0f + drive * 9.0f;
    const float driveNorm = useDrive ? 1.0f / std::tanh (preGain) : 1.0f;

    const float amount = p.comp.load();
    const bool useComp = amount > 0.005f;
    const float thresholdDb = -4.0f - amount * 32.0f;
    const float ratio = 1.0f + amount * 8.0f;
    const float makeupDb = -thresholdDb * (1.0f - 1.0f / ratio) * 0.5f;
    const float attack  = (float) std::exp (-1.0 / (deviceRate * 0.005));
    const float release = (float) std::exp (-1.0 / (deviceRate * 0.090));

    const float volume = juce::Decibels::decibelsToGain (p.volumeDb.load());
    const float send = p.reverbSend.load();

    float* busL = padBus[(size_t) pad].getWritePointer (0);
    float* busR = padBus[(size_t) pad].getWritePointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        float l = busL[i];
        float r = busR[i];

        if (useLow)  { l = d.low.process (0, l);  r = d.low.process (1, r); }
        if (useMid)  { l = d.mid.process (0, l);  r = d.mid.process (1, r); }
        if (useHigh) { l = d.high.process (0, l); r = d.high.process (1, r); }

        if (useDrive)
        {
            l = std::tanh (l * preGain) * driveNorm;
            r = std::tanh (r * preGain) * driveNorm;
        }

        // the envelope follower always runs so it is settled when the compressor is switched on
        const float level = std::max (std::abs (l), std::abs (r));
        const float coef = level > d.env ? attack : release;
        d.env = level + coef * (d.env - level);

        if (useComp)
        {
            const float envDb = juce::Decibels::gainToDecibels (d.env, -100.0f);
            const float over = envDb - thresholdDb;
            const float reduction = over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f;
            const float g = juce::Decibels::decibelsToGain (makeupDb - reduction);
            l *= g;
            r *= g;
        }

        l *= volume;
        r *= volume;

        mixL[i] += l;
        mixR[i] += r;
        sendL[i] += l * send;
        sendR[i] += r * send;
    }

    d.tailSamples -= numSamples;
}

void DrumEngine::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    juce::ScopedNoDenormals noDenormals;
    info.clearActiveBufferRegion();

    // pick up a new kit if the UI has handed one over
    if (kitPending.load())
    {
        const juce::SpinLock::ScopedTryLockType lock (kitLock);

        if (lock.isLocked())
        {
            std::swap (activeKit, incomingKit);   // the old kit ends up in incomingKit and is freed on the UI thread

            for (auto& v : voices)
                v.active = false;

            kitPending.store (false);
        }
    }

    applyTakeCommand();

    auto* buffer = info.buffer;
    const int numChannels = buffer->getNumChannels();

    if (numChannels == 0)
        return;

    float* outL = buffer->getWritePointer (0, info.startSample);
    float* outR = numChannels > 1 ? buffer->getWritePointer (1, info.startSample) : nullptr;

    const float room = reverbRoom.load();

    if (room != lastRoom)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = room;
        rp.damping = 0.5f;
        rp.wetLevel = 1.0f;
        rp.dryLevel = 0.0f;
        rp.width = 1.0f;
        reverb.setParameters (rp);
        lastRoom = room;
    }

    const float master = juce::Decibels::decibelsToGain (masterDb.load());
    const float returnLevel = reverbReturn.load() * 0.5f;

    int done = 0;

    while (done < info.numSamples)
    {
        const int n = std::min (chunkSize, info.numSamples - done);

        // take: note pedal moves while recording, fire stored events while replaying
        const int state = takeState.load();

        if (state == (int) TakeState::Recording)
        {
            const int hat = hatValue.load();

            if (hat >= 0 && hat != lastRecordedHat)
            {
                lastRecordedHat = hat;
                recordEvent (TakePedal, hat, 0);
            }
        }
        else if (state == (int) TakeState::Playing)
        {
            playTakeEvents();
        }

        drainEvents();

        for (auto& v : voices)
            if (v.active)
                ++v.age;

        for (auto& bus : padBus)
            bus.clear (0, n);

        mixBuffer.clear (0, n);

        float* mixL  = mixBuffer.getWritePointer (0);
        float* mixR  = mixBuffer.getWritePointer (1);
        float* sendL = mixBuffer.getWritePointer (2);
        float* sendR = mixBuffer.getWritePointer (3);

        mixVoices (n);

        for (int pad = 0; pad < NumPads; ++pad)
            if (dsp[(size_t) pad].tailSamples > 0)
                processPad (pad, n, mixL, mixR, sendL, sendR);

        reverb.processStereo (sendL, sendR, n);

        for (int i = 0; i < n; ++i)
        {
            const float l = softClip ((mixL[i] + sendL[i] * returnLevel) * master);
            const float r = softClip ((mixR[i] + sendR[i] * returnLevel) * master);

            if (outR != nullptr)
            {
                outL[done + i] = l;
                outR[done + i] = r;
            }
            else
            {
                outL[done + i] = 0.5f * (l + r);
            }
        }

        advanceTake (n);
        done += n;
    }

    takePosShared.store (takePos);

    // WAV capture takes the finished mix, before the metronome click is added
    {
        const juce::SpinLock::ScopedTryLockType lock (writerLock);

        if (lock.isLocked() && threadedWriter != nullptr)
        {
            const float* channels[2] = { outL, outR != nullptr ? outR : outL };
            threadedWriter->write (channels, info.numSamples);
        }
    }

    addMetronome (outL, outR, info.numSamples);
}

//==============================================================================
// Record, replay, metronome and WAV capture

juce::File getTakesFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("DrumForge")
               .getChildFile ("Takes");
}

double DrumEngine::getTakeSeconds() const
{
    return deviceRate > 0.0 ? (double) takePosShared.load() / deviceRate : 0.0;
}

double DrumEngine::getTakeLengthSeconds() const
{
    const int rate = takeRate.load();
    return rate > 0 ? (double) takeLength.load() / (double) rate : 0.0;
}

void DrumEngine::applyTakeCommand()
{
    const int command = takeCommand.exchange (0);

    if (command == 0)
        return;

    const int state = takeState.load();

    if (command == 1 && state == (int) TakeState::Idle)
    {
        takeCount.store (0);
        takeLength.store (0);
        takeRate.store ((int) deviceRate);
        takePos = 0;
        lastRecordedHat = -2;
        metroCountdown = 0.0;
        metroBeat = 0;
        takeState.store ((int) TakeState::Recording);
    }
    else if (command == 2 && state == (int) TakeState::Idle && takeCount.load() > 0)
    {
        takePos = 0;
        playIndex = 0;
        replayRatio = deviceRate / (double) juce::jmax (1, takeRate.load());
        metroCountdown = 0.0;
        metroBeat = 0;
        takeState.store ((int) TakeState::Playing);
    }
    else if (command == 3 && state != (int) TakeState::Idle)
    {
        endTake();
    }
}

void DrumEngine::recordEvent (int kind, int a, int b)
{
    if (takeState.load() != (int) TakeState::Recording)
        return;

    const int count = takeCount.load();

    if (count >= maxTakeEvents)
    {
        endTake();       // the take is full
        return;
    }

    auto& ev = take[(size_t) count];
    ev.time = (juce::uint32) juce::jmin (takePos, (juce::int64) 0xffffffff);
    ev.kind = (juce::uint8) kind;
    ev.a = (juce::uint8) a;
    ev.b = (juce::uint8) b;
    takeCount.store (count + 1, std::memory_order_release);
}

void DrumEngine::applyPedalValue (int value)
{
    hatValue.store (value);

    const float closedness = closednessFromValue (value);
    const float previous = prevClosedness.exchange (closedness);

    if (closedness >= 0.9f && previous < 0.6f)
        chokePad (HiHatOpen, false);
}

void DrumEngine::playTakeEvents()
{
    const int count = takeCount.load (std::memory_order_acquire);

    while (playIndex < count)
    {
        const auto& ev = take[(size_t) playIndex];

        if ((juce::int64) ((double) ev.time * replayRatio) > takePos)
            break;

        switch (ev.kind)
        {
            case TakeHit:    triggerNote (ev.a, ev.b); break;
            case TakePedal:  applyPedalValue (ev.a); break;
            case TakeChoke:  chokePad (ev.a); break;
            default: break;
        }

        ++playIndex;
    }
}

void DrumEngine::advanceTake (int numSamples)
{
    const int state = takeState.load();

    if (state == (int) TakeState::Idle)
        return;

    takePos += numSamples;

    if (state == (int) TakeState::Playing)
    {
        const double end = (double) takeLength.load() * replayRatio + takeTailSeconds * deviceRate;

        if ((double) takePos >= end)
            endTake();
    }
}

void DrumEngine::endTake()
{
    const int state = takeState.load();

    if (state == (int) TakeState::Recording)
    {
        takeLength.store (takePos);
    }
    else if (state == (int) TakeState::Playing)
    {
        // hand the pedal back to the real one
        const int live = hatValueLive.load();
        hatValue.store (live);

        if (live >= 0)
            prevClosedness.store (closednessFromValue (live));
    }

    takeState.store ((int) TakeState::Idle);
}

void DrumEngine::addMetronome (float* left, float* right, int numSamples)
{
    if (! metronomeOn.load())
    {
        metroCountdown = 0.0;
        metroBeat = 0;
        clickRemaining = 0;
        return;
    }

    const double beatSamples = 60.0 / (double) juce::jlimit (30.0f, 300.0f, bpm.load()) * deviceRate;

    for (int i = 0; i < numSamples; ++i)
    {
        if (metroCountdown <= 0.0)
        {
            metroCountdown += beatSamples;
            clickTotal = juce::jmax (1, (int) (0.03 * deviceRate));
            clickRemaining = clickTotal;
            clickPhase = 0.0;
            clickFreq = (metroBeat % 4 == 0) ? 1600.0 : 1000.0;    // accent on the first beat of four
            ++metroBeat;
        }

        metroCountdown -= 1.0;

        if (clickRemaining > 0)
        {
            const float env = (float) clickRemaining / (float) clickTotal;
            const float s = 0.3f * env * (float) std::sin (clickPhase);
            clickPhase += juce::MathConstants<double>::twoPi * clickFreq / deviceRate;
            --clickRemaining;

            left[i] += s;

            if (right != nullptr)
                right[i] += s;
        }
    }
}

//==============================================================================
namespace
{
    constexpr juce::uint32 takeMagic = 0x4b544644;   // "DFTK"
    constexpr int takeVersion = 1;
}

bool DrumEngine::saveTake (const juce::File& file) const
{
    if (getTakeState() != TakeState::Idle)
        return false;

    const int count = takeCount.load();

    if (count <= 0)
        return false;

    file.getParentDirectory().createDirectory();
    file.deleteFile();

    juce::FileOutputStream out (file);

    if (! out.openedOk())
        return false;

    out.writeInt ((int) takeMagic);
    out.writeInt (takeVersion);
    out.writeInt (takeRate.load());
    out.writeFloat (bpm.load());
    out.writeInt64 (takeLength.load());
    out.writeInt (count);

    for (int i = 0; i < count; ++i)
    {
        const auto& ev = take[(size_t) i];
        out.writeInt ((int) ev.time);
        out.writeByte ((char) ev.kind);
        out.writeByte ((char) ev.a);
        out.writeByte ((char) ev.b);
    }

    out.flush();
    return ! out.getStatus().failed();
}

bool DrumEngine::loadTake (const juce::File& file)
{
    if (getTakeState() != TakeState::Idle)
        return false;

    juce::FileInputStream in (file);

    if (! in.openedOk())
        return false;

    if ((juce::uint32) in.readInt() != takeMagic || in.readInt() != takeVersion)
        return false;

    const int rate = in.readInt();
    const float savedBpm = in.readFloat();
    const juce::int64 length = in.readInt64();
    const int count = in.readInt();

    if (rate < 8000 || rate > 384000 || count <= 0 || count > maxTakeEvents || length < 0)
        return false;

    for (int i = 0; i < count; ++i)
    {
        auto& ev = take[(size_t) i];
        ev.time = (juce::uint32) in.readInt();
        ev.kind = (juce::uint8) in.readByte();
        ev.a = (juce::uint8) in.readByte();
        ev.b = (juce::uint8) in.readByte();

        if (in.isExhausted() && i < count - 1)
            return false;
    }

    takeRate.store (rate);
    takeLength.store (length);
    bpm.store (juce::jlimit (30.0f, 300.0f, savedBpm));
    takeCount.store (count, std::memory_order_release);
    return true;
}

bool DrumEngine::startWavCapture (const juce::File& file)
{
    stopWavCapture();

    file.getParentDirectory().createDirectory();
    file.deleteFile();

    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

    if (stream == nullptr)
        return false;

    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriter::Options{}.withSampleRate (deviceRate)
                                                                                .withNumChannels (2)
                                                                                .withBitsPerSample (24));

    if (writer == nullptr)
        return false;

    auto threaded = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 65536);

    {
        const juce::SpinLock::ScopedLockType lock (writerLock);
        threadedWriter = std::move (threaded);
    }

    wavActive.store (true);
    return true;
}

void DrumEngine::stopWavCapture()
{
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> old;

    {
        const juce::SpinLock::ScopedLockType lock (writerLock);
        old = std::move (threadedWriter);
    }

    wavActive.store (false);
    old.reset();     // flushes and closes the file on this thread
}

} // namespace df
