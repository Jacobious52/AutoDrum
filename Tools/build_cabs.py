"""Rebuild the checked-in 48 kHz mono cabinet filters with NumPy and SciPy.

Pass the path to content/irs/Modern 4x12 from the revision in Cabinet-Credits.txt.
This is optional and doesn't run as part of the app build.
"""
from pathlib import Path
import hashlib
import sys

import numpy as np
from scipy.io import wavfile

files = [
    ("75 W + bright 60 W, 1", "a81271eab39d32dd44aa4bb888d1f2eae07891012dd6002b8eedac65ed74a17b", .59),
    ("75 W + bright 60 W, 2", "f8d060b11b665d9879369de31405bce2cdd9231e274f7ce8e4138f85501a5494", .63),
    ("dark 60 W + 75 W", "06b8fef69b34a8056b90fcc57677dc7224292d4256da4e99c574dc491b46dd1c", .51),
]
bank = np.zeros((len(files), 8192), dtype="<f4")
for row, (blend, checksum, level) in zip(bank, files):
    path = Path(sys.argv[1]) / f"Modern 4x12, blend, {blend}.wav"
    if hashlib.sha256(path.read_bytes()).hexdigest() != checksum:
        raise ValueError(f"Wrong revision of {path.name}")
    rate, data = wavfile.read(path)
    assert rate == 48000 and data.ndim == 1
    x = data.astype(np.float64)
    start = np.flatnonzero(np.abs(x) > np.max(np.abs(x)) * .003)[0]
    impulse = x[start:start + len(row)]
    impulse[-512:] *= np.cos(np.linspace(0, np.pi / 2, 512)) ** 2
    row[:] = impulse * (level / np.linalg.norm(impulse))
bank.tofile(Path(__file__).resolve().parents[1] / "Resources/Cabinets.fir")
