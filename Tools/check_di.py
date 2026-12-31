"""Run raw guitar through the live engine without using an audio device."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes as ct
from functools import lru_cache
import json
from pathlib import Path
import numpy as np
import soundfile as sf
from scipy import signal

ROOT = Path('.build/di')
SOURCE = ROOT / 'source'
RATE = 48000
BRIDGE = SOURCE / 'fsbs/samples/bridge'
# Separate strikes and pitches for evaluation. Pair these with the original
# GuitarJam val/test split. No generated tones in this suite.
LOW = {'val': (10, 3, 5, 7, 9, 12), 'test': (13, 2, 4, 6, 8, 11)}


def isolated(split):
    paths = [p for p in sorted(BRIDGE.glob('*.flac'))
             if int(p.stem[-1]) % 2 == int(split == 'val')]
    return paths + [SOURCE / f'cabled_mess-{525000+i}.mp3' for i in LOW[split]]


def samples(path, seconds=None):
    with sf.SoundFile(path) as track:
        rate = track.samplerate
        x = track.read(-1 if seconds is None else int(seconds * rate),
                       dtype='float32', always_2d=True).mean(axis=1)
    if rate != RATE:
        x = signal.resample_poly(x, RATE, rate)
    return x


class Result:
    def __init__(self, events, output, stats):
        self.events = events
        self.output = output
        self.peak, self.rms = map(float, stats)
        self.picks = self.times(-1)
        self.kicks = self.times(0)
        self.snares = self.times(1, 70)
        tempo = events[events[:, 1] == -2]
        self.tempos = tempo[:, 2] / 1000.
        self.bpm = float(self.tempos[-1]) if len(tempo) else 0
        self.lock = float(tempo[0, 0] / RATE) if len(tempo) else None

    def times(self, drum, minimum=0):
        mask = (self.events[:, 1] == drum) & (self.events[:, 2] >= minimum)
        return self.events[mask, 0] / RATE


class Engine:
    def __init__(self, library=ROOT / 'engine.dylib'):
        dylib = ct.CDLL(str(Path(library).resolve()))
        self.process = dylib.replayDI
        pointer, integer = ct.c_void_p, ct.c_int
        self.process.argtypes = (pointer, integer, integer, pointer, pointer, integer,
                                 pointer, pointer)
        self.process.restype = integer
        self.with_intensity = getattr(dylib, 'replayDIWithIntensity', None)
        if self.with_intensity is not None:
            self.with_intensity.argtypes = (*self.process.argtypes, ct.c_float)
            self.with_intensity.restype = integer

    def run(self, track, *, mode=2, bpm=160, pedal=1, style=0, threshold=-40, lock=True,
            drums=3.7, punch=.75, fills=.44, humanize=.22, intensity=None, render=False):
        x = np.ascontiguousarray(track, dtype=np.float32)
        if x.ndim != 1 or not len(x):
            raise ValueError('Expected a nonempty mono guitar signal')
        params = np.array([mode, bpm, pedal, style, threshold, lock,
                           drums, punch, fills, humanize], dtype=np.float32)
        events = np.empty((int(220 * len(x) / RATE) + 1024, 3), np.int32)
        stats = np.zeros(2, np.float32)
        output = np.empty((len(x), 4), np.float32) if render else None
        args = (x.ctypes.data, len(x), RATE, params.ctypes.data, events.ctypes.data,
                len(events), output.ctypes.data if render else None, stats.ctypes.data)
        if intensity is None:
            count = self.process(*args)
        elif self.with_intensity is not None:
            count = self.with_intensity(*args, intensity)
        else:
            raise ValueError('Rebuild the DI test library to set Intensity')
        if count < 0:
            raise ValueError(f'Engine check failed (code {count})')
        return Result(events[:count].copy(), output, stats)


def match(expected, actual, tolerance=.025):
    """One-to-one matches in time order. Return signed errors in ms."""
    j, errors = 0, []
    for t in expected:
        while j < len(actual) and actual[j] < t - tolerance:
            j += 1
        if j < len(actual) and actual[j] <= t + tolerance:
            errors.append(float((actual[j] - t) * 1000))
            j += 1
    return errors


@lru_cache(maxsize=96)
def note(path):
    x = samples(path, 2)
    x /= np.max(abs(x[:RATE // 5]))
    # Label an attack independently of AutoDrum. Preserve pick noise and
    # pre-roll. A short fade avoids a splice click on tightly cut samples.
    start = int(np.argmax(abs(x) >= .10))
    pre = min(start, int(.016 * RATE))
    x = x[start-pre:].copy()
    n = min(len(x), max(48, min(pre, 144)))
    x[:n] *= np.linspace(0, 1, n)
    return x, pre


# Each step here is a 32nd at the displayed half-time BPM. Use fresh noise,
# timing offsets, dynamics and separate source takes in the two partitions.
PATTERNS = {
    'chugs': range(0, 64, 2),
    'double': range(64),
    'gallop': [i for i in range(64) if i % 4 != 3],
    'ties': [0, 2, 4, 6, 8, 12, 14, 15, 16, 19, 22, 24, 26, 27, 30,
             32, 38, 39, 40, 43, 45, 48, 50, 52, 54, 58, 60, 61],
    'ring': [0, 2, 4, 6, 8, 10, 12, 14, 16, 32, 34, 36, 38, 40, 48, 50, 52, 54, 56],
    'chords': [0, 4, 8, 12, 16, 20, 22, 23, 24, 26, 28, 32, 38, 40, 44, 48, 50, 52, 56, 60],
}


def riff(split, pattern, tempo, peak, seed, *, steps=None):
    """Schedule real dry attacks. Muting is an amplitude envelope, not a
    recording of a hand palm-muting these riffs. No tempo metadata enters Jam."""
    rng = np.random.default_rng(seed + (0 if split == 'val' else 9571))
    takes = (1, 3) if split == 'val' else (2, 4)
    low = LOW[split]
    positions = np.array(PATTERNS[pattern] if steps is None else steps)
    tick = 7.5 / tempo
    timing = positions * tick + rng.normal(0, .0045, len(positions))
    # Count-in of four quarter notes for Fixed tests.
    timing += 32 * tick
    x = rng.normal(0, .00020, int(96 * tick * RATE)).astype(np.float32)

    def put(path, when, level, length, damp):
        raw, pre = note(path)
        start = round(when * RATE) - pre
        n = min(len(raw), round(length * RATE) + pre, len(x) - start)
        y = raw[:n] * level
        if damp:
            y *= np.exp(-np.maximum(np.arange(n) - pre - .017 * RATE, 0) * damp / RATE)
        fade = min(n, int(.013 * RATE))
        y[-fade:] *= np.linspace(1, 0, fade)
        x[start:start+n] += y

    for i, (pos, t) in enumerate(zip(positions, timing)):
        gap = (timing[i+1] - t) if i+1 < len(timing) else min(.6, len(x)/RATE - t)
        level = peak * (1 if pos % 8 == 0 else rng.uniform(.52, .95))
        string = 'C2_s1' if i % 7 < 5 else 'F2_s1' if i % 7 == 5 else 'E2_s1'
        soft = '_soft' if i % 5 == 3 else ''
        file = BRIDGE / f'{string}{soft}_0{takes[i%2]}.flac'
        if pattern in ('gallop', 'ties') or (pattern == 'double' and pos >= 32):
            file = SOURCE / f'cabled_mess-{525000+low[i%len(low)]}.mp3'
        if pattern == 'chords':
            put(file, t, level, min(.77, gap+.008), 2)
            put(BRIDGE / f'C3_s2_0{takes[i%2]}.flac', t + rng.uniform(.006, .022),
                .68 * level, min(.75, gap), 3)
        elif pattern == 'ring' and gap > 3 * tick:
            put(file, t, level, .70*gap, 0)
        else:
            put(file, t, level, min(.25, gap*rng.uniform(.78, 1.08)), rng.uniform(13, 34))
    return x, timing


def controlled(engine, case):
    split, pattern, tempo, peak, seed = case
    x, expected = riff(*case)
    a = engine.run(x)
    errors = match(expected, a.picks)
    # Match reactive kicks separately. Extra Smart supporting hits are allowed.
    kick_errors = match(expected, a.kicks)
    grid = np.arange(40, 96, 16) * (7.5 / tempo)
    # Half-time backbeats are on beats two and four of each bar.
    b = engine.run(x, mode=1, bpm=tempo, pedal=0, humanize=0, fills=0)
    if not np.array_equal(b.picks, b.kicks):
        raise AssertionError('Follow skipped a detected stroke')
    if len(grid) != len(b.snares) or np.max(abs(grid - b.snares)) > 1.1/RATE:
        raise AssertionError(f'Fixed snare off grid {case} {b.snares} vs {grid}')
    if len(a.tempos) != 1 or len(a.snares) < 2:
        raise AssertionError(f'Lost clock: {case} {a.tempos}')
    # A late pick which completes acquisition can itself coincide with
    # the first backbeat. All subsequent events use the fitted grid.
    stable = a.snares[a.snares > a.lock + .002]
    spacing = np.max(abs(np.diff(stable)-120/a.bpm), initial=0.)
    if spacing > .0014:
        raise AssertionError(f'Unstable snare: {case} {spacing}')
    return dict(pattern=pattern, bpm=tempo, peak=peak, seed=seed, total=len(expected),
                matched=len(errors), extra=len(a.picks)-len(errors), kicks=len(kick_errors),
                matched_50ms=len(match(expected, a.picks, .050)),
                lock=a.bpm, lock_s=round(a.lock-expected[0], 3), errors=errors,
                closest_kicks_ms=round(float(np.min(np.diff(a.kicks))*1000), 2),
                snare_max_ms=round(float(spacing*1000), 3))


def battery(engine, pool, split):
    if split == 'sweep':
        # Reuse the test recordings with new speeds, accents, noise and jitter.
        cases = [('test', pattern, bpm, peak, 90613 + int(peak*100)*7 + bpm*300 + ix*743)
                 for ix, pattern in enumerate(PATTERNS)
                 for bpm in (62, 66, 72, 79, 84, 90) for peak in (.10, .14, .21)]
    else:
        cases = [(split, pattern, bpm, peak, 137*ix + 17*bpm + int(peak*100))
                 for ix, pattern in enumerate(PATTERNS)
                 for bpm in (60, 68, 77, 88) for peak in (.09, .18)]
    rows = list(pool.map(lambda case: controlled(engine, case), cases))
    for pattern in [*PATTERNS, 'all']:
        tests = [r for r in rows if r['pattern'] == pattern or pattern == 'all']
        total, hits, extra, kicks = [sum(t[k] for t in tests)
                                    for k in ('total', 'matched', 'extra', 'kicks')]
        locked = sum(abs(t['lock']/t['bpm']-1) <= .03 for t in tests)
        errors = np.abs([v for t in tests for v in t['errors']])
        print(f'{pattern:8} attacks {hits}/{total} +{extra}, Smart {kicks}/{total}, '
              f'lock ±3% {locked}/{len(tests)}, median / p95 {np.median(errors):.1f} / '
              f'{np.percentile(errors,95):.1f} ms')
    return rows


def isolated_runs(engine, pool, split):
    paths = isolated(split)
    if split == 'val':
        paths += [SOURCE/'nobody0101-717652.mp3']
    if len(paths) != (69 if split == 'val' else 66):
        raise ValueError('Missing, new or incomplete DI fixtures. Run make fetch-di.')

    def analyze(path):
        x = samples(path, 6)
        x /= np.max(abs(x))
        # A late note is a failure too, even if it only fires once.
        rows = []
        for level in (.08, .16, .32):
            a = engine.run(x * level, pedal=0)
            rows.append(dict(name=path.name, level=level, n=len(a.picks),
                             first=float(a.picks[0]) if len(a.picks) else None))
        return rows

    rows = [row for take in pool.map(analyze, paths) for row in take]
    once = sum(r['n'] == 1 and r['first'] < .100 for r in rows)
    print(f'Single notes at 3 levels: {once}/{len(rows)} fired once within 100 ms, '
          f'{sum(max(0,r["n"]-1) for r in rows)} extra triggers.')
    return rows


def human_runs(engine, pool, split):
    """These improvisations have no reference tempo or pick annotations.
    Score consistency between input gains, never correctness against them."""
    files = sorted(SOURCE.glob(f'guitar_jam/{split}/*.wav'))
    if len(files) != (59 if split == 'val' else 54):
        raise ValueError(f'Incomplete GuitarJam {split} split. Run make fetch-di.')

    def analyze(path):
        x = samples(path)
        center = engine.run(x)
        record = dict(name=path.name, seconds=len(x)/RATE, bpm=center.bpm,
                      lock=center.lock, picks=len(center.picks), kicks=len(center.kicks),
                      snare=len(center.snares), peak=center.peak)
        for key, gain in (('quiet', .5), ('loud', 2.)):
            other = engine.run(x * gain)
            record[key] = dict(count=len(other.picks), bpm=other.bpm,
                               same=len(match(center.picks, other.picks, .016)))
        return record

    rows = list(pool.map(analyze, files))
    print(f'GuitarJam {split}: {len(files)} unedited files, '
          f'{sum(t["seconds"] for t in rows)/60:.1f} min. '
          f'{sum(bool(t["bpm"]) for t in rows)} locks at original gain.')
    for side in ('quiet', 'loud'):
        common = sum(t[side]['same'] for t in rows)
        total = sum(t['picks'] + t[side]['count'] for t in rows)
        same = sum(abs(t['bpm'] - t[side]['bpm']) < .03*t['bpm'] for t in rows)
        print(f'  {side}: pick agreement {2*common/total:.1%}, '
              f'same tempo ±3% on {same}/{len(rows)}.')
    return rows


# Freesound CC0 previews. E1 and the muted loop are clean stress cases.
# A direct signal path is not documented for those two.
PERFORMANCES = [
    ('loudernoises-452845', 'G strum'), ('loudernoises-452846', 'D strum'),
    ('loudernoises-452847', 'A strum'), ('loudernoises-453384', 'strum + arpeggio'),
    ('minus_28_and_falling-557299', 'E1 open/muted/ghost'),
    ('oceansonmars-716632', 'muted 90'), ('Khoon-151009', 'direct 95'),
    ('mil_dew-613906', 'direct 71'), ('russ.mehr-121213', 'DI sweep'),
    ('unfa-full', 'drop D'),
]


def performances(engine, pool):
    def analyze(item):
        filename, label = item
        x = samples(SOURCE / (filename + '.mp3'))
        x /= np.max(abs(x))
        rows = []
        for level in ((.19,) if label == 'drop D' else (.12, .19, .31)):
            a = engine.run(x * level)
            rows.append(dict(name=label, file=filename, level=level, seconds=len(x)/RATE,
                             picks=len(a.picks), kicks=len(a.kicks), snares=len(a.snares),
                             bpm=a.bpm, lock=a.lock, peak=a.peak,
                             times=a.picks.round(5).tolist()))
        return rows

    rows = [row for take in pool.map(analyze, PERFORMANCES) for row in take]
    for r in rows:
        if r['level'] == .19:
            print(f'{r["name"]:20} {r["picks"]:4} attacks, {r["kicks"]:4} kicks, '
                  f'{r["bpm"]:6.2f} BPM' if r['bpm'] else
                  f'{r["name"]:20} {r["picks"]:4} attacks, no tempo lock')
    return rows


def personal(engine, path):
    x = samples(path)
    rows = []
    for db in (-6, -3, 0, 3, 6):
        a = engine.run(x * 10**(db/20))
        print(f'Take at {db:+} dB: {len(a.picks)} attacks, {len(a.kicks)} kicks, '
              f'{len(a.snares)} backbeats, {a.bpm:.2f} BPM.')
        rows.append(dict(db=db, bpm=a.bpm, lock=a.lock, picks=len(a.picks),
                         kicks=len(a.kicks), snares=len(a.snares)))
    return rows


def regressions(report):
    failures = []
    for split in ('val', 'test', 'sweep'):
        if split not in report:
            continue
        checks = report[split]
        riffs = checks['riffs']
        notes = checks.get('notes', [])
        single = sum(r['n'] == 1 and r['first'] < .1 for r in notes)
        locked = sum(abs(r['lock']/r['bpm'] - 1) <= .03 for r in riffs)
        if single < .95 * len(notes):
            failures.append(f'{split}: fewer than 95% of single notes fired exactly once')
        if locked < .90 * len(riffs):
            failures.append(f'{split}: too many initial tempo errors')
        steady = [r for r in riffs if r['pattern'] in ('chugs', 'double', 'gallop')]
        if sum(r['matched'] for r in steady) < .95 * sum(r['total'] for r in steady):
            failures.append(f'{split}: missed over 5% of rapid attacks')
        if sum(r['kicks'] for r in steady) < .95 * sum(r['total'] for r in steady):
            failures.append(f'{split}: Smart skipped over 5% of rapid attacks')
        if min(r['closest_kicks_ms'] for r in riffs) < 50:
            failures.append(f'{split}: two kicks closer than 50 ms')
        if sum(r['extra'] for r in riffs) > .05 * sum(r['total'] for r in riffs):
            failures.append(f'{split}: too many unmatched detections')
    for row in report.get('performances', []):
        name = row['name']
        expected = {'direct 95': 95, 'muted 90': 90, 'direct 71': 71}.get(name)
        if expected and abs(row['bpm']/expected - 1) > .03:
            failures.append(f'{name} at peak {row["level"]}: expected {expected} BPM, got {row["bpm"]}')
        if name.endswith(' strum') and row['kicks'] != 1:
            failures.append(f'{name}: expected one kick')
        if name.startswith('E1 ') and row['picks'] != 8:
            failures.append('Expected eight attacks in the drop-E recording')
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--split', choices=['val', 'test', 'all'], default='all')
    group.add_argument('--sweep', action='store_true',
                       help='run only the 108 additional tempo and gain combinations')
    parser.add_argument('--library', type=Path, default=ROOT / 'engine.dylib')
    parser.add_argument('--report', type=Path)
    parser.add_argument('--take', type=Path, help='also replay a local, unmodified DI with gain offsets')
    parser.add_argument('--describe', action='store_true', help='report historical scores without failing on regressions')
    parser.add_argument('--workers', type=int, default=4)
    args = parser.parse_args()
    engine = Engine(args.library)
    report = {}
    splits = ('val', 'test') if args.split == 'all' else (args.split,)
    if args.sweep:
        splits = ('sweep',)
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        for split in splits:
            print(f'--- {split} ---', flush=True)
            if split == 'sweep':
                report[split] = dict(riffs=battery(engine, pool, split))
                continue
            report[split] = dict(notes=isolated_runs(engine, pool, split),
                                 riffs=battery(engine, pool, split),
                                 improvisations=human_runs(engine, pool, split))
        if 'val' in splits:
            report['performances'] = performances(engine, pool)
    if args.take:
        report['take'] = personal(engine, args.take)
    label = 'sweep' if args.sweep else args.split
    path = args.report or ROOT / f'results-{label}.json'
    path.write_text(json.dumps(report, indent=2, allow_nan=False) + '\n')
    print(f'Detailed results in {path}')
    failures = regressions(report)
    if failures and not args.describe:
        raise SystemExit('\n'.join(failures))


if __name__ == '__main__':
    main()
