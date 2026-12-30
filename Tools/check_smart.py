"""Exercise a chug → lead → chug change through the real offline drum engine."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import numpy as np
from check_di import BRIDGE, Engine, LOW, RATE, ROOT, SOURCE, match, note, samples


# Separate takes by split, as in check_di.py. Keep pitch independent of speed.
NOTES = {
    'high': ('B3_s5', 'E4_s6', 'B4_s6', 'G4_s6', 'C#4_s5', 'C5_s6', 'G3_s4'),
    'mid': ('E3_s3', 'G3_s4', 'D3_s3', 'B3_s5', 'C#4_s5'),
    'fast': ('E4_s6', 'C5_s6', 'B3_s5', 'G4_s6', 'F5_s6'),
    'accent': ('B3_s5', 'E4_s6'),
}


def exercise(split, kind, bpm, level, offset, seed, solo=None):
    """Put a lead between two low riffs. Offset is measured in 16th notes.
    Solo is an optional, already decoded human performance at its original speed.
    """
    rng = np.random.default_rng(seed)
    takes = (1, 3) if split == 'val' else (2, 4)
    step = 15 / bpm
    start = 16 * step
    begin = start + 16 * step
    end = begin + 16 * step if solo is None else begin + len(solo)/RATE + .06
    end += offset * step
    finish = end + 16 * step
    x = rng.normal(0, .00016, round(finish * RATE)).astype(np.float32)

    def add(path, when, duration, decay):
        tone, pre = note(path)
        startFrame = round(when*RATE) - pre
        n = min(len(tone), round(duration*RATE) + pre, len(x)-startFrame)
        y = tone[:n] * (level * rng.uniform(.69, 1.))
        if decay:
            y *= np.exp(-np.maximum(np.arange(n)-pre-.015*RATE, 0)*decay/RATE)
        fade = min(n, round(.009*RATE))
        y[-fade:] *= np.linspace(1, 0, fade)
        x[startFrame:startFrame+n] += y

    def low(i, lowString):
        if lowString:
            return SOURCE / f'cabled_mess-{525000+LOW[split][i % 6]}.mp3'
        name = 'C2_s1' if i % 5 else 'E2_s1'
        return BRIDGE / f'{name}_0{takes[i%2]}.flac'

    opening = start + np.arange(16)*step
    for i, t in enumerate(opening):
        add(low(i, False), t, .93*step, rng.uniform(19, 34))
    if solo is None:
        gap = step/2 if kind == 'fast' else step
        for i, t in enumerate(np.arange(begin, end - gap/2, gap)):
            name = NOTES[kind][i % len(NOTES[kind])]
            path = BRIDGE / f'{name}_0{takes[i%2]}.flac'
            chug = kind == 'accent' and i % 4 != 2
            add(low(i, False) if chug else path, t + rng.normal(0, .002),
                min(gap, end - t), 26 if chug else rng.uniform(.7, 3.8))
    else:
        part = solo * (level / np.max(abs(solo)))
        a = round(begin * RATE)
        x[a:a+len(part)] += part
    # End with a burst at twice the opening rate. Many returns deliberately
    # miss the metronome, so a backing kick cannot hide a slow response.
    returning = end + np.arange(32) * step/2
    for i, t in enumerate(returning):
        add(low(i, seed % 2), t, .47*step, rng.uniform(15, 32))
    return x, opening, begin, end, returning


def score(result, begin, end, returning):
    changes = result.events[result.events[:, 1] == -4]
    jumps = [(int(row[2]), float(row[0]/RATE)) for row in changes]
    lead = [t for state, t in jumps if state and begin <= t < end]
    left = [t for state, t in jumps if not state and end <= t]
    duration = sum(max(0, min(end, b) - max(begin, a))
                   for (state, a), (_, b) in zip(jumps, jumps[1:]+[(0, end)]) if state)
    def between(events, a, b):
        return events[(events >= a) & (events < b)]

    triggers = between(result.picks, end-.02, returning[-1] + .06)
    rejoin = between(result.kicks, end-.03, returning[-1] + .09)
    pairs = match(triggers, rejoin, .025)
    first = rejoin[0] - end if len(rejoin) else 99.
    return dict(bpm=result.bpm, early=any(t < begin-.005 for _, t in jumps),
                entries=len(lead), seconds=round(end-begin, 3),
                coverage=round(duration/(end-begin), 4),
                entry_ms=round(1000*(lead[0]-begin), 1) if lead else None,
                exit_ms=round(1000*(left[0]-end), 1) if left else None,
                picks=len(between(result.picks, begin, end-.02)),
                kicks=len(between(result.kicks, begin, end-.02)),
                return_picks=len(triggers), return_matches=len(pairs),
                return_total=len(returning), return_scheduled=len(match(returning, rejoin, .030)),
                return_first_ms=round(1000*float(first), 1),
                return_held=any(v and t > end+.05 for v, t in jumps),
                min_gap_ms=round(float(np.min(np.diff(result.kicks), initial=1.))*1000, 2),
                transitions=[(v,round(t-begin,4)) for v,t in jumps])


def run_case(engine, case, groove, solo=None):
    _, kind, bpm, level, offset, seed = case
    x, _, begin, end, returning = exercise(*case, solo)
    fixed = not groove and seed % 3 == 0
    if groove:
        # Replay the same input with the full-time snare, fills and ghost
        # notes. Groove uses the same Smart recognizer as Metalcore.
        result = engine.run(x, mode=0, style=4, bpm=160, drums=3.5, punch=.75,
                            humanize=.31, fills=.66)
    else:
        result = engine.run(x, mode=1 if fixed else 2, bpm=bpm if fixed else 160,
                            humanize=0, fills=0)
    row = score(result, begin, end, returning)
    row.update(kind=kind, target=2*bpm if groove else bpm, gain=level,
               offset=offset, seed=seed, fixed=fixed)
    # One uninterrupted pulse. Ignore any acquisition backbeat on the pick
    # that established tempo. The played grid itself must be sample accurate.
    if len(result.tempos) != 1:
        raise AssertionError(f'Lost the tempo in {case}')
    stable = result.snares[result.snares > result.lock + .002]
    # Tempo trace has 0.001 BPM precision. Compare clock jitter in frames
    # separately so tempo rounding doesn't consume the timing tolerance.
    gaps = np.diff(stable) * RATE
    allowed = .006 * .31 * RATE if groove else 0
    worst = float(np.max(abs(gaps - RATE * 120 / result.bpm), initial=0))
    if len(stable) < 4 or np.ptp(gaps) > 1.1 + 2 * allowed or worst > 2.1 + allowed:
        raise AssertionError(f'Lost the backbeat in {case}: {stable}')
    row['backbeats'] = len(stable)
    row['snare_jitter_frames'] = round(float(np.ptp(gaps)), 2)
    row['worst_snare_error_ms'] = round(1000 * worst / RATE, 3)
    return row


def summarize(rows):
    for key in [*NOTES, 'sweep', 'free']:
        group = [r for r in rows if r['kind'] == key]
        if not group:
            continue
        entries = sum(r['entries'] > 0 for r in group)
        covered = np.mean([r['coverage'] for r in group])
        kicks, picks, back, wanted = [sum(r[k] for r in group)
                                      for k in ('kicks', 'picks', 'return_matches', 'return_picks')]
        scheduled, total = [sum(r[k] for r in group) for k in ('return_scheduled', 'return_total')]
        print(f'{key:7} lead on {entries:3}/{len(group)}, coverage {covered:.1%}, '
              f'{kicks} kicks under {picks} picks, return {back}/{wanted} picks matched, '
              f'{scheduled}/{total} scheduled chugs')


def verify(rows, groove):
    """Set limits by partition. Unlabelled solos only count for timing and returns."""
    for row in rows:
        if row['min_gap_ms'] < 50 or row['early'] or row['return_held']:
            raise AssertionError(f"Double trigger or false lead over low riff: {row}")
        if abs(row['bpm'] / row['target'] - 1) > .03:
            raise AssertionError(f"Incorrect pulse: {row}")
        if row['kind'] == 'accent' and row['entries']:
            raise AssertionError(f"Isolated high accents are still a riff: {row}")
    for kind in ('high', 'mid', 'fast', 'sweep'):
        cases = [r for r in rows if r['kind'] == kind]
        if not cases:
            continue
        # At twice the pulse, backbeats and supporting kicks are twice
        # as frequent. Leave room for a nearby kick to cover a return.
        first_limit = 35 if groove else 30
        density_limit = .62 if groove else .42
        passed = sum(r['entries'] == 1 and r['exit_ms'] is not None and r['exit_ms'] < 300
                     and abs(r['return_first_ms']) <= first_limit for r in cases)
        if passed < .9 * len(cases) or np.mean([r['coverage'] for r in cases]) < .8:
            raise AssertionError(f'{kind}: only {passed}/{len(cases)} clean lead handoffs')
        kicks = sum(r['kicks'] for r in cases)
        if kicks > density_limit * sum(r['picks'] for r in cases) or min(r['kicks'] for r in cases) < 2:
            raise AssertionError(f'{kind}: lead accompaniment too busy or missing')

    def totals(field):
        return sum(r[field] for r in rows)

    if (totals('return_matches') < .97 * totals('return_picks') or
            totals('return_scheduled') < .93 * totals('return_total')):
        raise AssertionError('Missed too many returning chugs')


def run(engine, pool, split, include_free, groove):
    cases = [(split, kind, bpm, level, offset, 202612 + ix*834 + bpm*10 + iy + (split=='test')*235)
             for ix, kind in enumerate(NOTES)
             for bpm in (60, 68, 77, 88)
             for iy, (level, offset) in enumerate(((.09, 0), (.15, 1.5), (.23, 3), (.14, 5.25)))]
    rows = list(pool.map(lambda case: run_case(engine, case, groove), cases))
    if split == 'val':
        raw = samples(SOURCE/'russ.mehr-121213.mp3')
        for i, bpm in enumerate((60, 68, 77, 88)):
            rows.append(run_case(engine, (split, 'sweep', bpm, .19, 0, 72+i), groove, raw))
    if include_free:
        def test_file(pair):
            i, path = pair
            row = run_case(engine, (split, 'free', 68, .17, 0, i), groove, samples(path))
            row['file'] = path.name
            return row
        paths = sorted(SOURCE.glob(f'guitar_jam/{split}/*.wav'))
        if len(paths) != (59 if split == 'val' else 54):
            raise ValueError('Missing GuitarJam recordings. Run make fetch-di.')
        rows.extend(pool.map(test_file, enumerate(paths)))
    summarize(rows)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--split', choices=['val', 'test', 'all'], default='all')
    parser.add_argument('--describe', action='store_true',
                        help='report older engines without requiring Smart lead events')
    parser.add_argument('--library', type=Path, default=ROOT/'engine.dylib')
    parser.add_argument('--report', type=Path)
    parser.add_argument('--quick', action='store_true', help='omit free improvisations')
    parser.add_argument('--groove', action='store_true',
                        help='use Groove with full-time Auto, 66%% fills and 31%% humanize')
    parser.add_argument('--workers', type=int, default=4)
    args = parser.parse_args()
    engine = Engine(args.library)
    splits = ['val', 'test'] if args.split == 'all' else [args.split]
    data = {}
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        for split in splits:
            print(split, flush=True)
            data[split] = run(engine, pool, split, not args.quick, args.groove)
    suffix = 'groove-' if args.groove else ''
    path = args.report or ROOT/f'smart-{suffix}{args.split}.json'
    path.write_text(json.dumps(data, indent=2, allow_nan=False)+'\n')
    print(path)
    if not args.describe:
        for rows in data.values():
            verify(rows, args.groove)
        print('Lead, accent, return timing and snare checks passed.')


if __name__ == '__main__':
    main()
