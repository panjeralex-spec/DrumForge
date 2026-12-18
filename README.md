# DrumForge (phase 3)

A drum sampler for an Alesis Nitro Mesh kit. It listens to the kit over USB-MIDI and plays your own drum samples with low latency, with per-pad volume, pitch, EQ, drive, compressor and reverb send.

Phase 1: MIDI input with learn mode and a live MIDI log, a kit picture where pads light up, velocity-layered sample kits loaded from folders, a built-in synth kit for testing, per-pad sound controls, master controls, and saved settings.

Phase 2: hi-hat pedal (closed, open and blended sounds, open hat stops when the foot comes down), hat pedal "chick", cymbal choke, ride bell, and extra pads for zones.

Phase 3: record and replay of your playing (hits, hi-hat pedal moves and chokes), takes saved to files, a metronome click, and optional WAV recording of the sound.

Not done yet: the practice modes.

## Getting the exe with GitHub (no install needed)

1. Create a new repository on GitHub (private is fine).
2. Upload everything in this folder, including the hidden `.github` folder. On the repository page use Add file, then Upload files, and drag the contents of the folder in.
3. Open the Actions tab. The "Build Windows exe" run starts by itself after the upload. The first build takes around 10 to 15 minutes because JUCE is compiled.
4. When the run is green, open it and download the `DrumForge-windows` artifact at the bottom. Unzip it and run `DrumForge.exe`.
5. Windows may show a SmartScreen warning because the exe is not signed. Choose More info, then Run anyway.

If the build fails, open the failed run, copy the red error lines, and send them over.

## Building with Visual Studio instead

1. Install Visual Studio Community (free) with the "Desktop development with C++" workload, and CMake.
2. In this folder run:

   ```
   cmake -B build
   cmake --build build --config Release
   ```
3. The exe ends up in `build\DrumForge_artefacts\Release\DrumForge.exe`.

## First run

1. Plug in the kit with the USB cable and start DrumForge.
2. Click **Audio / MIDI settings**.
   - Under MIDI inputs, tick the Nitro Mesh.
   - Under audio, pick your USB headset or DAC. Try the device types in this order for lowest latency: ASIO (needs the free FlexASIO or ASIO4ALL driver installed), then "Windows Audio (Exclusive Mode)", then "Windows Audio (Low Latency Mode)".
   - Set the buffer size as small as the sound stays clean (128 samples or lower is the target). The top right of the window shows the buffer size and the estimated latency.
3. Click a pad on screen to hear the built-in synth kit.
4. Hit your real pads. The MIDI log at the bottom shows every message the kit sends.

## Learn mode

The default notes are General MIDI guesses and may not match your module.

1. Click **Learn** (it turns orange).
2. Click a pad on the screen picture, then hit the matching pad on your kit. The note is assigned.
3. Repeat for each pad, then click **Learn** again to switch it off.

Phase 2 added three pads: **Hat open**, **Hat pedal** and **Ride bell**. Map them the same way, if your module sends separate notes for them. Pads your module does not send can simply stay unmapped.

## Hi-hat pedal

The pedal is a MIDI controller (CC 4 by default). The line of text under the buttons shows what DrumForge sees from the pedal.

1. Click **Learn hi-hat pedal**, then press the pedal up and down. The first controller message it sends becomes the pedal.
2. Move the pedal. The line should show a "percent closed" number that goes up when you press the pedal down. If it is the wrong way round, click **Invert pedal**.
3. Once the pedal has sent data, hitting the hi-hat pad plays the closed sound when the pedal is down, the open sound when it is up, and a blend of both in between.
4. Pressing the pedal down stops the open hat ringing, the same as a real hat. If your module sends a note when the pedal is pressed, map it to **Hat pedal** to play a chick sound.

If your module sends different notes for open and closed hi-hat, map those to **Hi-hat** and **Hat open** and it works with or without the pedal controller.

## Cymbal choke

1. Click the cymbal on the screen picture to select it (for example Crash).
2. Click **Learn choke**, then grab that cymbal on your kit. The first aftertouch or controller message it sends is learned, and the MIDI log shows which one.
3. Hit the cymbal, then grab it. The sound fades out in 30 ms.

Repeat for each cymbal. **Clear chokes** removes all rules. Choking the ride also stops the ride bell, and choking the hi-hat also stops the open hat.

If your module reports the choke as plain channel aftertouch, it cannot say which cymbal was grabbed, so one rule would choke whichever pad it was learned for. The MIDI log shows exactly what arrives.

## Adding sample kits

Kits live in `Documents\DrumForge\Kits`. The **Open kits folder** button opens it. Make one folder per kit and put plain audio files in it (WAV, AIFF or FLAC):

```
Documents\DrumForge\Kits\My Rock Kit\
    kick_01.wav
    snare_01.wav      quiet hit
    snare_02.wav      medium hit
    snare_03.wav      hard hit
    rim.wav
    tom1.wav  tom2.wav  tom3.wav
    hihat.wav
    hihatopen.wav
    hihatpedal.wav
    crash.wav
    ride.wav
    ridebell.wav
```

- A file belongs to a pad if its name is the pad name, or starts with the pad name and an underscore or dash. Pad names: `kick`, `snare`, `rim`, `tom1`, `tom2`, `tom3`, `hihat`, `hihatopen`, `hihatpedal`, `crash`, `ride`, `ridebell`.
- Do not name an open hat file `hihat_open.wav`. That would load into the closed hat pad. Use `hihatopen.wav`.
- Several files for one pad become velocity layers, quietest first (sorted by file name). Soft hits play the first file, hard hits the last.
- Click **Rescan kits** after adding a folder, then pick it from the list.
- Files must be single hits (one-shots). Multi-microphone formats such as DrumGizmo kits are not supported.

## Record and replay

- **Record** starts a take. Play your kit, then press **Stop**. The take is saved automatically as a `.dtake` file in `Documents\DrumForge\Takes`.
- **Play** replays the take through whatever kit and sound settings are active now, so you can hear a recording on another kit. Live playing mixes in on top.
- **Load take** opens an older take. **Open takes folder** shows the files.
- **Save WAV** (toggle): Record also writes a 24-bit WAV file next to the take, and Play writes a `replay-` WAV file. The WAV holds the drum sound only, not the click.
- **Click** (toggle) and **BPM**: a metronome you hear while practising or recording. It restarts at the start of each record or play, and takes remember their BPM.
- Takes hold up to 100000 events (hours of playing).

## The controls

- **Per pad:** volume, pitch, low shelf (120 Hz), mid peak with frequency, high shelf (6 kHz), drive, compressor, reverb send. Double-click a slider to reset it.
- **Master:** volume, velocity curve (lower values make soft hits louder), reverb room size and reverb level.
- Settings are saved automatically to `%APPDATA%\DrumForge\settings.xml`.

For a tight, dry rock sound, start with a dry kit, add some compressor and drive on the snare and kick, take the reverb send to zero, and cut a little in the low-mids on the toms.

## License

DrumForge uses the JUCE framework under its AGPLv3 option, and the bundled ASIO headers under the Steinberg GPLv3 option. That is fine for personal use. If you share the exe with other people, you also need to share this source code.
