"""Build a reviewable local sample bank from one take or a directory of WAVs."""
import argparse
import json
import re
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly, find_peaks

from render import SR, HOP, load, save, regions, yin, rms


def transitions(x):
    """Find abrupt spectral-envelope changes inside one connected region."""
    if len(x) < 32*HOP:
        return []
    frames = np.lib.stride_tricks.sliding_window_view(x, 4*HOP)[::HOP]
    # Smooth over groups of FFT bins so a small vibrato does not look like a new vowel.
    spec = np.abs(np.fft.rfft(frames*np.hanning(4*HOP), axis=1)[:, :120])
    bands = np.sqrt(spec.reshape(len(frames), 20, 6).sum(axis=2))
    bands /= np.maximum(np.linalg.norm(bands, axis=1, keepdims=True), 1e-9)
    # Compare 25 ms patches on either side of a 15 ms gap.
    patches = np.mean(np.lib.stride_tricks.sliding_window_view(bands, 5, axis=0), axis=2)
    score = np.linalg.norm(patches[8:]-patches[:-8], axis=1)
    peaks, _ = find_peaks(score, height=.46, prominence=.19, distance=16)
    energy = rms(x)
    smooth = np.convolve(energy, np.ones(4)/4, 'valid')
    rises, _ = find_peaks(smooth[4:] / np.maximum(smooth[:-4], .01),
                          height=2.5, distance=16)
    candidates = [int(i+4) for i in rises]
    # Prefer the leading edge of a strong attack over a nearby spectral peak.
    for i in peaks:
        center = int(i+8)
        if all(abs(t-center) >= 12 for t in candidates):
            floor = center-8 + int(np.argmin(energy[center-8:center+6]))
            candidates.append(floor if energy[floor] < .75*energy[center] else center)
    edges = []
    for i in sorted(candidates):
        if 16 <= i <= len(x)//HOP-16 and (not edges or i*HOP-edges[-1]>=16*HOP):
            edges.append(i*HOP)
    return edges


def spans(x, cuts=None, gap_ms=45, gate=.025):
    if cuts is None:
        return regions(x, gate, max(1, round(gap_ms / 5)))
    edges = [0, *(round(t * SR) for t in cuts), len(x)]
    if min(np.diff(edges)) < SR * .05:
        raise ValueError('Cuts must be ascending internal times with at least 50 ms per slice')
    return list(zip(edges, edges[1:]))


def estimate(x):
    # Vote on measured frames only. Interpolated silence must not influence the root.
    low = resample_poly(x, 1, 4)
    f = np.array([yin(low[i:i+360]) for i in range(0, len(low)-359, HOP//4)])
    valid = f[f > 0]
    if len(valid) < 2:
        return None, 0.
    cents = 1200 * np.log2(valid)
    hist, edges = np.histogram(cents, bins=np.arange(6000, 13201, 50))
    center = edges[np.argmax(np.convolve(hist, np.ones(5), 'same'))] + 25
    group = valid[abs(cents - center) <= 125]
    return round(float(np.median(group)), 2), round(len(group) / len(f), 3)


def build(source, dest, cuts=None, gap_ms=45, gate=.025, connected=False):
    if not 0 < gate < 1 or not 5 <= gap_ms <= 2000:
        raise ValueError('Gate must be between 0 and 1, gap between 5 and 2000 ms')
    batch = source.is_dir()
    if connected and (batch or cuts is not None):
        raise ValueError('Connected mode requires one recording without manual cuts')
    if batch and cuts is not None:
        raise ValueError('Use cuts with a single recording')
    if dest.exists():
        raise FileExistsError('Choose a new bank directory')
    if batch:
        files = sorted((p for p in source.iterdir() if p.is_file()
                        and p.suffix.lower() == '.wav' and not p.name.startswith('.')),
                       key=lambda p: [int(s) if s.isdigit() else s.lower()
                                      for s in re.split(r'(\d+)', p.name)])
    else:
        files = [source]
    items = []
    for path in files:
        x = load(path)
        bounds = spans(x, cuts, gap_ms, gate)
        if not bounds:
            raise ValueError(f'No active audio in {path.name}')
        if batch:  # respect existing boundaries, trim only the outer silence
            bounds = [(bounds[0][0], bounds[-1][1])]
        if connected:
            split = []
            for a, b in bounds:
                edges = [a, *(a+t for t in transitions(x[a:b])), b]
                split.extend(zip(edges, edges[1:]))
            bounds = split
        for a, b in bounds:
            clip = x[a:b]
            root, support = estimate(clip)
            items.append((dict(source=path.name, start=a, end=b, root_hz=root if support >= .1 else None,
                               support=support, review=support < .55 or not root or root < 100), clip))
    if not items:
        raise ValueError('No WAV files')
    dest.mkdir(parents=True)
    for i, (_, clip) in enumerate(items, 1):
        save(dest / f'{i:03}.wav', clip)
    manifest = dict(version=1, sample_rate=SR, slices=[m for m, _ in items])
    (dest / 'bank.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf8')
    return manifest


def read_bank(path):
    data = json.loads((path / 'bank.json').read_text(encoding='utf8'))
    if data['version'] != 1 or data['sample_rate'] != SR or not data['slices']:
        raise ValueError('Invalid bank format')
    samples = []
    for i, meta in enumerate(data['slices'], 1):
        rate, x = wavfile.read(path / f'{i:03}.wav')
        root = meta['root_hz']
        if (rate != SR or x.dtype != np.int16 or x.ndim != 1
                or len(x) != meta['end'] - meta['start'] or len(x) < 7 * HOP
                or (root is not None and not 50 <= root <= 2000)):
            raise ValueError(f'Invalid slice {i}')
        samples.append((meta['start'], x.astype(float)/30000, root))
    return samples


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('dest', type=Path)
    parser.add_argument('--cuts', type=float, nargs='+')
    parser.add_argument('--gap-ms', type=float, default=45)
    parser.add_argument('--connected', action='store_true', help='split joined syllables by spectral changes')
    parser.add_argument('--gate', type=float, default=.025)
    items = build(**vars(parser.parse_args()))['slices']
    print(len(items), 'slices. Review:', [i for i, s in enumerate(items, 1) if s['review']])
