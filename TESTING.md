# AutoDrum 1.6 checks

The [11-second demo](https://github.com/Jacobious52/AutoDrum/releases/download/v1.6/AutoDrum-1.6-demo.mp4) uses the live AutoDrum window, Smart kicks, the full-size Boosted 5153 and the stock 4×12 Dual mic response. A simulated stereo interface plays a continuous excerpt from [unfa’s CC0 drop-D recording](https://freesound.org/people/unfa/sounds/182803/) at 48 kHz. The input starts about 196 seconds into the original take. Its level was set to a peak of 0.24 with short fades at the edges. Groove is set to 94 BPM. The video mix uses −6 dB for NAM and −4 dB for drums. The waveform occupies the webcam position. Watch the mixer around 2 seconds and amp settings around 6 seconds.

The [guitar-only comparison](https://github.com/Jacobious52/AutoDrum/releases/download/v1.6/AutoDrum-1.6-dry-then-5153.m4a) plays the same passage twice, dry first and then through the stock amp at about 5.5 seconds. Both halves were level matched to −18 LUFS before AAC encoding.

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

A separate app exercise used a simulated interface, camera card and voice tone. It checked the full window with open settings, voice mute and resume, app-only recording, native playback and stopping a recording without stopping an existing jam. The released demo has 321 H.264 frames at 1920 × 1080. The audio and video tracks both run for 10.701 seconds. The app reported zero lost audio samples.
