# AutoDrum 1.3.1 · Guitar test results

30 December 2026 · Compared with 1.3 on the same recordings

**A Nano Cortex test recording locked on the fourth chug at 68.2 BPM.** At the original level both builds got it right. With 6 dB added to the recording, a scrape before the fourth chug threw the old build up to 99.2 BPM. The new build stayed at 68.2. The guitar recording and listening mixes are excluded from the repository.

## What changed

The detector checks for pick noise against the level of the ringing string. It can hear a new note or chord by changes in the harmonics, even when overall volume barely changes. It also groups the strings of a strum into one attack. The tempo tracker waits for more evidence on very fast openings and handles longer gaps between chords. The kick response to a clear pick still runs on the fast path.

## Played by guitarists

The test replayed a 14.67-second dry recording at −6, −3, 0, +3 and +6 dB. All five runs produced **55 detected picks, 55 kicks and 8 main snares**. The tempo ranged from 68.17 to 68.26 BPM. At the original level, the first pick was at 1.293 s and the lock came at 1.947 s. The snare continued about every 1.76 s as the chugs changed spacing.

For the short public clips I set the peak to 0.12, 0.19 and 0.31 of full scale. The table shows the three results in that order. BPM labels come from the creators. A dash means the engine did not settle on a tempo.

| Recording and measure | 1.3 | 1.3.1 |
| --- | --- | --- |
| [71 BPM direct guitar](https://freesound.org/people/mil_dew/sounds/613906/) · BPM | — / 68.78 / — | 71.63 / 71.63 / 71.64 |
| [90 BPM muted picking](https://freesound.org/people/oceansonmars/sounds/716632/) · BPM | 90.41 / 90.73 / 90.75 | 90.11 / 90.73 / 90.75 |
| [95 BPM direct guitar](https://freesound.org/people/Khoon/sounds/151009/) · BPM | — / — / — | 95.62 / 95.48 / 95.35 |
| [Eight-string drop E](https://freesound.org/people/minus_28_and_falling/sounds/557299/) · attacks | 12 / 15 / 20 | 8 / 8 / 8 |
| [G, D and A strums](https://freesound.org/people/loudernoises/packs/25568/) · strums with exactly one kick | 2 / 1 / 1 of 3 | 3 / 3 / 3 of 3 |

The drop-E clip contains open, muted and ghost strokes with gaps. It checks attack counting. Smart can add a supporting kick during a gap, so the listening comparison used **Kicks only** on this example. The drop-E and 90 BPM recordings sound clean, but their authors do not document the full interface path. I used them as additional listening checks. The [drop-D jam](https://freesound.org/people/unfa/sounds/182803/), [sweep](https://freesound.org/people/russ.mehr/sounds/121213/) and a strum with arpeggios tested more varied playing. The seven-minute drop-D jam ran at the middle level.

### Free improvisation

The 113 [GuitarJam direct recordings](https://huggingface.co/datasets/Julian-br/GuitarJam) cover 30 minutes of single-note improvisation, including quieter lead playing. They have no reference beat or marked picks. I compared each version's detections on the same recording at different levels, matching picks within 16 ms. Agreement is twice the number of pairs divided by the total number of detections across both levels.

| Change from original level | Pick agreement, 1.3 → 1.3.1 | Locks within 3% of that version's original tempo |
| --- | --- | --- |
| Half amplitude | 79.9% → 88.5% | 55 → 56 of 113 |
| Double amplitude | 94.3% → 94.6% | 75 → 70 of 113 |

The new build found a pulse on 112 of 113 original clips. **Free lead openings can still suggest different tempos when the input level changes**, especially at double amplitude. The table measures repeatability. It cannot establish what beat the guitarist intended. Starting with four to eight even chugs or using Fixed gives the drummer a clearer starting point.

## Tests with known timing

I scheduled real sampled guitar notes into two-bar patterns with 4.5 ms timing jitter, dynamics, background noise and rests. Short amplitude envelopes simulate palm muting. The chord tests overlap two strings, with the second starting 6–22 ms later. These are constructed exercises. They let us measure timing against a known grid separately from the performances above.

The main run used 60, 68, 77 and 88 BPM at two levels, with different takes and pitches in each of two sets. Each detection can match only one planned attack within ±25 ms. Smart's additional support kicks are allowed.

| Pattern | Planned | Picks in time, 1.3 | Picks in time, 1.3.1 | Smart kicks in time, 1.3.1 |
| --- | ---: | ---: | ---: | ---: |
| Straight chugs | 512 | 510 | 512 | 512 |
| Fast doubles | 1,024 | 990 | 995 | 995 |
| Gallops | 768 | 755 | 759 | 759 |
| Syncopation and ties | 448 | 447 | 448 | 448 |
| Holds and rests | 304 | 303 | 304 | 301 |
| Overlapping chords | 320 | 190 | 229 | 229 |
| **Total** | **3,376** | **3,195** | **3,247** | **3,244** |

- **Tempo** improved from 93 to 95 of 96 runs within 3%. The miss was 74.48 BPM against 77. The first check on the separate test set scored 47 of 48, and the release rerun scored 47 of 48. The release scored 48 of 48 on the development set.
- **Additional speeds** tested 108 new combinations at 62, 66, 72, 79, 84 and 90 BPM using the same test sources with different timing and dynamics. The release got 106 of 108 tempos within 3%. Both misses were loud doubles. All 576 straight chugs matched a kick.
- **Backbeat** stayed locked through rests. In both sets of exercises the maximum deviation in the spacing between established snares was 1.23 ms with humanization enabled. In Fixed with humanization off, all 204 exercises switched from click to kit with the four main snares within 1.1 audio frames of the intended grid.
- **Overlapping chords** remain the hardest case. Unmatched detections increased from 17 to 49 in the main run. Of the 49, 47 were on chords. At a wider ±50 ms tolerance, the number of matched chord attacks rose from 229 to 270, with six unmatched detections. A late kick can still feel loose.
- **Single notes** fired exactly once within 100 ms of clip start in 405 of 405 trials, up from 401. I tested up to six seconds of each of the 135 notes at three levels.

## Test setup and sources

The 258 public recordings comprise 113 GuitarJam clips, 10 other performances and 135 isolated notes. Those notes came from [122 direct Fender samples](https://freepats.zenvoid.org/ElectricGuitar/clean-electric-guitar.html#FSBS_Direct), [12 notes on an eight-string F♯ string](https://freesound.org/people/cabled_mess/packs/29585/) and [one dry C](https://freesound.org/people/nobody0101/sounds/717652/). The Freesound inputs use the public high-quality MP3 previews. The [manifest](Tools/di_sources.txt) records the CC0 source links and checksums. The Nano take is separate. The test audio stays outside the app.

The offline test calls the same C++ render function as the live app at 48 kHz. Settings were Metalcore, Half-time, 80 BPM reference, Lock tempo, Smart kicks, −40 dB threshold, 22% humanization, 44% fills, 370% drum level and 75% Punch. The listening comparisons used 235% drums. Fixed tests use Follow and turn off fills and humanization to measure the grid.

The median absolute timing difference among matched picks was 1.91 ms, with 95% within 14.98 ms. This excludes interface, speaker and acoustic delay. The Mac recognized the Nano and passed a silent output check. Assessing the physical guitar-to-speaker delay and wet guitar balance still takes a live jam.

[How to rerun the checks](GUIDE.md#optional-real-guitar-tests) · [Engine bridge](Tests/DI.cpp) · [Test cases and scoring](Tools/check_di.py)
