"""Exercise Listen with the same local CC0 material as check_di.py.

Use known edits of recorded guitar to create testable transitions. These
measure the response to a change in playing, not song-section recognition
on an annotated corpus. No source recordings or audio leave this machine.
"""
import argparse
import ctypes as ct
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from check_di import RATE, SOURCE, ROOT, samples, riff
from check_low import phrase


def replay(track, tempo, *, beats=False):
    data = np.ascontiguousarray(track, dtype='f4')
    out = np.empty(256, dtype='i4')
    n = run(data.ctypes.data, len(data), RATE, tempo, out.ctypes.data, len(out))
    if n < 0:
        raise RuntimeError('Clock or chorus routing failed')
    return ''.join('C' if value == 2 else 'V' for value in out[:n:(1 if beats else 4)])


def transitions(case):
    name, src, bpm = case
    n = round(RATE * 240 / bpm)
    bar = np.asarray(src[:n], dtype=np.float32).copy()
    bar *= .16 / np.max(np.abs(bar))
    bar[:144] *= np.linspace(0, 1, 144)
    bar[-288:] *= np.linspace(1, 0, 288)
    # Raise the level for three full bars, then return to the opening feel.
    changed = np.tile(bar, 9)
    changed[3*n:6*n] *= 2.3
    control = np.tile(bar, 9)
    # A single accent and a bar of rest must not start a chorus.
    control[2*n:2*n + n//6] *= 2.8
    control[5*n:6*n] = 0
    return name, replay(changed, bpm), replay(control, bpm)


def fixtures():
    drop_d = samples(SOURCE / 'unfa-full.mp3', 205)
    for file, tempo, start in [
        ('unfa-full', 94, 193.465), ('unfa-full', 94, 196.018),
        ('unfa-full', 94, 198.58), ('unfa-full', 94, 201.14),
        ('Khoon-151009', 95, 0), ('mil_dew-613906', 71, 0),
        ('oceansonmars-716632', 90, 0),
    ]:
        src = drop_d if file == 'unfa-full' else samples(SOURCE / (file + '.mp3'))
        yield f'{file} {start}', src[round(RATE*start):], tempo
    for split in ('val', 'test'):
        for tempo in (90, 120, 150, 180):
            for seed in range(3):
                # riff() includes a one-bar count-in at its half-time tempo.
                x, _ = riff(split, 'chugs', tempo/2, .16, seed)
                yield f'{split} {tempo} {seed}', x[round(RATE*480/tempo):], tempo


def varied(case):
    # Each part has fresh strikes, random timing offsets and note levels.
    # Sixteen steps at this tempo span one bar. The earlier detector suite
    # calls the short-short-long pattern "gallop" (reverse in the app).
    split, bpm, seed, change = case
    parts = []
    frames = round(RATE * 240 / bpm)
    base = 'forward' if change == 'to reverse' else 'reverse' if change == 'to forward' else 'chugs'
    middle = {'to forward': 'forward', 'to reverse': 'reverse',
              'steady': 'chugs', 'louder': 'chugs'}.get(change, change)
    for j, kind in enumerate([base, middle, base]):
        pattern = 'gallop' if kind in ('forward', 'reverse') else kind
        steps = [i for i in range(64) if i % 4 != 1] if kind == 'forward' else None
        x, _ = riff(split, pattern, bpm / 2, .15, seed + 20 * j, steps=steps)
        start = round(RATE * 480 / bpm) - 1024  # preserve pick noise before the beat
        part = x[start:start + 3 * frames].copy()
        part[:144] *= np.linspace(0, 1, 144)
        part[-288:] *= np.linspace(1, 0, 288)
        if j == 1 and change == 'louder':
            part *= 2.2
        parts.append(part)
    return replay(np.concatenate(parts), bpm)


def low_line(case):
    # Establish the verse for four full bars so Listen is free to switch
    # under the solo. Stop just before the returning double-kick passage.
    x, begin, end, _ = phrase(*case)
    head = round(.24 * RATE) - 200
    bar = x[head:head + round(RATE * 240 / 136)]
    line = x[round(begin * RATE) - 200:round(end * RATE) - 200]
    heard = replay(np.concatenate([x[:head], np.tile(bar, 4), line]), 136, beats=True)
    return len(heard) >= 17 and 'C' not in heard


def exercise(workers, describe, extended):
    # Include a solo played in quarters at the tempo of the backing riff
    # and slower lines whose first two notes sound like opening chords.
    gaps = (.100, .137, .186, .22, .297)
    if extended:
        gaps = (.095, .115, .140, .194, .214, .25, .28, .312, .344, .375, .40,
                .426, 60 / 136, .47, .52, .61, .71, 120 / 136)
    seed = 2791 if extended else 1417
    leads = [(split, kind, gap, level, seed + (split == 'test') * 882 + i * 15 + j)
             for split in ('val', 'test') for kind in ('low', 'repeat', 'descend')
             for i, gap in enumerate(gaps)
             for j, level in enumerate((.08, .16, .26))]
    stable = sum(workers.map(low_line, leads))
    print(f'Low-string leads stayed in the verse on {stable}/{len(leads)} takes.', flush=True)
    if not describe:
        assert stable >= .95 * len(leads)
    tempos = (85, 108, 137, 164, 178, 195) if extended else (90, 120, 150, 180)
    seeds = range(779, 786) if extended else range(5)
    for kind in ('steady', 'ties', 'louder', 'double', 'forward', 'reverse', 'to reverse', 'to forward', 'chords'):
        cases = [(part, bpm, seed, kind) for part in ('val', 'test')
                 for bpm in tempos for seed in seeds]
        heard = list(workers.map(varied, cases))
        control = kind in ('steady', 'ties')
        target = 'VVVVVVVVV' if control else 'VVVVCCCVV'
        exact = heard.count(target)
        complete = sum('C' in result and result.endswith('V') for result in heard)
        detail = '' if control else f'   switched and returned {complete}/{len(cases)}'
        print(f'{kind:12} exact {exact}/{len(cases)}{detail}', flush=True)
        if describe:
            for case, result in zip(cases, heard):
                if result != target:
                    print(f'  {case[0]} {case[1]} BPM seed {case[2]}   {result}')
        elif control:
            assert exact == len(cases)
        else:
            assert exact >= .80 * len(cases) and complete >= .90 * len(cases)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--describe', action='store_true')
    parser.add_argument('--extended', action='store_true',
                        help='Use a second set of seeds and six tempos from 85 to 195 BPM')
    args = parser.parse_args()
    run = ct.CDLL(str((ROOT / 'engine.dylib').resolve())).replaySectionBeats
    run.argtypes = (ct.c_void_p, ct.c_int, ct.c_int, ct.c_float, ct.c_void_p, ct.c_int)
    run.restype = ct.c_int
    with ThreadPoolExecutor(max_workers=4) as workers:
        rows = list(workers.map(transitions, fixtures()))
    rises = returns = stable = 0
    for name, changes, control in rows:
        rises += changes[:5] == 'VVVVC'
        returns += changes == 'VVVVCCCVV'
        stable += control == 'V' * 9
        if args.describe or changes != 'VVVVCCCVV' or control != 'V' * 9:
            print(f'{name:28} {changes}  control {control}')
    print(f'{len(rows)} one-bar sources. Chorus on time {rises}, both changes on time {returns}, stable controls {stable}.')
    if not args.describe:
        assert stable == len(rows) and returns >= 0.9 * len(rows)
    with ThreadPoolExecutor(max_workers=4) as workers:
        exercise(workers, args.describe, args.extended)
