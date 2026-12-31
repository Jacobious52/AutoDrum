"""Exercise automatic arrangements on local CC0 dry guitar.

Uses separate strikes, levels and timing for each three-bar phrase.
The expected changes are the edits made here, not genre annotations.
No song metadata or future events are supplied to the live engine.
"""
import argparse
import ctypes as ct
from concurrent.futures import ThreadPoolExecutor
from itertools import product

import numpy as np

from check_di import RATE, ROOT, riff
from check_low import phrase

BREAKDOWN, GROOVE, GALLOP, REVERSE, HARD_ROCK = 1, 4, 7, 8, 10
HEAVY_ROCK, METAL = 1, 3


def replay(track, bpm=None, *, palette=HEAVY_ROCK, pedal=1, click=False):
    x = np.ascontiguousarray(track, dtype='f4')
    out = np.empty((256, 4), dtype='i4')
    count = run(x.ctypes.data, len(x), RATE, bpm or 140, int(bpm is not None),
                palette, pedal, click, out.ctypes.data, len(out))
    if count <= 0:
        raise RuntimeError(f'Clock, style range or transition timing check failed ({count})')
    return out[:count]


def part(split, bpm, seed, style):
    forward = [i for i in range(64) if i % 4 != 1]
    # The short-short-long pattern in the detector suite is Reverse gallop.
    kind = {GALLOP: 'gallop', REVERSE: 'gallop', BREAKDOWN: 'chugs', HARD_ROCK: 'chords'}[style]
    steps = {GALLOP: forward, HARD_ROCK: range(0, 64, 4)}.get(style)
    x, _ = riff(split, kind, bpm / 2, .19 if kind == 'chords' else .16, seed, steps=steps)
    first = round(RATE * 480 / bpm) - 850
    samples = x[first:first + 3 * round(RATE * 240 / bpm)].copy()
    samples[:144] *= np.linspace(0, 1, 144)
    samples[-288:] *= np.linspace(1, 0, 288)
    return samples


def demo():
    # The demo is a controlled exercise made from individual CC0 strikes.
    # The player's possible choices are never sent to the audio engine.
    parts = [BREAKDOWN, GALLOP, REVERSE, HARD_ROCK, BREAKDOWN]
    return np.concatenate([part('val', 120, seed, style)
                           for seed, style in zip((3, 23, 43, 3, 104), parts)])


def arrangement():
    x = demo()
    wide = replay(x)
    metal = replay(x, palette=METAL)
    assert list(wide[:, 1]) == [GROOVE, BREAKDOWN, GALLOP, REVERSE, HARD_ROCK, BREAKDOWN]
    assert HARD_ROCK not in metal[:, 1] and metal[-1, 1] == BREAKDOWN
    assert abs(wide[0, 2] / 1000 - 120) < 2 and wide[0, 2] == metal[0, 2]
    print('Two ranges followed the same 15-bar exercise at the same locked tempo.')


def gallops(case):
    split, bpm, seed, direction, fixed = case
    changes = [direction, REVERSE if direction == GALLOP else GALLOP, direction]
    music = [part(split, bpm, seed + 20*j, style) for j, style in enumerate(changes)]
    heard = replay(np.concatenate(music), bpm if fixed else None)
    bars = heard[:, 0] * bpm / (240 * RATE)
    styles = [heard[np.flatnonzero(bars < end)[-1], 1] for end in (2.9, 5.9, 8.9)]
    tempo = heard[0, 2] / 1000
    # Three bars to recognize a part. A correct initial fallback cannot
    # hide an incorrect direction or a premature switch in a later part.
    ok = changes == styles and abs(tempo/bpm - 1) < .035 and len(heard) <= 5
    return ok, case, list(map(int, styles)), round(tempo, 2)


def low_lead(case):
    split, kind, gap, seed, pedal = case
    x, begin, end, _ = phrase(split, kind, gap, .15, seed)
    head = round(.24 * RATE) - 200
    bar = x[head:head + round(RATE * 240 / 136)]
    line = x[round(begin * RATE)-200:round(end * RATE)-200]
    first = np.concatenate((x[:head], np.tile(bar, 4)))
    heard = replay(np.concatenate((first, line)), 136, pedal=pedal)
    no_change = not np.any(heard[:, 0] >= len(first) - int(.010*RATE))
    return no_change and heard[-1, 3] > 0, case, heard[:, 1].tolist()


def check(pool, label, fn, cases, minimum, describe):
    results = list(pool.map(fn, cases))
    misses = [result[1:] for result in results if not result[0]]
    good = len(results) - len(misses)
    print(f'{label}: {good}/{len(results)}', flush=True)
    if describe:
        for row in misses:
            print(' ', row)
    if good < minimum * len(results):
        raise AssertionError(f'{label} below {minimum:.1%}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--extended', action='store_true')
    parser.add_argument('--describe', action='store_true')
    args = parser.parse_args()
    engine = ct.CDLL(str((ROOT / 'engine.dylib').resolve()))
    run = engine.replayStyles
    run.argtypes = [ct.c_void_p, ct.c_int, ct.c_int, ct.c_float, ct.c_int, ct.c_int,
                    ct.c_int, ct.c_int, ct.c_void_p, ct.c_int]
    run.restype = ct.c_int
    arrangement()
    splits = ('val', 'test')
    seeds = range(3 if args.extended else 1)
    with ThreadPoolExecutor(max_workers=4) as pool:
        for fixed in (True, False):
            patterns = product(splits, (90, 120, 150, 180), seeds, (GALLOP, REVERSE), (fixed,))
            label = 'Fixed' if fixed else 'Auto tempo (140 BPM starting reference)'
            check(pool, f'{label} · gallop changes and returns', gallops, patterns, .94, args.describe)
        gaps = (.10, .137, .18, .22, .29, .34, .44, .61, .75) if args.extended else (.137, .22, .44)
        for pedal in (1, 3):
            lines = product(splits, ('low', 'descend', 'repeat'), gaps, seeds, (pedal,))
            name = 'Smart' if pedal == 1 else 'Band'
            check(pool, f'{name} · stayed in style through low leads', low_lead, lines, .99, args.describe)
