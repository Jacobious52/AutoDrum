# AutoDrum

**A live drummer for guitar on macOS.** Plug into an audio interface and play a riff. Auto style listens to your picking, chooses the groove and switches on beat one. Go from muted chugs to a gallop, open up into chords and come back to the riff at the same tempo.

**[Download AutoDrum 1.9 for Mac](https://github.com/Jacobious52/AutoDrum/releases/download/v1.9/AutoDrum-1.9-macOS-universal.dmg)** · [ZIP](https://github.com/Jacobious52/AutoDrum/releases/download/v1.9/AutoDrum-1.9-macOS-universal.zip) · [Watch Auto style](https://github.com/Jacobious52/AutoDrum/releases/download/v1.9/AutoDrum-1.9-demo.mp4) · [Watch the chorus kick in](https://github.com/Jacobious52/AutoDrum/releases/download/v1.7/AutoDrum-1.7-demo.mp4) · [Hear ten grooves](https://github.com/Jacobious52/AutoDrum/releases/download/v1.7/AutoDrum-1.7-grooves.m4a) · [Setup guide](GUIDE.md)

One download for **Apple silicon and Intel**, macOS 14 or newer. Includes the Forge drum kit, a boosted 5153 high-gain NAM A2 capture and three mic blends of a 4×12 cabinet. The installed app works offline without a DAW, plugin or account.

![AutoDrum playing a gallop in the Metal and rock range with the tempo locked.](docs/AutoDrum.png)

## Install

1. Open the DMG, drag **AutoDrum** to **Applications**, eject the disk image and launch the app from Applications. If you downloaded the ZIP, unzip it and move the app to Applications.
2. The app is ad-hoc signed and **has not been notarized by Apple**. If macOS blocks the first launch, review [Apple’s guidance](https://support.apple.com/en-us/102445). For a download you trust, try opening it once, then look in **System Settings → Privacy & Security → Open Anyway**. You can also [build from source](#build-from-source).
3. Keep your listening volume low and click **Preview** to try the drums. Stop Preview before starting a live jam. macOS asks for microphone access when you use an audio interface.

## First jam

Select your device and the channel your guitar is plugged into under **Guitar**. Choose the device and channels feeding your headphones or speakers under **Drum output**. The app can use the same interface for both.

| Your setup | Guitar monitor | What to do |
| --- | --- | --- |
| Guitar plugged straight into an interface | **NAM** | Use the instrument or Hi-Z input. Turn off hardware direct monitoring. Open **Amp settings** for gain, presence, noise gate and cabinet. |
| Pedal, amp or interface you can already hear | **Off** | Leave hardware monitoring on. One guitar input is enough. |
| One cable from an effects unit you want to hear through the Mac | **Input** | Choose the channel carrying your tone and turn off hardware monitoring. |
| Dry guitar and a separate effects return | **Off** or **FX** | Choose the dry input for the drummer. In **Setup → Routing**, select the separate mono or stereo return. |
| Nano Cortex | **Off** | Select **Dry Input 1**. Drums bypass the effects on USB 1–2. Video defaults to the wet guitar on 3–4. See [Nano mix](GUIDE.md#balancing-drums-against-the-nano). |

Turn on **Auto style** beside Drummer, select **Auto** tempo and **Smart** kicks, leave **Lock tempo** on and press **Start Jam**. Repeat your riff. Kicks start with your picking. Auto listens for the pulse, then holds it through rests and leads. Use **÷2** or **×2** to correct the tempo mid-jam. Either button switches to Fixed without a new count-in.

**Smart** reacts even with Auto sections off. Try tight palm mutes, open chords, a held note and a return to chugging. Listen for tighter hats, a ride or bell as the chords open up, and extra space under leads. **Half-time** gives fast chugs a heavier backbeat. **R** relearns the groove. **Space** stops the jam.

Prefer a click? Select **Fixed** and **Click until first pick**. The drums take over when you play.

## Let your riff choose the style

**Metal & rock** includes both gallops, British metal, breakdowns, thrash, blast beats, groove, metalcore, classic rock, hard rock and punk. The range menu above the kit also offers **Metal only** and **All styles**. All styles adds funk, blues shuffle, new wave and reggae.

Watch **Drummer** for the current style and what triggered it. A clear change can land after a bar. Ambiguous patterns take longer. Press **H** to hold a favorite style through the next part, and **H** again to resume. Smart keeps following your picking. Lock tempo and Hold style work independently.

Auto style starts on for new installations. Updating keeps your current settings. **A** toggles Auto style and restores your manual arrangement when you turn it off. **Preview** plays Groove while Auto style is on. Use **Start Jam** to try it with a guitar.

## Set your own verse and chorus

Turn off **Auto style** to bring back **Auto sections** and your saved pair.

1. Choose **British metal** under **Drummer**. Select **Smart** for reactive kicks or **Band** for the drummer’s own kick part.
2. Click **Auto sections → Listen** above the kit. The automatic pairing gives you **Gallop** for the chorus. Choose any other chorus from the menu.
3. Play a steady opening riff, then switch to ringing chords or a busier gallop. Listen can change parts on beat one or beat three. Return to the opening feel to bring the verse back.

For a half-time riff with a bigger chorus, try **Breakdown → Metalcore**. To keep a steady snare through the change, try **Groove → Same style · Lift the kit**.

Listen responds to your picking and can miss a subtle change. For a predictable arrangement, switch every **4, 8 or 16 bars**. **Preview** demonstrates Listen with four bars of each part. Auto sections starts off and remembers your choice.

[Download the interactive sampler](https://github.com/Jacobious52/AutoDrum/releases/download/v1.7/AutoDrum-1.7-styles.html) and open it in a browser to compare all 16 styles offline. The [style guide](GUIDE.md#drum-styles) covers kick patterns, section pairings and fills.

## Play and record

- Use **[** and **]** to change styles. Press **F** to cue or cancel a fill. **Follow** matches individual picks and **16ths** runs steady double pedal. Adjust punch, intensity, fills, timing and the kit mixer.
- **Record** saves the selected guitar input before NAM, stereo drums and drum MIDI. Send MIDI to an external instrument if you prefer.
- **Video** or **⌘R** combines the app window, settings, webcam, guitar, drums and optional voice into one 1080p MP4. Choose **MP4 guitar** for input, NAM or a configured return. **⇧⌘M** mutes or resumes voice. Full-window capture requires macOS 14.4 or newer.
- Takes stay in `~/Music/AutoDrum` until you share them. The Auto style demo runs a 15-bar exercise made from CC0 guitar strikes through the bundled amp. A waveform fills the webcam slot.

See [interface routing](GUIDE.md#first-jam), [amp settings](GUIDE.md#nam-amp), [troubleshooting](GUIDE.md#playing-and-tuning), [video](GUIDE.md#record-a-video) and [audio recording](GUIDE.md#record-audio-and-midi).

## Build from source

Use a current Swift toolchain and Apple Command Line Tools on macOS. The first build downloads checksum-pinned [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) and Eigen archives. The downloads are cached under `.build/deps`. Subsequent builds and tests can run offline.

```sh
git clone https://github.com/Jacobious52/AutoDrum.git
cd AutoDrum
make -j4
make check
make run
```

`make check` tests the amp, routing, detector, groove and recording taps without opening audio devices. The [development guide](GUIDE.md#development) covers universal packaging, MP4 timing tests and optional guitar fixtures. See [test results and limitations](TESTING.md). Very short lead notes can resemble mutes, and a return to chugging can take one stroke to recognize.

## Credits

- The [Boosted EVH 5153 capture by @pippress](Resources/Amp-Credits.txt) runs on [NAM Core](https://github.com/sdatkinson/NeuralAmpModelerCore/blob/98e6836298529c130241c3a54fc990a2c841f3ec/LICENSE). The cabinet uses three [Jester Dyne speaker impulse responses](Resources/Cabinet-Credits.txt). Dependency notices ship inside the app.
- Forge uses hits from [Big Rusty Drums by Karoryfer Samples](https://github.com/sfzinstruments/karoryfer.big-rusty-drums). See the [kit credits and CC0 dedication](Resources/Kit-Credits.txt).
- The [test manifest](Tools/di_sources.txt) lists the guitar sources, including [unfa’s CC0 drop-D guitar jam](https://freesound.org/people/unfa/sounds/182803/) in the 1.7 demo.
