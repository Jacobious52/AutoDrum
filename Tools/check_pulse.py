"""Test Auto on loose, repeating phrases built from individual CC0 DI notes.

These are controlled timing tests. The player, accent pattern and nominal
tempo are simulated. No tempo, beat marker or MIDI data enters the engine.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from check_di import BRIDGE, RATE, ROOT, Engine, note


def phrase(bpm, seed, mask):
    rng = np.random.default_rng(seed + bpm * 7)
    tick = 15 / bpm
    jitter = .016 if bpm > 150 else .024
    steps = np.array([i for i in range(48) if mask & (1 << (i % 16))])
    times = .12 + steps * tick + np.clip(rng.normal(size=len(steps)), -1.5, 1.5) * jitter
    times[0] = .12
    audio = rng.normal(0, .0001, round((.15 + 48 * tick) * RATE)).astype('f')
    for i, t in enumerate(times):
        gap = times[i + 1] - t if i + 1 < len(times) else tick
        if gap < .054:
            continue
        slot = steps[i] % 16
        string = ('C2_s1', 'E2_s1', 'F2_s1', 'C2_s1')[slot // 4]
        take = rng.integers(1, 5)
        raw, pre = note(BRIDGE / f'{string}_0{take}.flac')
        start = round(t * RATE) - pre
        n = min(len(raw), len(audio) - start, pre + round(min(.38, gap * .91) * RATE))
        accent = 1.1 if slot == 0 else .48 if slot in (6, 14) else .75
        gain = .21 * (accent * rng.uniform(.84, 1.16))
        age = np.maximum(0, np.arange(n) - pre - 350) / RATE
        hit = gain * raw[:n] * np.exp(-age * (12 + slot % 5 * 4))
        hit[-240:] *= np.linspace(1, 0, 240)
        audio[start:start + n] += hit
        # A second contact, well before the next intentional pick.
        if seed % 2 and i == 2 and gap > .156:
            offset = start + pre + round(.069 * RATE)
            x = np.arange(2000) / RATE
            audio[offset:offset + len(x)] += .09 * np.sin(2 * np.pi * 450 * x) * np.exp(-120 * x)
    return audio


def check(engine, extended):
    speeds = (79, 86, 92, 99, 107, 118, 125, 134, 141, 152, 163, 176, 187, 205)
    masks = (0x5555, 0x5d55, 0xdddd, 0x534b, 0x4949, 0x1543, 0x5777, 0x1111, 0xffff)
    seeds = range(20, 24)
    if extended:
        speeds = (81, 89, 97, 105, 113, 120, 129, 137, 149, 161, 172, 183, 196, 210)
        masks = (0x4555, 0x5355, 0x7777, 0x9529, 0x2929, 0x5311, 0x5ddd, 0x5151, 0xfffd)
        seeds = range(85, 89)

    def score(case):
        bpm, seed, mask = case
        take = engine.run(phrase(bpm, seed, mask), mode=0, bpm=140, style=4)
        assert len(take.tempos) <= 1, 'Changed tempo after lock'
        return bpm, take.bpm / bpm, take.lock - take.picks[0] if take.lock else np.nan

    cases = [(b, s, m) for m in masks for b in speeds for s in seeds]
    with ThreadPoolExecutor(max_workers=4) as pool:
        results = np.array(list(pool.map(score, cases)))
    for label, rows in [('Slow', results[results[:, 0] < 110]), ('Fast', results[results[:, 0] >= 170]),
                        ('All', results)]:
        _, ratios, elapsed = rows.T
        good = np.mean(abs(ratios - 1) < .04)
        fast = np.mean(ratios > 1.3)
        print(f'{label:5} {round(good * len(rows))}/{len(rows)} within 4%, '
              f'{round(fast * len(rows))} over 30% fast, {sum(ratios == 0)} still learning after '
              f'three bars, median lock {np.nanmedian(elapsed):.2f} s')
        if label == 'All':
            assert good >= .70 and fast <= .16, 'Check phrase timing and octave selection'
        else:
            assert good >= .52, 'Check the slower and faster tempos separately'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--extended', action='store_true', help='Separate tempos, patterns and seeds')
    parser.add_argument('--library', default=ROOT / 'engine.dylib')
    args = parser.parse_args()
    check(Engine(args.library), args.extended)
