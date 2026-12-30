# AutoDrum 1.4 · Smart kicks

**Play a riff, take a solo and drop back into the riff.** Watch the label under Smart. It switches from Rhythm to Lead while the snare keeps time. The first clear low hit can bring the pedal back before the label changes.

These measurements compare two versions on identical chug → lead → chug transitions. The local guitar recordings and listening mixes are excluded from the repository.

| Test case | Kicks under the lead in 1.3.1 | Kicks in 1.4 | Kicks matched to returning picks in 1.4 |
| --- | ---: | ---: | ---: |
| Groove · 136.4 BPM | 26 | 9 | 24 of 24 |
| Metalcore in Half-time · 68.2 BPM | 24 | 6 | 24 of 24 |
| Longer solo · Groove in Half-time | 40 | 13 | 24 of 24 |
| Fast lead into double bass · Breakdown | 30 | 5 | 32 of 32 |

The first two tests insert a [dry sweep by russ.mehr](https://freesound.org/people/russ.mehr/sounds/121213/) between two sections of the same muted riff. The third uses [GuitarJam](https://huggingface.co/datasets/Julian-br/GuitarJam) recording 003 from the validation set. The fourth uses timed [FreePats direct samples](https://freepats.zenvoid.org/ElectricGuitar/clean-electric-guitar.html#FSBS_Direct). See the [CC0 manifest](Tools/di_sources.txt).

The detector receives the dry guitar. These tests exclude the wet guitar signal, USB round trip and speaker.

## What changed

Smart compares low-string energy, pitch movement and how quickly each note decays. It listens for a phrase before backing off, so a single accent can still get a kick. During a solo, the style sets the kick pattern and cymbal choices. Repeated offbeats can carry over from the riff. Four tom fills rotate while preserving the main snare. On the return, a low strike can trigger a kick immediately after a high note, even when the usual pick detector is still grouping the last attack.

The groove stays on the same clock. A late first stroke can now prompt the drummer to wait for one more note before locking. Once the player settles into eighths, Smart keeps doubles between the strokes and leaves space for the next pick.

## Checks on the saved guitar

In **Groove / Auto** the original take held 136.43 BPM. All 55 detected picks had a kick within 25 ms. The drummer added six more kicks, played 14 main snares and stayed in Rhythm. The matching count held at −6 and +6 dB. In **Metalcore / Half-time**, five levels from −6 through +6 dB gave 55 picks, 55 kicks, eight main snares and 68.17–68.26 BPM.

A separate 132-second test alternated two recorded leads with different cuts of the same riff, varying the lead level and pauses. In both modes the drummer entered and left Lead 12 times without resetting the clock. Each matched 184 of 192 returning chugs within 25 ms of the corresponding pick time in the uncut take. The splice can change which transient the detector hears first.

## Repeatable offline tests

Run `make check` for native tests. After the [optional sample setup](GUIDE.md#optional-real-guitar-tests), run `make check-smart` and `make check-smart DI_ARGS="--groove"`. Both replay the same 245 cases through the live C++ engine. The default suite uses locked Half-time or Fixed with no fills or timing variation. Groove uses locked Auto, 66% Intensity, 66% Fills, 31% Humanize, 350% drum level and 75% Punch.

| Measure | Metalcore · Half-time or Fixed | Groove · Auto |
| --- | ---: | ---: |
| Controlled leads with a single switch into Lead and back | 96 of 96 | 96 of 96 |
| Riffs with high accents mistaken for solos | 0 of 32 | 0 of 32 |
| Kicks under 2,030 detected lead picks | 541 | 833 |
| Returning chugs matched within 30 ms of the scheduled attack | 3,032 of 3,072 | 3,029 of 3,072 |
| First return kick within 30 ms of the scheduled attack | 94 of 96 | 90 of 96 |
| Median first return kick | +10.3 ms | +22.8 ms |
| Worst deviation of the main snare interval from the locked tempo across 245 cases | 0.024 ms | 1.794 ms |

The 96 cases use real dry notes assembled into timed riffs with simulated muting. Each has 32 returning low strokes. The lead kick counts include the first few picks before Smart recognizes the lead. The median switch took 273 ms. The first return times can include a support kick already on the beat. Those times exclude hardware latency. The Groove snare measurement includes intentional timing variation.

The other cases use four tempos with the dry sweep and 113 free improvisations inserted between low riffs. Smart entered Lead on 111 of the improvisations, with multiple entries on 21. Those clips have no annotated changes of role, so these counts describe behavior only. Both partitions informed tuning. Low-register solos, very short high notes and scrapes before a chug remain ambiguous.

The existing DI checks matched 512 of 512 timed straight chugs plus 576 of 576 in the additional sweep. Initial tempo fell within 3% on 95 of 96 riffs and 106 of 108 sweep cases. The native suite also checks five full-kit styles, 44.1/48/96 kHz, uninterrupted solos, rests, pedal switches, metronome entry, recording and MIDI.

At 48 kHz, three offline performance runs stayed within the 128-frame block time. At 64 frames, one run had 17 elapsed-time overruns in 301,410 blocks, with none in the other two runs. Thread CPU time stayed within budget in all three. A 128-sample buffer is a reasonable starting point for a live check.
