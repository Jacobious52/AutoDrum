"""Fetch the opt-in CC0 guitar fixtures. Only this tool uses the network."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile

SOURCE = Path('.build/di/source')
MANIFEST = Path(__file__).with_name('di_sources.txt')
GUITAR_JAM = ('https://huggingface.co/datasets/Julian-br/GuitarJam/resolve/'
              '2d467bfec90af19301b01123494f4b2ba64c5a3a/')
FSBS = ('https://github.com/freepats/electric-guitar-FSBS-direct/releases/download/'
        '2022-09-11/EGuitarFSBS-direct-SFZ+FLAC-20220911.7z')
FREESOUND = 'https://cdn.freesound.org/previews/'


def sources():
    for line in MANIFEST.read_text().splitlines():
        if not line or line.startswith('#'):
            continue
        digest, path, *preview = line.split()
        if path == 'fsbs.7z':
            url = FSBS
        elif re.fullmatch(r'guitar_jam/(val|test)/[0-9]{3}\.wav', path):
            url = GUITAR_JAM + path
        elif (re.fullmatch(r'[\w.]+-(\d+|full)\.mp3', path) and len(preview) == 1 and
              re.fullmatch(r'\d+/\d+_\d+-hq\.mp3', preview[0])):
            url = FREESOUND + preview[0]
        else:
            raise ValueError(f'Unexpected source {path}')
        yield SOURCE / path, url, digest


def verify(path, digest):
    h = hashlib.sha256()
    with path.open('rb') as audio:
        for part in iter(lambda: audio.read(1 << 20), b''):
            h.update(part)
    if h.hexdigest() != digest:
        raise ValueError(f'Unexpected content in {path}. Check the source before using it.')


def download(item):
    dest, url, digest = item
    if dest.exists():
        verify(dest, digest)
        return
    dest.parent.mkdir(exist_ok=True, parents=True)
    # Only publish a complete download with the pinned checksum.
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        path = Path(tmp) / dest.name
        subprocess.run(['curl', '-fsSL', '--proto', '=https', '--proto-redir', '=https',
                        '--max-filesize', '80000000', '--retry', '2', '--max-time', '180',
                        url, '-o', str(path)], check=True)
        verify(path, digest)
        path.replace(dest)


def main():
    urls = list(sources())
    with ThreadPoolExecutor(max_workers=4) as pool:
        for i, _ in enumerate(pool.map(download, urls), 1):
            if i % 20 == 0:
                print(f'Checked {i}/{len(urls)}', flush=True)
    # The archive hash is verified above. Extract just the direct guitar
    # samples and their documentation, never anything into the app bundle.
    bank = SOURCE / 'fsbs'
    bank.mkdir(exist_ok=True)
    subprocess.run(['bsdtar', '-xf', str(SOURCE / 'fsbs.7z'), '--strip-components=1',
                    '-C', str(bank), '*/samples/bridge/*.flac', '*/LICENSE.txt',
                    '*/README.txt'], check=True)
    count = len(list(bank.glob('samples/bridge/*.flac')))
    if count != 122:
        raise ValueError(f'Expected 122 direct samples, found {count}')
    print(f'Verified {len(urls)} sources and extracted {count} Fender DI notes in {SOURCE}.')


if __name__ == '__main__':
    main()
