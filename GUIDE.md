# AutoDrum guide

[Download AutoDrum](https://github.com/Jacobious52/AutoDrum/releases/latest) · [First jam](#first-jam) · [Drum styles](#drum-styles) · [Auto style](#auto-style) · [Auto sections](#auto-sections) · [NAM](#nam-amp) · [Nano Cortex](#first-jam-with-nano-cortex) · [Troubleshooting](#playing-and-tuning) · [Video](#record-a-video) · [WAV and MIDI](#record-audio-and-midi) · [Development](#development)

## First jam

The [Mac download](https://github.com/Jacobious52/AutoDrum/releases/download/v1.9/AutoDrum-1.9-macOS-universal.dmg) supports Intel and Apple silicon on macOS 14 or newer. Drag **AutoDrum** into **Applications**. See [installation and first launch](README.md#install).

1. Start with your listening volume low. Connect the interface to your Mac. For a guitar plugged straight into the interface choose an instrument or **Hi-Z** input. A pedal or modeller can also feed one input.
2. Under **Guitar**, choose the interface and the physical input you used. Some drivers also show a name such as *Instrument*. Use a dry signal if available. Heavy compression, distortion and delay on the only input can make pick detection less accurate.
3. Choose **Drum output** and the channels feeding your headphones or speakers. Start with **Outputs 1–2**. For one speaker you can select a single mono output. Click **Preview** to test the kit and click **End Preview** before playing.
4. If you already hear the guitar, leave **Guitar monitor → Off**. If the guitar is plugged straight in, turn off direct monitoring on your interface and select **NAM**. Use **Input** to hear an existing pedal sound through the Mac. Input and NAM play through the same output as the drums.
5. Turn on **Auto style** beside Drummer. Start with **Metal & rock**, **Auto** tempo, **Lock tempo** and **Smart** kicks. Press **Start Jam** or **Space** and allow microphone access. macOS uses this permission for audio interfaces. Check that **Input level** moves with your playing and the **Pick** light flashes. Repeat the riff for a bar or two.
6. Once the tempo locks, let notes ring or pause for a beat. **R** resets the downbeat. **Space** stops the kit and releases the inputs.

### Interfaces and external effects

Open **Audio settings → Routing** with the gear button or **⌘,**. Stop playback before changing devices. Selecting an interface with outputs also selects it for playback. Choose another output afterwards if needed. If the interface disconnects, the jam stops. Check the selected devices before restarting.

| Guitar signals entering the Mac | Guitar input | Separate FX return |
| --- | --- | --- |
| One dry guitar cable into input 1 | Input 1 | None |
| One processed signal from a pedal into input 2 | Input 2 | None |
| Dry input 1 plus mono pedal tone on input 2 | Input 1 | Mono · Input 2 |
| Dry input 1 plus stereo effects on inputs 3 and 4 | Input 1 | Stereo · Inputs 3–4 |

A return here is an **extra input on the same interface** carrying an already processed signal. AutoDrum reads that input for monitoring or video. It does not send guitar out to an effects loop. Leave the return at **None** if you only have one cable, even when you use effects.

With a separate return configured, choose **FX** for software monitoring, or **Off** if the hardware already plays that signal. Keep mix and loopback channels out of the guitar and FX inputs so the drums cannot feed back into the detector. For the optional voice track, use a separate microphone such as the Mac's built-in mic.

## NAM amp

**Guitar monitor → NAM** runs the [Boosted 5153](Resources/Amp-Credits.txt) on [Neural Amp Modeler A2](https://www.neuralampmodeler.com/post/architecture-a2) inside AutoDrum. The default uses the full-size high-gain amp capture into a separately recorded [4×12 cabinet](Resources/Cabinet-Credits.txt) with two dynamic microphones. Click **Amp settings** or open **Audio settings → NAM amp**.

Start with a dry guitar in the instrument input. If you already hear a guitar amp or pedal through the interface, leave the monitor off to avoid doubling it. The NAM signal can still go into a video by choosing **MP4 guitar → NAM** when the selected input is dry.

- **Input gain** starts at +3 dB. Lower it for hotter pickups or for more definition on chords. Use **Guitar level** in the main window to change loudness without changing the drive.
- **Presence** starts flat at 0 dB and adjusts the attack and upper mids. Back it off for a smoother top end.
- **Noise gate** starts at −57 dB and mutes amp noise between notes while the cabinet rings out. Lower it for sustained leads or move it to −80 dB to disable it. **Threshold** in the main window controls the drummer.
- Choose **4×12 Dual mic** for the stock sound, **4×12 Bright** for extra attack or **4×12 Dark** for a smoother top. Try **A2 Lite** on slower Macs. Stop playback to change the mic blend or model size.

This version has one stock model with three cabinet filters. It does not load external profiles. AutoDrum runs the model at 48 kHz, converting the guitar signal internally at other interface rates. The detector and separate WAV capture always receive the original selected guitar input.

## First jam with Nano Cortex

1. Plug your guitar into the pedal's instrument input and connect the pedal to the Mac by USB. Leave the Nano's usual guitar monitoring on.
2. Select **Nano Cortex → Dry Input 1** under Guitar. Keep **Guitar monitor → Off** so you hear only the pedal's guitar tone.
3. Set **Drum output → Nano Cortex**. Start with the physical listening volume low. Click a drum to test a single hit or press **Preview** to hear a sample groove. Stop Preview before starting live input.
4. For automatic changes, try **Auto style → Metal & rock** with **Lock tempo** on. For a specific heavy backbeat, choose **Groove** manually and **Half-time** tempo. Press **Start Jam** or **Space**. Allow microphone access if prompted. macOS uses this permission for USB audio interfaces too. Start with four to eight even chugs.
5. When the header shows **Tempo locked**, try a lead on the same low string. Let the notes ring and watch **Smart** switch to **Lead** as the kick makes space. Go back to palm mutes to bring the double pedal back in. The snare keeps time throughout.
6. Press **R** to learn a new groove. **Space** stops the kit and closes the input.

AutoDrum routes drum playback to USB 1–2. On a Nano these are labeled *To Output 1L* and *To Output 2R*. USB 3 is the reamp input and is excluded from the menu. See [Neural DSP's USB routing guide](https://neuraldsp.com/getting-started/using-nano-cortex-as-an-audio-interface). The drums bypass the pedal's effects. Any amplifier downstream of the Nano can still color both sounds. For a separate drum path, select MacBook Pro Speakers or another output. No change to the system default input or output is needed.

## Balancing drums against the Nano

**Drum level** goes from silence to 400%. The center mark is 100%. Double-click to return there. Try 200% for about +6 dB of gain. The maximum adds about +12 dB before the compressor and peak control, so the actual loudness increase depends on the beat. These controls affect the live drums, Preview and the recorded drum WAV. They leave the guitar input, direct pedal tone and MIDI velocities alone.

**Punch** defaults to 60%. It emphasizes the initial attack and body of the kick, snare and toms, then tightens their tails. It leaves the cymbal samples alone. Set Punch to 0% to bypass this shaping. Use **Mixer** to rebalance individual groups.

### Keep direct guitar monitoring

For a guitar that overpowers the drums, **lower Capture Volume** first. On the pedal, hold **CAPTURE** for two seconds until the LED rings blink slowly. In this mode **LEVEL** adjusts the active capture. Match the LED position, then turn down and press **EXIT**. Leave AMOUNT alone to keep your noise gate unchanged. Try a 6–12 dB reduction using the Capture Volume slider in the Neural Capture Library in Cortex Cloud. Test before saving over a preset. The regular LEVEL control changes both sounds. The capture must be active for this adjustment to work.

Leave **Guitar monitor → Off** for this setup. If more USB level is needed, check **Cortex Cloud → Nano Cortex → Settings → USB Playback Volume**. The factory value is −6 dB. Raising this toward 0 dB raises *all* USB playback. Start with listening volume low. AutoDrum cannot measure the final mix at the speaker.

### Use the optional wet fader

For independent volume control from the Mac, select the Nano as both devices and **Dry Input 1** for detection. Stop playback. In Cortex Cloud → Settings → Monitoring Options, switch **Mute Guitar Output** on and leave **Mute Guitar Input** off. Then select **Nano mix → Enable Wet** in AutoDrum. Press **Start Jam** and adjust **Wet guitar**. It starts at −9 dB. Enabling Wet in AutoDrum does not change the pedal settings.

This adds the Nano’s processed stereo return from inputs 3–4 after the drum mix. Playback goes only to USB 1–2. The detector and recorded guitar remain dry and the drum WAV stays separate. Software monitoring adds a USB round trip. Without the pedal mute, you would hear two copies of the guitar. With the mute on, guitar monitoring through these outputs needs a live jam. To return to direct monitoring, select **Off** in AutoDrum and disable **Mute Guitar Output** on the pedal.

See [Neural DSP’s manual](https://neuraldsp.com/manual/nano-cortex) for Capture Volume, Monitoring Options and USB Playback Volume, and [the interface guide](https://neuraldsp.com/getting-started/using-nano-cortex-as-an-audio-interface) for the dry and processed channels.

## Playing and tuning

| If you hear or see this | Try this |
| --- | --- |
| No drum sound | Stop, click an on-screen drum and check the output meter. Check the selected outputs, Drum level, Mixer and interface playback volume. |
| No input meter while playing | Check the cable, guitar volume, input gain and selected channel. Check System Settings → Privacy & Security → Microphone → AutoDrum. |
| Missed quiet picks | Move Threshold left from −40 dB, a few dB at a time. The white mark is the threshold. |
| Noise or ringing triggers kicks | Move Threshold right. Use the dry signal. Compare the Pick light to your playing in Kicks only mode. |
| Half or double tempo, or unexpected accents | Click **÷2** or **×2** to correct the speed and hold it in Fixed. Use **T** to tap a different tempo. If the downbeat is wrong, press **R** and come back in on beat one. |
| Drums keep going after you finish | Press **Space** to stop. In Auto or Half-time, turn **Lock tempo** off to have silence reset the kit automatically. |
| No click before the first note | Choose **Fixed**, enable **Click until first pick**, check **Mixer → Metronome** and **Drum level**, then press **Start Jam**. Preview skips the click. |
| Style keeps changing when you want one groove | Press **H** to hold the current style. Smart still follows the guitar. Click the style name to choose a specific part. |
| Can't find Auto sections | Turn off **Auto style** beside Drummer. Your previous verse and chorus settings return. |
| Audible lag | Use one interface for both devices. Try 64 samples in **Audio settings → Buffer & MIDI**. A smaller buffer reduces one source of delay. Actual latency also depends on converters and drivers. |
| Pops, dropouts or a warning triangle | Stop and try a 256-sample buffer or A2 Lite. With Device default selected the app leaves the buffer untouched. |
| Interface disconnected | Reconnect, check both device names and restart the jam. The app stops on disconnect. |

### Tempo and rests

**Auto** learns a 4/4 pulse between 75 and 220 BPM. **Half-time** uses half that tempo. For even chugs about 220 ms apart, expect around 68 BPM in Half-time. Groove puts the main snare on beats two and four, once per eight chugs at this pace. The BPM displayed before the first notes is a reference for choosing between possible tempos.

Start with the main pulse of your riff. On a loose or syncopated start, Auto compares the timing of your strokes with the way the guitar sound repeats across a bar. It listens for note decay to help distinguish slow muted eighths from fast quarters. In Smart, you can hear kicks and light cymbal strokes as it works out where to put the snare. Repeating the phrase gives it more evidence.

The same guitar strokes can fit two speeds. **÷2** and **×2** halve or double the current reading and switch to Fixed. They preserve your place in the bar and the learned verse. For example, use **÷2** to correct 180 to 90 BPM without another count-in. Buttons outside the Fixed range of 37.5–260 BPM are dimmed. To listen for a new tempo, select Auto again.

**Lock tempo** is on by default for Auto and Half-time. Kicks start immediately. Four clear chugs can set the clock. An ambiguous opening can take a couple of bars. Once locked, changes to your picking affect the kicks while the tempo and bar stay steady. Press **R** to start again. Switching to another automatic mode also resets the groove. Turn Lock tempo off for continuous tempo following and automatic stops during pauses. Smart holds the existing tempo under a recognized lead even with Lock off. Following resumes when the riff returns. Turn Lock tempo back on mid-riff to hold the current speed.

**Fixed** uses the BPM arrows, dragging the number or tapping **T** on quarter notes. Choose it before starting a jam to hear a metronome with beat one accented. Listen for as many bars as you like. Your first detected pick brings in the kit on the same beat grid. The kit continues through rests. Press **R** to return to the click. Turn **Click until first pick** off to start in silence and have your first pick mark beat one. Switching to Fixed while the kit is already playing holds its current BPM without a new count-in.

**Mixer → Metronome** controls the click level. Drum level also changes its volume. The click goes to the selected output and stays out of the guitar WAV, drum WAV and MIDI. Recording during the click preserves the time before the first drum hit.

## Drum styles

### Auto style

Press **A** or click **Auto style** beside **Drummer**. This is on for a first installation. An upgrade keeps your existing arrangement. Choose a range above the kit or in the style browser.

| Range | What the drummer can play |
| --- | --- |
| **Metal & rock** | The eight metal styles plus Classic rock, Hard rock and Punk. This is the default range. |
| **Metal only** | Metalcore, Breakdown, Groove, British metal, Gallop, Reverse gallop, Thrash and Blast beat. |
| **All styles** | Adds New wave, Funk, Blues shuffle and Reggae to Metal & rock. Kicks only always requires a manual choice. |

Press **Start Jam** and repeat a riff. The drummer uses your opening strokes while learning the tempo. When the pattern is unclear it starts with Groove. **Preview** also plays Groove because it has no guitar input.

Try separated palm mutes, switch to long–short–short picking, reverse it and let a few chords ring. The line below the style name tells you what the drummer heard. “Hearing…” is a possible change. Auto checks the end of the bar before it commits. A clear pattern can change the part after one bar. More ambiguous changes, Thrash and Blast beat need repeated evidence.

**H** holds the current style until you resume, change the range, restart with **R** or stop. **Lock tempo** holds the pulse, so you can change styles without changing speed. Each groove still has its own snare placement. For instance, Breakdown puts the snare on beat three. With **Smart**, a returning chug run can bring the foot back before the hands change on beat one.

Auto listens to attack spacing, sustain and low-frequency energy from the selected guitar input before NAM. It does not look up songs. Short leads can resemble mutes and loose strums can hide a gallop. A dry signal and a few beats of repetition help. If a riff starts entirely offbeat or uses equal triplets, set **Fixed** with the click to give the drummer a downbeat.

### Choose a style

Click the style or **Waiting for guitar** under **Drummer**. The small bars show the first bar of the kick part, grouped by beat. Selecting a row or pressing **[** or **]** returns to manual control. Click **Preview** to listen, then try another style. **Set BPM** switches to Fixed at the style’s suggested speed. Simply choosing a style leaves the tempo alone.

<img src="docs/Styles.png" width="538" alt="Style browser with Auto style, a range selector and the opening kick pattern for each style">

| For this feel | Try |
| --- | --- |
| New Wave of British Heavy Metal | **British metal** for ride bell accents and short double kicks. **Gallop** plays long–short–short. **Reverse gallop** plays short–short–long. |
| A heavy backbeat | **Groove** for ghost notes or **Breakdown** for a half-time snare on beat three. **Metalcore** uses hats, ride and china accents. |
| A fast riff | **Thrash** moves the snare to the offbeats. **Blast beat** fits snare strokes between eighth notes. **Punk** drives straight through with open hats. |
| Rock and pop | **Classic rock** puts the snare on two and four. **Hard rock** adds a deeper snare and floor tom. **New wave** has a four-on-the-floor kick, offbeat hats and short tom answers. |
| A different pocket | **Funk** has tight hats and ghost notes. **Blues shuffle** divides each big beat into three in 12/8. **Reggae** leaves beat one open and puts kick and snare together on three. |

In a jam, change styles with **[** and **]** or click one in the browser. The last choice before beat one wins. Choose the playing style again to cancel. The shortcut skips **Kicks only** during a jam because that mode resets the clock. In Preview the chosen style starts immediately. For a quick listen without the app, [download the interactive sampler](https://github.com/Jacobious52/AutoDrum/releases/download/v1.7/AutoDrum-1.7-styles.html) and open the file in a browser.

### Auto sections

Turn off **Auto style** to use a specific verse and chorus. Switching Auto style back on parks this pair and the section length until you return to manual control.

Click **Auto sections** above the kit. This feature starts off. Choose a verse under **Drummer** and leave the chorus on **Auto** to use its partner. For example, **British metal → Gallop**, **Gallop → Reverse gallop** and **Classic rock → Hard rock**. Blues shuffle and Reggae keep their distinctive pulse. Pick a specific chorus to keep it when changing the verse. **Same style** opens up the cymbals and accents without replacing the groove.

<img src="docs/Sections.png" width="434" alt="Auto sections set to Listen with Gallop for the verse and Reverse gallop for the chorus">

**Listen** lets your guitar cue both changes. Try this without a footswitch.

1. Select **Groove**, **Auto**, **Lock tempo** and **Smart**. Enable **Listen**. Play your main riff for a few bars. Listen starts learning while Auto finds the tempo. The button changes from **Learning riff** to **Verse · Listen**.
2. Open up into ringing chords, dig in for several beats, play a denser riff or move into a gallop. **Verse → Chorus** means the change is queued for beat one. A clear change at a four-bar boundary, or a lift continuing from the previous bar, can bring in the new part on beat three. Groove pairs with Gallop by default.
3. Return to the opening groove to cue the verse. A single accent, a rest or one held note keeps the current section. Press **R** to start over and teach a new verse.

For a heavy half-time snare that opens into a straight backbeat, choose **Breakdown** and **Auto · Metalcore**. To keep the same snare pattern, choose **Groove** and **Same style · Lift the kit**. Smart can change the cymbals sooner than the full section change. The drummer needs to hear you play the new part before it can react.

Listen uses the input before the built-in amp. It can read a new riff or a slow, even low-string melody as a chorus, or miss a subtle change with heavily compressed input. For a long solo, you can leave Auto sections off and let Smart handle the kicks and cymbals. **4 bars**, **8 bars** and **16 bars** alternate the two parts regularly, starting with the first full bar of drums. The metronome count-in is separate. In **Preview**, Listen demonstrates four bars of each part without opening the guitar input.

Section changes keep the current tempo mode and kick setting. Use Lock tempo or Fixed to prevent the speed drifting. The recording follows the audible style. [Watch the 23-second demo](https://github.com/Jacobious52/AutoDrum/releases/download/v1.7/AutoDrum-1.7-demo.mp4) to hear British metal change to Gallop near 10 seconds and return near 18.

**Fills** adjusts automatic turnarounds. Smart shortens ordinary fills under busy chugs and leaves space in rests. Set Fills to zero for clean section changes. **F** or **Fill** queues a single fill for the next beat four, even with that slider at zero. Press again to cancel before the fill starts. Requests during beat four go to the following bar.

### Kick pattern

- **Smart** follows palm mutes in metal styles. In rock, punk, new wave, funk, shuffle and reggae it accents the style’s kick placements so a busy strum leaves space for the groove. It eases off for leads.
- **Follow** plays a kick for each detected attack. The other drum parts keep time during rests when the tempo is locked.
- **16ths** runs continuous straight double pedal once the groove starts, even against the shuffle.
- **Band** plays the drummer’s own kick part through riffs, leads and rests. This is a good way to hear a complete gallop or keep a one-drop groove.
- The **Kicks only** style bypasses tempo, metronome and accompaniment and plays just the detected attacks.

### How Smart follows the riff

Smart reacts in a single style even with Auto sections off. Try **Groove** with a repeating riff, then palm mute it, let the chords ring and leave a gap. Watch the line under **Kick pattern**.

| What you see | What to listen for |
| --- | --- |
| **Riff** | Metal kicks follow the pick. A recurring offbeat next to a gap can pick up a cymbal accent. |
| **Muted** | Tight hats in Groove, Breakdown and Metalcore. The foot keeps up with fast chugs. |
| **Open** | Wider cymbals and more weight on the main strokes of ringing chords. |
| **Rest** | The kit backs off and the locked beat keeps going. |
| **Lead** | The drummer plays a backing pattern so the foot leaves room for the line. |

### Playing lead with Smart

Start with a steady riff. Detected chugs drive the metal kick immediately. A high accent in a low riff usually leaves the drummer following the chugs. Several ringing notes, a climb up the neck or a fast run can switch the label to **Lead**. The first few notes can still get kicks while the drummer listens. The Pick light keeps showing guitar attacks in both states.

In **Lead**, the kick plays against the existing snare and cymbal pulse. A repeated offbeat from a sparse riff can carry into alternating bars. A clear low stroke after a high solo can bring the kick back before the label switches.

On low strings, Smart compares the attack, sustained energy, periodicity and decay of the note. This lets you repeat a ringing low note or descend into the bass register without a kick on each pick. Stopping a low lead with a palm mute can take the first stroke to identify. Very short notes can resemble palm mutes. Sustained chords can also move the drummer into the sparser lead pattern. **Follow** always tracks the individual attacks, including low notes.

**Intensity** changes how hard the drummer plays. In the original metal grooves the kick adds syncopated accents under a lead at about 30%, pickups around 60% and short doubles above 82%. Other styles use their own variations, including quieter snare taps and extra hats. The main snare stays in place through a fill. After a sustained solo, listen for a crash or china on the way back to the riff.

### Monitoring

**Preview** uses an internal pattern and the selected reference BPM. It does not open guitar input. Click the kit to audition individual voices. Option-click the hi-hat for open hats or the ride for the bell. Mixer balances the four groups. **Input** and **NAM** monitor the selected channel through the Mac. Use headphones with microphones. Built-in mic monitoring is disabled to reduce feedback.

**Audio settings → Buffer & MIDI** requests the selected live buffer size from Core Audio while playing, then restores the previous value on normal stop if unchanged. A device may choose a different size. Changes can affect other apps sharing that device. The header shows the actual callback frame count during playback. A split route uses a small adaptive stereo buffer to account for independent hardware clocks.

## Record a video

[Download the 11-second walkthrough](https://github.com/Jacobious52/AutoDrum/releases/download/v1.6/AutoDrum-1.6-demo.mp4) to see the full window, kit mixer and Audio Settings in the exported MP4. The demo uses a waveform in the webcam position, the bundled NAM amp and the live Forge kit.

1. Select the guitar input and output in the main window. If you have a separate effects return, set that up in **Routing** first.
2. Click **Video** or press **⌘R**. The default **App + camera** keeps the complete app visible alongside the webcam and a close-up of the live kit. Open the mixer or Audio Settings to demonstrate them. Keep the main window open. The recorder captures AutoDrum's window and its child panels, including the cursor. Other apps and your desktop stay outside the clip.
3. Choose your webcam and **MP4 guitar**. Auto uses NAM when you monitor with NAM. With monitoring off it uses a configured return, otherwise the guitar input. Choose a specific input, NAM or return to override this for video. For narration, turn on **Include voice** and choose a microphone such as MacBook Pro Microphone. The voice feed goes only to the video mix. A room mic can still hear your speaker. Use headphones or a close mic for better separation.
4. Click **Start preview**. Approve the requested camera and microphone permissions. macOS requires Microphone access for the USB interface even if voice is off. The preview starts a live jam if needed. Play and speak to check all three meters, then adjust the recording trims. Double-click a trim to reset it. The trims leave your live monitoring levels unchanged.
5. Click **Record video**. The setup window closes and the transport shows elapsed time. If voice is enabled, click **Mic** or press **⇧⌘M** to mute or resume it without interrupting the guitar or drums.
6. Click **Stop video** or press **⌘R** to finish. You can also stop the entire jam with Space. Use the player, **Show in Finder**, **New clip** or **Share**. Video Stop leaves a pre-existing jam running and ends a jam started by the preview.

Choose **Large camera** to put the full window in a corner of a larger camera view. The **Kit inset**, **Camera only** and **App only** layouts cover other framing options. App only leaves the camera off and can still include voice. Window capture requires macOS 14.4 or newer. Changing sources or layout ends preview so you can check the new selection before restarting it.

AutoDrum writes one dated 1920 × 1080 H.264 MP4 with stereo AAC in `~/Music/AutoDrum`. Allow about 60 MB per minute. Choose the interface input, NAM or an FX return. The source is fixed when recording starts. It mixes with the drums and optional centered mic. The click and extra monitor copies stay out of the file. NAM has its own recording trim, initially −6 dB. For a Nano Cortex on Dry Input 1 with direct monitoring, Auto selects the [wet stereo USB inputs 3–4](https://neuraldsp.com/getting-started/using-nano-cortex-as-an-audio-interface).

The voice microphone never feeds the drum detector. Audio samples set the time base. Camera and mic capture timestamps are mapped onto that clock, with a short recording buffer to absorb late packets. Monitoring bypasses that buffer. Sharing requires a separate action. Video accepts 44.1, 48, 88.2, 96, 176.4 and 192 kHz interface audio and encodes AAC at 44.1 or 48 kHz.

## Record audio and MIDI

During a live jam, click **Record** to begin a new audio take. Click it again or stop the jam to finish. The folder button opens `~/Music/AutoDrum`. Each dated folder contains three files.

- `Guitar.wav` — mono, 24-bit, selected interface channel before software monitoring. Dry Input 1 gives you a DI for reamping.
- `Drums.wav` — stereo, 24-bit, with kit mix and Drum level applied.
- `Drums.mid` — channel 10, 960 ticks per quarter. The file uses a constant tempo taken at the start of recording and preserves performed hit times. Import at the file tempo with time stretching off to align with the WAVs.

The audio recorder and video recorder work separately. At 48 kHz allow roughly 26 MB per minute for audio takes. End a take before the stereo WAV reaches 4 GB (roughly four hours at 48 kHz). A recording stops with a warning if writing cannot keep up.

For an external drum instrument, enable **Send drum MIDI** under **Audio settings → Buffer & MIDI** and select **AutoDrum Drums** as the instrument track input. The internal Drum level can be turned down independently of MIDI. Check drum mapping in your instrument.

## Development

SwiftUI/AppKit frontend with a C++20 engine and Apple's AUHAL and CoreMIDI APIs. The first build uses curl to retrieve [pinned NAM Core and Eigen sources](Tools/prepare_nam.sh). It checks the SHA-256 of each archive before extraction. The app bundles the model, speaker filters, kit and notices. Run from this directory on macOS with a current Swift toolchain and Command Line Tools.

```sh
make -j4
make check
make run
```

To check a saved dry track against the half-time Groove setting, run `make replay TAKE="/absolute/path/to/Guitar.wav"`. This prints the detected timing and hits. It does not open an audio device or write to the take.

To replay a dry take with Auto, Smart, Groove and Listen, use

```sh
make replay TAKE="/absolute/path/to/Guitar.wav" REPLAY_ARGS="-40 140 1 4 0 1 -1"
```

Arguments are threshold in dB, reference BPM, kick mode, verse style, tempo mode, section mode, chorus style and an optional Auto style range. The last three numbers above select Auto tempo, Listen and Same style. Add a final `1` for Metal & rock, `2` for All styles or `3` for Metal only. For example, `REPLAY_ARGS="-40 140 1 4 0 0 -1 1"` selects Auto tempo, Smart and Metal & rock. See [Bridge.h](Sources/Bridge.h) for the style and reason IDs. Output includes tempo decisions, playing changes and the position of each style switch.

Quit the app before rebuilding. `make` packages and ad-hoc signs the bundle for local use. macOS can ask for microphone or camera access again after a rebuild. `make check` tests the detector, clock, sampler, device selection, split audio, NAM, takes and video sources without opening audio devices. See [1.9 test results](TESTING.md). `make devices` lists visible hardware and tests silent output for one second, preferring the Nano. It does not open input. Tests write under `.build/`.

`make package` creates an ad-hoc signed universal DMG and ZIP in a fresh folder under `.build`. Both Intel and Apple silicon SDK support are needed. It leaves the running app alone.

`make check-clip` uses the macOS encoder, Python 3 and FFmpeg to create and decode an offline MP4. The test checks a simulated 15-minute clock drift, mute transitions, stereo channel separation, a mic with a different sample rate, delayed camera frames and audio-to-video timing. It never opens the physical devices. Use `make check-clip-rates` to repeat it at all six supported video input rates.

The app uses 86 stereo one-shots with two dynamics and three or four alternates per articulation. Forge is mixed from [Big Rusty Drums by Karoryfer Samples](https://github.com/sfzinstruments/karoryfer.big-rusty-drums) under CC0. See [kit credits](Resources/Kit-Credits.txt). Optional tools in `Tools/` rebuild the sample pack and render the custom kit pieces and icon. The audio scripts use Python 3, NumPy, SciPy, curl and FFmpeg. They are unnecessary for normal builds.

### Optional real-guitar tests

See the [low-string and video checks](LOW-RESULTS.md) for AutoDrum 1.5, the [Smart kick comparisons](SMART-RESULTS.md) for 1.4 and the [earlier detector tests](DI-RESULTS.md) for 1.3.1. These tests pass local audio through the same C++ detector, tempo tracker, drummer and Forge kit used in a jam. They do not open the interface or play through the speakers.

To run the optional tests with guitar recordings, set up the sample library once. It uses `uv`, Python 3.11, `curl` and `bsdtar`. The download command checks each file against the [CC0 source list and checksums](Tools/di_sources.txt). Allow about 240 MiB for downloads plus space for extraction and Python packages.

```sh
uv venv --python 3.11 .build/di/env
uv pip install --python .build/di/env/bin/python numpy==2.4.6 scipy==1.17.1 soundfile==0.14.0
make fetch-di
```

Run any of these checks offline from the project folder. `make check` still works without this setup.

```sh
make check-di
make check-di DI_ARGS="--sweep"
make check-di DI_ARGS='--take "/absolute/path/to/Guitar.wav"'
make check-smart
make check-smart DI_ARGS="--groove"
make check-pulse
make check-pulse DI_ARGS="--extended"
make check-sections
make check-sections DI_ARGS="--extended"
make check-styles
make check-styles DI_ARGS="--extended"
make check-low
make check-low DI_ARGS="--groove"
make check-low DI_ARGS="--thrash"
```

The first command runs both sets of recordings and 96 timed riffs. Use `DI_ARGS="--split val"` or `DI_ARGS="--split test"` for a single partition. The sweep reuses the test recordings for 108 more combinations of tempo, gain and picking. The take option adds five playback gains to a local file, leaving it untouched. The detailed results in `.build/di/results-*.json` contain measurements only. Use `--report` to choose a different file or `DI_PYTHON` to select a different interpreter.

`make check-styles` exercises both gallop directions with Auto and Fixed tempo, checks low-string leads with Smart and Band, and compares the same exercise in two ranges. The native `make auto-style` test covers all 15 playable styles without external recordings.

`make check-smart` tests chug → lead → chug transitions with Metalcore in locked Half-time and Fixed. The `--groove` version uses Groove, Auto, Lock tempo, 66% Intensity, 66% Fills and 31% Humanize. Both check backbeat spacing, unwanted rapid doubles, lead activity, false switches on single accents and return kicks. Use `--quick` to skip the 113 longer improvisations. Reports are in `.build/di/smart-*.json`. The native `make smart` test requires no external recordings.

`make check-pulse` tests the first Auto tempo decision on 504 three-bar phrases built from dry guitar notes. The engine gets the same 140 BPM reference every time. Use `--extended` for a second set of 504 tempos, patterns and timing variations. These tests count wrong-speed decisions and phrases still waiting for a lock after three bars.

`make check-sections` exercises Listen with 31 repeated one-bar guitar examples, 90 low-string lead controls and 360 sequences with fresh timing and dynamics. It checks the audible style at each downbeat. Use `--extended` for different tempos and timing offsets or `--describe` to see early and late bars. The independent native `make styles` tests include a learned 68 BPM half-time groove and require no downloads.

`make check-low` compares sustained and damped low lines using dry guitar samples at matched pitches, timings and levels. Muting is modeled with an envelope. The default is Metalcore at 68 BPM. `--groove` and `--thrash` use locked Auto tempo. Thrash uses 100% Intensity, Fills and Punch, 400% Drum level and 31% Humanize.

To test a recording of steady palm mutes, run `make check-low DI_ARGS='--thrash --take "/path/to/chugs/Guitar.wav" --varied'`. It checks overlapping excerpts of the take after a controlled low lead. The extra 144 transitions vary the rests and alternate Groove and Thrash. The source audio stays untouched.
