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

    resetNoteMap();
    reverb.setSampleRate (deviceRate);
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

    const bool isNoteOn = (e.status & 0xF0) == 0x90 && e.d2 > 0;

    if (isNoteOn)
    {
        const int learn = learnPad.load();

        if (learn >= 0)
        {
            setNoteForPad (learn, e.d1);
            learnPad.store (-1);
        }

        midiQueue.push (e);
    }

    logQueue.push (e);
}

//==============================================================================
void DrumEngine::prepareToPlay (int, double sampleRate)
{
    deviceRate = sampleRate;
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
    MidiEvt e;

    while (uiQueue.pop (e))
        trigger (e.d1, e.d2);

    while (midiQueue.pop (e))
    {
        const int pad = noteToPad[(size_t) (e.d1 & 0x7F)].load();

        if (pad >= 0)
            trigger (pad, e.d2);
    }
}

void DrumEngine::trigger (int pad, int velocity)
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
    slot->gain = 0.7f * std::pow (v, curve);
    slot->pad = pad;
    slot->age = 0;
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

        for (int i = 0; i < numSamples; ++i)
        {
            const int idx = (int) pos;

            if (idx + 1 >= length)
            {
                voice.active = false;
                break;
            }

            const float frac = (float) (pos - (double) idx);
            busL[i] += (srcL[idx] + (srcL[idx + 1] - srcL[idx]) * frac) * gain;
            busR[i] += (srcR[idx] + (srcR[idx + 1] - srcR[idx]) * frac) * gain;
            pos += rate;
        }

        voice.position = pos;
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

        done += n;
    }
}

} // namespace df
