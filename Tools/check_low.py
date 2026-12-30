"""Compare the same low-string attacks with ringing and damped tails."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import numpy as np
from check_di import BRIDGE, Engine, RATE, ROOT, SOURCE, LOW, match, note, samples
from check_smart import score


def phrase(split, kind, gap, level, seed):
    # Use exactly the same order, onset jitter, gain and tempo for a
    # melody and its muted control. Only change the note decay envelope.
    rng = np.random.default_rng(seed)
    takes = (1, 3) if split == 'val' else (2, 4)
    start = .24
    dt = 15 / 68
    begin = start + 14 * dt
    end = begin + gap * 20
    return_times = end + np.arange(22) * dt/2
    x = rng.normal(0, .00014, round((return_times[-1] + dt) * RATE)).astype('f4')

    def add(i, when, length, name, muted):
        if name == 'low':
            path = SOURCE / f'cabled_mess-{525000 + LOW[split][i % 6]}.mp3'
        else:
            path = BRIDGE / f'{name}_0{takes[i%2]}.flac'
        raw, pre = note(path)
        pos = round((when + rng.normal(0, .002)) * RATE) - pre
        n = min(len(raw), round(length*RATE) + pre)
        strength = level * rng.uniform(.66, 1.)
        tail = rng.uniform(15, 32)
        ringing = rng.uniform(.5, 3.)
        d = tail if muted else ringing
        part = raw[:n] * strength * np.exp(-d*np.maximum(0, np.arange(n)-pre-.014*RATE)/RATE)
        fade = min(n, round(.009*RATE))
        part[-fade:] *= np.linspace(1, 0, fade)
        x[pos:pos+n] += part

    for i in range(14):
        add(i, start+i*dt, dt*.94, 'C2_s1' if i%4 else 'E2_s1', True)
    pattern = ['C2_s1', 'E2_s1', 'F2_s1', 'A2_s2', 'E2_s1', 'F2_s1', 'C2_s1']
    for i in range(20):
        name = pattern[i % len(pattern)]
        if kind == 'repeat':
            name = 'E2_s1'
        if kind == 'descend' and i < 6:
            name = ['G4_s6', 'E4_s6', 'B3_s5', 'G3_s4', 'E3_s3', 'C3_s2'][i]
        if kind == 'accent' and i%4 == 2:
            name = 'A2_s2'
        mute = kind == 'muted' or (kind == 'accent' and i%4 != 2)
        add(i, begin+i*gap, gap, name, mute)
    for i, when in enumerate(return_times):
        add(i, when, .46*dt, 'low' if seed % 2 else 'C2_s1', True)
    return x, begin, end, return_times


THRASH = dict(mode=0, style=2, bpm=120, humanize=.31, intensity=1, fills=1, drums=4, punch=1)
GROOVE = dict(mode=0, style=4, bpm=160, humanize=.31, fills=.66, drums=3.5)
FIXED = dict(mode=1, bpm=68, humanize=0, fills=0)


def run_case(engine, case, groove, thrash=False):
    split, kind, gap, level, seed = case
    x, begin, end, returns = phrase(*case)
    params = THRASH if thrash else GROOVE if groove else FIXED
    y = engine.run(x, **params)
    row = score(y, begin, end, returns)
    def late(v):
        return v[(v >= begin+gap*6) & (v < end-.015)]
    row.update(split=split, kind=kind, gap=gap, level=level, seed=seed,
               late_picks=len(late(y.picks)), late_kicks=len(late(y.kicks)),
               late_matches=len(match(late(y.picks), late(y.kicks))))
    target = 136 if groove or thrash else 68
    tolerance = .006 * .31 * RATE + 2.1 if groove or thrash else 1.1
    interval = 60 if thrash else 120
    if len(y.tempos) != 1 or abs(y.bpm/target - 1) > .03 or len(y.snares) < 4:
        raise AssertionError(f'Lost tempo for {case}')
    # In Thrash, the pick confirming a lock can itself fall on the snare.
    # startClock plays a late acquisition tick immediately, then continues
    # from the original grid. Check that one tick against its catch-up bound.
    errors = (np.diff(y.snares) - interval/y.bpm) * RATE
    row['lock_catchup_ms'] = 0.
    if thrash and y.snares[0] - y.lock <= .002:
        if not -.32*RATE*15/y.bpm - tolerance <= errors[0] <= tolerance:
            raise AssertionError(f'Late first snare for {case}')
        row['lock_catchup_ms'] = round(float(errors[0]*1000/RATE), 3)
        errors = errors[1:]
    row['max_snare_error_ms'] = round(float(np.max(abs(errors))*1000/RATE), 3)
    if np.max(abs(errors)) > tolerance:
        raise AssertionError(f'Lost backbeat for {case}')
    return row


def verify(rows, groove, thrash=False):
    for r in rows:
        if r['early'] or r['return_held'] or r['min_gap_ms'] < 50:
            raise AssertionError(f'Unstable kick handoff: {r}')
        if r['kind'] in ('muted', 'accent'):
            if r['entries']:
                raise AssertionError(f'Switched away from a muted riff: {r}')
        elif r['entries'] != 1 or r['exit_ms'] is None or r['exit_ms'] > 250:
            raise AssertionError(f'Expected a single lead and return: {r}')
    for kind in ('low', 'repeat', 'descend'):
        cases = [r for r in rows if r['kind'] == kind]
        if np.mean([r['coverage'] for r in cases]) < .82:
            raise AssertionError(f'{kind}: entered lead too late')
        kicks = sum(r['late_kicks'] for r in cases)
        if not 0 < kicks < (.68 if groove or thrash else .42) * sum(r['late_picks'] for r in cases):
            raise AssertionError(f'{kind}: missing or busy backing pattern')
    # A same-pitch change of articulation may take the first chug to
    # identify. All ensuing chugs should rejoin on the attack.
    if sum(r['return_matches'] for r in rows) < .958 * sum(r['return_picks'] for r in rows):
        raise AssertionError('Too many misses on the return to palm mutes')


def returns_to_take(e, path, groove=False, thrash=False):
    # The optional local recording should contain only real palm mutes.
    # Test the unmodified recording first, then make overlapping splices
    # in memory at different points in it. Do not save any guitar audio.
    x = samples(path)
    params = THRASH if thrash else GROOVE if groove else {}
    dry = e.run(x, **params)
    if dry.times(-4).size or len(dry.picks) < 9:
        raise AssertionError('Expected a recording of consecutive palm mutes')
    riff, _, end, _ = phrase('val', 'low', .186, .13, 1417)
    intro = riff[:round(end*RATE)]
    delays, total, matched = [], 0, 0
    for first in dry.picks[:min(48, len(dry.picks)-7)]:
        offset = max(0, round((first-.025)*RATE))
        cut = x[offset:offset + round(2.12*RATE)]
        y = e.run(np.concatenate((intro, cut)), **(params or FIXED))
        changes = y.times(-4)
        if len(changes) < 2 or changes[0] >= end or changes[1] < end:
            raise AssertionError(f'Lead did not resolve near {first:.3f}s')
        delays.append(changes[1]-end)
        triggers = y.picks[y.picks >= end]
        total += len(triggers)
        matched += len(match(triggers, y.kicks[y.kicks >= end], .035))
    print(f'Local DI at {dry.bpm:.2f} BPM: {len(dry.picks)} attacks, {len(dry.kicks)} kicks, '
          f'{len(match(dry.picks, dry.kicks))} paired within 25 ms, '
          f'{len(delays)} overlapping returns, {matched}/{total} matched within 35 ms. '
          f'Median exit {np.median(delays)*1000:.0f} ms.')
    if matched < total * .96 or np.median(delays) > .12:
        raise AssertionError('Slow return to recorded chugs')


def varied_returns(e, path):
    # Measure against the attacks in the *uncut* take. An edit can change
    # which transient the detector hears first. Randomize both the silence
    # and the length of the natural guitar pickup before the first stroke.
    x = samples(path)
    original = e.run(x).picks
    if len(original) < 9:
        raise ValueError('Expected at least nine recorded chugs')

    def run(i):
        rng = np.random.default_rng(1983 + i)
        kind = ('low', 'repeat', 'descend')[i % 3]
        level = rng.choice([.07, .11, .18])
        gap = rng.choice([.122, .152, .176, .198, .237])
        riff, begin, end, _ = phrase('val' if i % 3 == 2 else 'test',
                                     kind, gap, level, 920 + i)
        intro = riff[:round((end-.007)*RATE)].copy()
        fade = round(.015*RATE)
        intro[-fade:] *= np.linspace(1., 0, fade)
        first = original[rng.integers(0, len(original)-7)]
        pickup = rng.choice([.008, .012, .02, .03, .04, .06])
        rest = rng.choice([0., .015, .035, .08, .16, .21])
        start = len(intro)/RATE + rest + pickup
        cut = x[round((first-pickup)*RATE):round((first+1.32)*RATE)].copy()
        rise = round(min(.008, pickup-.002)*RATE)
        cut[:rise] *= np.linspace(0., 1., rise)
        y = e.run(np.concatenate((intro, np.zeros(round(rest*RATE), 'f4'), cut)),
                  **(THRASH if i % 2 else GROOVE))
        target = original[(original >= first-.001) & (original <= first+1.32)] - first + start
        def under_lead(events):
            return np.sum((events >= begin+.55) & (events <= end-.06))
        return (int(bool(match([start], y.kicks, .035))), len(match(target, y.kicks, .035)),
                len(target), under_lead(y.kicks), under_lead(y.picks),
                int(np.sum(y.times(-4) >= end-.03) == 1))

    with ThreadPoolExecutor(max_workers=4) as pool:
        first, hits, total, kicks, picks, exits = np.sum(list(pool.map(run, range(144))), axis=0)
    print(f'Varied edits: {first}/144 first hits and {hits}/{total} returning strokes '
          f'within 35 ms of the uncut take. {kicks} kicks under {picks} lead picks. '
          f'{exits}/144 single exits.')
    if first < 85 or hits < total*.87 or kicks > picks*.62 or exits < 140:
        raise AssertionError('Check the return from low leads across different rests')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--split', choices=['val', 'test', 'all'], default='all')
    parser.add_argument('--library', type=Path, default=ROOT/'engine.dylib')
    parser.add_argument('--report', type=Path)
    parser.add_argument('--describe', action='store_true')
    styles = parser.add_mutually_exclusive_group()
    styles.add_argument('--groove', action='store_true')
    styles.add_argument('--thrash', action='store_true',
                        help='Thrash in Auto with full intensity, punch and fills')
    parser.add_argument('--take', type=Path, help='Optional local chug-only DI')
    parser.add_argument('--varied', action='store_true',
                        help='Also test 144 edits of --take with varied gaps and styles')
    args = parser.parse_args()
    if args.varied and not args.take:
        parser.error('--varied requires --take')
    e = Engine(args.library)
    splits = ['val', 'test'] if args.split == 'all' else [args.split]
    kinds = ['low', 'repeat', 'descend', 'muted', 'accent']
    cases = [(split, kind, gap, level, 1417 + (split == 'test') * 882 + i * 15 + j)
             for split in splits for kind in kinds
             for i, gap in enumerate((.100, .137, .186, .22, .297))
             for j, level in enumerate((.08, .16, .26))]
    with ThreadPoolExecutor(max_workers=4) as pool:
        rows = list(pool.map(lambda case: run_case(e, case, args.groove, args.thrash), cases))
    label = 'thrash-' if args.thrash else 'groove-' if args.groove else ''
    path = args.report or ROOT/f'low-{label}{args.split}.json'
    path.write_text(json.dumps(rows, indent=2, allow_nan=False)+'\n')
    for k in kinds:
        r = [q for q in rows if q['kind']==k]
        print(k, len(r), 'active', sum(t['coverage']>0 for t in r),
              'coverage', round(np.mean([t['coverage'] for t in r]),3),
              'late kicks/picks, return matches/picks', *[sum(t[f] for t in r) for f in
               ['late_kicks','late_picks','return_matches','return_picks']],
              'left in lead', sum(t['return_held'] for t in r))
    print(path)
    if not args.describe:
        verify(rows, args.groove, args.thrash)
    if args.take:
        returns_to_take(e, args.take, args.groove, args.thrash)
    if args.varied:
        varied_returns(e, args.take)


if __name__ == '__main__':
    main()
