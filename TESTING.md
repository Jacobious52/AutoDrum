# AutoDrum 1.9 checks

## Auto style

The [30.7-second demo](https://github.com/Jacobious52/AutoDrum/releases/download/v1.9/AutoDrum-1.9-demo.mp4) uses the `demo()` exercise in [check_styles.py](Tools/check_styles.py). A simulated interface plays individual [CC0 guitar strikes](Tools/di_sources.txt) arranged into five three-bar phrases. Timing, choice of strikes, levels and damping vary. The app sees only the dry audio, with a 140 BPM reference, Lock tempo, Smart and Metal & rock. The webcam position shows the waveform and the current style. The recorded guitar uses the Boosted 5153 model.

The clock settled at 120.3 BPM. After the opening Groove, the app chose Breakdown at 2.0 s, Gallop at 8.0 s, Reverse gallop at 14.0 s, Hard rock at 22.0 s and Breakdown at 28.0 s. With Metal only the same input selected Metalcore for the open chords. The demo exercises the running app, including the MP4 writer, without a physical audio interface or camera.

| Extended exercise | Passed |
| --- | --- |
| Gallop to reverse or reverse to gallop and back, Fixed tempo | 48 / 48 |
| The same changes, Auto tempo starting from a 140 BPM reference | 48 / 48 |
| Style held during low-string melodies with Smart | 162 / 162 |
| Style held during low-string melodies with Band | 162 / 162 |

Run `make check-styles DI_ARGS="--extended"` after the [optional fixture setup](GUIDE.md#optional-real-guitar-tests). Each gallop trial checks the choice near the end of each three-bar phrase and requires a locked tempo within 3.5% of the target. Both directions use different performances, dynamics and timing offsets at 90, 120, 150 and 180 BPM. The melody checks follow four bars of rhythm with moving, descending or repeated notes. These are edited examples with known changes. They do not measure how often a player will like the chosen style on a new song.

The [native tests](Tests/AutoStyle.cpp) check all 15 eligible styles, exclude Kicks only, and verify the beat and main snare against sample time at 44.1, 48 and 96 kHz. They cover rearming, the count-in, Hold, manual changes, silence and each kick mode. A separate Mac window test checked the compact layout, live Hold and resume, manual settings recovery and Preview.

## Earlier Listen demo

The [23-second demo from 1.7](https://github.com/Jacobious52/AutoDrum/releases/download/v1.7/AutoDrum-1.7-demo.mp4) shows Listen using British metal, the automatic Gallop pairing and Band kicks at 94 BPM. A simulated interface feeds nine bars of [unfa’s CC0 drop-D guitar recording](https://freesound.org/people/unfa/sounds/182803/) into the audio callback at 48 kHz. A waveform and the current section occupy the webcam position. The amp is the full Boosted 5153 with the 4×12 Dual mic response. The video mix uses −6 dB for NAM and −4 dB for drums.

The excerpt starts 193.465 seconds into the take. It has short fades, a base peak of 0.165 and a 2.32× gain increase over bars four through six. The detector receives no section markers. It switches on bar five (10.2 seconds) and returns on bar eight (17.9 seconds). The same excerpt at constant gain stayed in the verse. Hear the amp separately in the earlier [dry and 5153 comparison](https://github.com/Jacobious52/AutoDrum/releases/download/v1.6/AutoDrum-1.6-dry-then-5153.m4a).

## Automatic tempo

The [opening riff test](Tools/check_pulse.py) builds three bars from individual dry guitar notes. Each run varies timing and accents, and some add an extra contact after a pick. The two sets cover 79–210 BPM with separate tempos, rhythmic patterns and random seeds. Auto starts with the same 140 BPM reference for every case. Each case gets one chance to lock. Half or double the target tempo counts as a miss.

| Engine and test set | Within 4% of target | More than 30% fast | Still learning after three bars | Median wait from first pick to lock |
| --- | --- | --- | --- | --- |
| 1.7, standard | 182 / 504 | 221 | 0 | 1.53 s |
| 1.8 and 1.9, standard | 434 / 504 | 28 | 17 | 3.41 s |
| 1.7, extended | 193 / 504 | 201 | 0 | 1.55 s |
| 1.8 and 1.9, extended | 423 / 504 | 14 | 20 | 3.37 s |

The extra time lets Auto check for a repeating phrase before committing to a backbeat. The median includes only cases that locked. The kick can follow picks while the snare is still waiting. This comparison tests controlled edits. Live results depend on the opening riff and the pulse the player intends.

The [clock tests](Tests/Groove.cpp) include sparse openings, the click, holds and resets. In a separate app test with simulated input, **÷2** took a 120 BPM lock to 60 BPM and **×2** returned it to 120. The clock continued in Fixed without another count-in.

## Styles and sections

The [native style tests](Tests/Styles.cpp) exercise the same clock, detector and MIDI events used in the app. They check all 16 Preview parts at 44.1, 48 and 96 kHz, including individual kicks, snare accents, shuffle timing after a tempo edit, and rests on beat one. Other cases cover the four kick settings, switching styles on a downbeat, cancelling a cue, manual fills, count-in, alternating 4/8/16-bar sections and reversing a gallop at constant level. A half-time test learns 68 BPM from evenly spaced attacks and checks the snare spacing within 1.1 samples through two changes of style and a silent bar. These timing tests turn Humanize off.

Smart also responds with Auto sections off. The tests check the cymbal response to repeated offbeats, muted and open playing, the backbeat during rests, and manual fills. Listen can use the opening picks before tempo lock, then hand over on beat three of a clear phrase change. A separate test checks that a half-time snare survives the handover.

The [Listen checks](Tools/check_sections.py) use guitar recordings with known edits at a supplied tempo. The first group repeats seven one-bar excerpts and 24 riffs built from isolated guitar notes. A 7.2 dB lift on bars four through six brought in the chorus by bar five and returned to the verse by bar eight on all 31. The corresponding 31 controls with an isolated accent and a full bar of silence stayed in the verse.

Another group assembles nine bars with different pick timing and note levels in each part. The middle three bars change level, density, gallop direction or chord sustain. The following counts require the correct part on **all nine downbeats**. The controls keep steady picking or introduce spaces and tied notes.

| Playback test | Both changes on time | Controls stayed in verse |
| --- | --- | --- |
| 90, 120, 150 and 180 BPM | 280 / 280 | 80 / 80 |
| Additional timing offsets at 85, 108, 137, 164, 178 and 195 BPM | 578 / 588 | 168 / 168 |

All 588 extended edits eventually switched and returned. In the solo controls a moving, repeated or descending line followed four bars of muted playing. The verse held on every beat in 90 of 90 standard cases and 313 of 324 extended cases. The extended set includes very slow notes and lines in time with the quarter-note pulse. A low lead can still resemble strummed chords. Leave Auto sections off to keep the same part while Smart follows the guitar.

These numbers measure controlled edits with specific samples. The detector infers changes from level, sustain and repeating strokes. It has no knowledge of the structure of a particular song. Fast runs and uneven gallops can bring in a part early, delay it or miss it. Select a bar count for deterministic changes. See the [fixture setup and commands](GUIDE.md#optional-real-guitar-tests).

The [1.7 offline style browser](https://github.com/Jacobious52/AutoDrum/releases/download/v1.7/AutoDrum-1.7-styles.html) uses eight-bar Preview renders from the engine at the suggested tempos. Its charts follow the same drum events. The exported previews are matched to about −20.5 LUFS for comparison. The app keeps the dynamics of each style. The [short sampler](https://github.com/Jacobious52/AutoDrum/releases/download/v1.7/AutoDrum-1.7-grooves.m4a) plays two bars of each new part.

## Audio paths

Run `make check` after [building](README.md#build-from-source). No hardware inputs or outputs are opened.

- [Settings tests](Tests/Routes.swift) cover single-channel, stereo, multichannel, separate input and output devices, a mono FX return, a stereo return, a disconnected device, Nano Cortex routing and migration of older preferences.
- [Callback tests](Tests/Amp.cpp) inject distinct test signals through the same processing code as a live jam. They compare every sample in the movie tap to the chosen guitar source, independently of monitoring. They also check that all monitor and return combinations yield the same pick count.
- The full A2 model and cabinet were exercised at 16, 44.1, 48, 88.2, 96, 176.4 and 192 kHz, including variable block sizes from 1 to 1024 frames. The 48 kHz test also checks that changing to A2 Lite, switching cabinet responses, reducing gain and changing presence all affect the output. It checks level response, gate release and gate bypass. Further checks cover invalid input samples, recovery to silence and consistent output across block boundaries.
- Both arm64 and x86_64 routing and amp tests passed on an Apple silicon Mac. The x86_64 tests used Rosetta. Actual CPU load and round-trip delay depend on the Mac, driver and buffer size.

## Guitar response

The [optional guitar tests](GUIDE.md#optional-real-guitar-tests) use local fixtures. These figures are specific to the test set.

| Check | Observed result |
| --- | --- |
| Isolated notes at three levels | 405 of 405 fired once within 100 ms |
| Programmed riffs | 95 of 96 locked within 3% of the target tempo |
| Steady chugs | 512 of 512 intended strokes had a matching kick |
| Layered chords | 229 of 320 attacks detected, with 47 extra detections |
| Moving, repeated and descending low leads in Thrash | 90 of 90 switched to Lead, and all returned to Rhythm |
| Muted lines and short accents in the same test | 60 of 60 stayed in Rhythm |

Timed riffs use edited single notes. Gain changes, ringing chords and playing through an effects unit can change the result. Some very short low leads resemble palm mutes. A return to chugging can take a stroke to confirm. See [low-string tests](LOW-RESULTS.md), [Smart kick comparisons](SMART-RESULTS.md) and [detector measurements](DI-RESULTS.md) for the earlier experiments and their limitations.

## Video

Run `make check-clip-rates` on a Mac with Python 3 and FFmpeg. The encoder fixture tests six interface rates from 44.1 to 192 kHz. It simulates a delayed camera, a dropped exposure, a 44.1 kHz voice mic arriving 420 ms late and separate stereo audio cues. All six encoded files passed. The largest decoded cue offset in the fixture was under 0.12 ms. This measures software timing and excludes physical camera, microphone and interface latency.

A separate app exercise used a simulated interface, camera card and voice tone. It checked full-window capture, voice mute and resume, app-only recording, native playback and stopping a recording without stopping an existing jam. The video tap tests check the audible section and style on both sides of a change. The app reported zero lost audio samples when repeating the demo in 1.8. The original 1.7 demo has a short fade at the end and 690 H.264 frames at 1920 × 1080. Both tracks run for 23 seconds. These checks do not measure a physical guitar rig or webcam.
