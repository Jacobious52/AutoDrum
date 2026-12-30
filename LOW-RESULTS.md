# AutoDrum 1.5 · Low strings and video

[Download the walkthrough](https://github.com/Jacobious52/AutoDrum/releases/download/v1.5/AutoDrum-1.5-demo.mp4). Watch the kit mixer at 2 seconds, the low lead around 4 seconds, Audio Settings around 6 seconds and the return to chugs around 8 seconds. The waveform takes the webcam's place in this example. The app window, meters and drummer are live. The dry test notes drive an amp simulation and the drum engine. The walkthrough contains no narration.

## What Smart listens for

Smart follows palm mutes as they arrive. When several notes hold their energy and pitch, it switches to a supporting kick pattern. It can now hear that change even if the pitch stays the same. On a very low string, Smart checks the note across several cycles so a trough in a single vibration is less likely to look like a mute. A stroke after a rest or a strong damping transient can get one early kick while the drummer listens for the return to a riff.

## Controlled comparisons

The same 150 cases ran in each style. Each used [dry guitar samples](Tools/di_sources.txt), five spacings from 100 to 297 ms, three levels and two sets of source notes. The tests model muting by changing the decay envelope. Thirty moving low lines, 30 repeated notes and 30 descents from higher strings tested the lead response. The other 60 cases combined muted lines and isolated ringing accents.

| Measurement | Metalcore · fixed 68 | Groove · Auto | Thrash · Auto |
| --- | ---: | ---: | ---: |
| Clear transitions into Lead and back | 90/90 | 90/90 | 90/90 |
| Unwanted switches on the 60 controls | 0 | 0 | 0 |
| Backing kicks under 1,063 later lead picks | 294 | 463 | 656 |
| Returning picks with a kick within 25 ms | 1,910/1,939 | 1,881/1,939 | 1,875/1,939 |
| Largest snare interval error after acquisition | 0.002 ms | 1.757 ms | 1.816 ms |

Median time to identify a lead was 289 ms. Median time to switch back was 70 ms. The backing count starts six notes into the lead. Both Auto tests include 31% Humanize. In Thrash the first snare can land on the pick that establishes tempo. The next interval shortened by up to 6.73 ms as the drummer returned to the original grid. No case reset the locked beat.

## Replay of a Nano Cortex test take

With Thrash, locked Auto, 100% Intensity, Fills and Punch, 400% drum level and 31% Humanize, all 55 detected attacks had a kick within 25 ms. The drummer added ten kicks and held 136.43 BPM. In Metalcore with Half-time it played 55 kicks and eight main snares at 68.21 BPM. These timings exclude hardware latency.

After a controlled low lead, 48 overlapping edits of the take gave 454 of 465 matched attacks within 35 ms in Thrash. A harder set varied the gaps, gain, notes and style across 144 edits and compared against the picks in the uncut recording. The first returning stroke had a kick within 35 ms in 99 of 144 edits. The overall result was 819 of 911. All 144 returned to Rhythm. Some first strokes coincided with a backing kick. These edits reuse one performance, so the counts describe this test and cannot predict accuracy for another player.

Very short picked notes can still resemble mutes. A sustained chord can move Smart into Lead. An offbeat return with no gap can take one stroke to confirm. Choose Follow if every attack should get a kick.

## Recording checks

The app exported the walkthrough with 322 frames, 10.72 seconds of H.264 video at 1920 × 1080, and 10.72 seconds of stereo AAC at 48 kHz. The simulated interface lost no audio blocks. A separate recording verified voice mute and resume with a test tone, plus local playback in the app. The offline timing fixture used delayed camera frames and a 44.1 kHz mic delayed by 420 ms. Decoded test cues were within 0.1 ms of their programmed times. This checks timestamps and mixing in software. It does not measure camera exposure latency, the real voice mic, the Nano wet path or the speaker in the room.

See the [recording steps](GUIDE.md#record-a-video) and [offline commands](GUIDE.md#optional-real-guitar-tests). Run `make check` for the native regressions and `make check-clip` for the encoded timing fixture.
