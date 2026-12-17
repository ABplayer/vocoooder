"""Offline monophonic guitar-controlled sampler. Times are seconds unless noted."""
import argparse
import json
from math import gcd
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly, find_peaks
from scipy.ndimage import median_filter

SR = 48000
HOP = 240  # 5 ms


def load(path):
    rate, x = wavfile.read(path)
    if x.dtype == np.uint8:
        x = x.astype(float) - 128
    x = x.astype(float)
    if x.ndim == 2:
        x = x.mean(axis=1)
    if not x.size or not np.isfinite(x).all():
        raise ValueError("Empty or invalid WAV")
    if rate != SR:
        g = gcd(SR, rate)
        x = resample_poly(x, SR // g, rate // g)
    return x / max(np.max(abs(x)), 1e-10)


def save(path, x):
    wavfile.write(path, SR, (np.clip(x, -1, 1) * 30000).astype(np.int16))


def rms(x):
    frames = np.pad(x, (0, -len(x) % HOP)).reshape(-1, HOP)
    return np.sqrt(np.mean(frames ** 2, axis=1))


def regions(x, gate, gap):
    active = np.flatnonzero(rms(x) > gate)
    if not len(active):
        return []
    groups = np.split(active, np.where(np.diff(active) > gap)[0] + 1)
    return [(int(a[0] * HOP), min(len(x), int((a[-1] + 1) * HOP)))
            for a in groups if a[-1] - a[0] >= 6]


def notes(x):
    # Compare energy on both sides of an attack, including re-picks without silence.
    e = rms(x)
    smooth = np.convolve(np.pad(e, 1), np.ones(3) / 3, 'valid')
    rise = smooth - np.pad(smooth, (4, 0))[:len(e)]
    peaks, _ = find_peaks(rise, height=.065, distance=10)
    for a, b in regions(x, .018, 4):
        cuts = [a]
        for p in peaks:
            t = int(p - 1) * HOP
            if cuts[-1] + 10 * HOP < t < b - 7 * HOP and rise[p] > .4 * smooth[p]:
                cuts.append(t)
        yield from zip(cuts, cuts[1:] + [b])


def yin(frame):
    """12 kHz, fixed 192-sample comparison window, first CMND valley."""
    if np.std(frame) < .005:
        return 0.
    n = 192
    corr = np.correlate(frame, frame[:n], 'valid')
    energy = np.r_[0., np.cumsum(frame ** 2)]
    d = np.maximum(0., energy[n] + energy[n:] - energy[:-n] - 2 * corr)[1:]
    cmnd = d * np.arange(1, len(d) + 1) / np.maximum(np.cumsum(d), 1e-15)
    for i in range(7, len(cmnd) - 1):
        left, mid, right = cmnd[i-1:i+2]
        if mid < .18 and left > mid <= right:
            delta = .5 * (left - right) / (left - 2 * mid + right)
            return float(12000 / (i + 1 + delta))
    return 0.


def track(x):
    # Centered offline windows use future audio. No hardware latency inference.
    low = resample_poly(x, 1, 4)
    if len(low) < 360:
        return np.array([])
    centers = np.arange(180, len(low) - 179, HOP // 4)
    f = np.array([yin(low[c-180:c+180]) for c in centers])
    good = f > 0
    if good.sum() < 2:
        return np.array([])
    grid = np.arange(0, len(x), HOP)
    return median_filter(np.interp(grid, centers[good] * 4, f[good]), 3)


def bank(voice, cuts=None):
    if cuts is None:
        spans = regions(voice, .025, 8)
    else:
        bounds = [0] + [round(t * SR) for t in cuts] + [len(voice)]
        if np.min(np.diff(bounds)) < .05 * SR:
            raise ValueError("Cuts must ascend within file, at least 50 ms apart")
        spans = list(zip(bounds, bounds[1:]))
    result = []
    for a, b in spans:
        sample = voice[a:b]
        f = track(sample)
        if not len(f):
            raise ValueError(f"No stable sample pitch near {a/SR:.3f}s")
        result.append((a, sample, float(np.median(f))))
    if not result:
        raise ValueError("No usable samples")
    return result


def play(sample, root, pitch, size):
    # Repeat a whole number of source periods around the sustained vowel.
    t = np.arange(size)
    speed = np.interp(t, np.arange(len(pitch)) * HOP, pitch) / root
    pos = np.cumsum(speed) - speed
    period = SR / root
    end = int(.82 * len(sample))
    length = max(1, round(.35 * len(sample) / period)) * period
    fade = min(length * .3, 480)
    mask = pos >= end
    pos[mask] = end - length + (pos[mask] - end) % length
    axis = np.arange(len(sample))
    sound = np.interp(pos, axis, sample)
    seam = pos > end - fade
    w = (pos[seam] - end + fade) / fade
    sound[seam] = (1 - w) * sound[seam] + w * np.interp(pos[seam] - length, axis, sample)
    return sound * np.minimum(1, np.minimum(t / 144, (size - 1 - t) / 480))


def render(guitar, voice, cuts=None):
    return render_bank(guitar, bank(voice, cuts))


def render_bank(guitar, samples):
    out = np.zeros_like(guitar)
    events = []
    for a, b in notes(guitar):
        f = track(guitar[a:b])
        if not len(f):
            continue
        idx = len(events) % len(samples)
        offset, sample, root = samples[idx]
        level = min(1., np.max(abs(guitar[a:b])) ** .5)
        if root is None:  # unpitched one-shot, preserve its place in the sequence
            n = min(b - a, len(sample))
            edge = min(n // 2, 240)
            out[a:a+n] = level * sample[:n]
            out[a:a+edge] *= np.linspace(0, 1, edge)
            out[a+n-edge:a+n] *= np.linspace(1, 0, edge)
        else:
            out[a:b] = level * play(sample, root, f, b - a)
        events.append(dict(start=a/SR, end=b/SR, syllable=idx+1, source=offset/SR,
                           root_hz=root, pitch_hz_5ms=f.round(2).tolist()))
    return out, events


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('guitar', 'voice', 'output'):
        parser.add_argument(arg, type=Path)
    parser.add_argument('--cuts', type=float, nargs='+', help='internal syllable boundaries in seconds')
    args = parser.parse_args()
    log = args.output.with_suffix('.json')
    if args.output.suffix.lower() != '.wav' or any(
            p.resolve() in (args.guitar.resolve(), args.voice.resolve()) for p in (log, args.output)):
        parser.error('Choose a separate output WAV')
    if args.voice.is_dir():
        from library_bank import read_bank
        if args.cuts or args.voice.resolve() in args.output.resolve().parents:
            parser.error('Use a separate output location and omit cuts for a saved bank')
        audio, events = render_bank(load(args.guitar), read_bank(args.voice))
    else:
        audio, events = render(load(args.guitar), load(args.voice), args.cuts)
    if not events:
        parser.error('No pitched guitar notes detected')
    save(args.output, audio)
    log.write_text(json.dumps(events, indent=2))
    print(f'{len(events)} notes → {args.output}, {log}')
