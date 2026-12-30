# AutoDrum

Play a riff and get live metal drums on your Mac. AutoDrum listens to a dry guitar input, locks onto your tempo and follows palm-muted chugs with the kick. Let the notes ring and the drummer settles into a backing groove. The snare keeps time through rests and solos.

**[Download for Apple silicon](https://github.com/Jacobious52/AutoDrum/releases/download/v1.5/AutoDrum-1.5-macOS-arm64.zip)** · [11-second MP4 demo](https://github.com/Jacobious52/AutoDrum/releases/download/v1.5/AutoDrum-1.5-demo.mp4) · [Setup and controls](GUIDE.md) · [Release notes](https://github.com/Jacobious52/AutoDrum/releases/tag/v1.5)

![AutoDrum following a guitar riff at 68 BPM with the Forge kit, input and drum meters, and Smart kicks](docs/AutoDrum.png)

## Try it

1. Unzip **AutoDrum.app** and move it to Applications. The download requires an Apple silicon Mac with macOS 14 or newer. The app is ad-hoc signed and **has not been notarized by Apple**. If macOS blocks it, review [Apple’s guidance](https://support.apple.com/en-us/102445) or [build from source](#build-from-source).
2. Start with the listening volume low. Open the app and click **Preview** to hear the bundled Forge kit without connecting a guitar.
3. Connect an audio interface. Select the dry guitar channel and your drum output. With a Nano Cortex, choose **Dry Input 1**, keep **Guitar monitor** off for direct monitoring and send drums to **USB 1–2**.
4. Stop Preview. Choose **Groove**, **Half-time** and **Smart**, then press **Start Jam**. Allow microphone access for the interface. Play four to eight even chugs, then try a lead on the same string.
5. Press **R** to learn a new tempo or **Space** to stop. Prefer a click? Choose **Fixed** and enable **Click until first pick**. The drums take over on the first note.

## Play and record

- **Choose the kick response.** Smart backs off for leads, Follow tracks each detected attack and 16ths drives a steady double pedal. Switch between Metalcore, Breakdown, Thrash, Blast beat, Groove and Kicks only.
- **Shape the kit.** Adjust intensity, fills, humanization and punch, then use the mixer to balance the drums and cymbals.
- **Save separate tracks.** Record dry guitar and drums as WAV files plus a drum MIDI file. You can also send MIDI to an external instrument.
- **Make a video with a Nano Cortex.** Press **⌘R** to combine the whole app window, its settings, your webcam, wet guitar, drums and optional voice in a 1080p MP4. Full-window capture requires macOS 14.4 or later. Use **⇧⌘M** to mute or resume narration while recording.

The app runs locally without a DAW or internet connection. Recordings go to `~/Music/AutoDrum`. Sharing is a separate action. The demo uses a waveform in the webcam slot and a simulated guitar amp.

See the [guide](GUIDE.md) for [Nano volume and routing](GUIDE.md#balancing-drums-against-the-nano), [troubleshooting](GUIDE.md#playing-and-tuning), [video](GUIDE.md#record-a-video) and [audio recording](GUIDE.md#record-audio-and-midi).

## Build from source

On macOS, use a current Swift toolchain and Apple Command Line Tools. The app uses SwiftUI, AppKit and a C++20 audio engine. The required samples and artwork are included.

```sh
git clone https://github.com/Jacobious52/AutoDrum.git
cd AutoDrum
make
make check
make run
```

`make check` runs offline without opening a camera or audio device. The [development guide](GUIDE.md#development) covers the optional MP4 timing test and dry guitar fixtures. See the [low-string and video results](LOW-RESULTS.md) for measurements and known limitations. Very short notes can resemble mutes, and an offbeat return can take one stroke to recognize.

## Credits

Forge uses individual hits from [Big Rusty Drums by Karoryfer Samples](https://github.com/sfzinstruments/karoryfer.big-rusty-drums). See the [kit credits and CC0 dedication](Resources/Kit-Credits.txt). The [test manifest](Tools/di_sources.txt) lists the guitar sources, including [FreePats direct guitar samples](https://freepats.zenvoid.org/ElectricGuitar/clean-electric-guitar.html#FSBS_Direct) used in the demo.
