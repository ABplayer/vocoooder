"""Generate deterministic synthetic fixtures, not recordings."""
from render import SR, save
import numpy as np
from scipy.signal import iirpeak, lfilter


def fixtures():
    rng = np.random.default_rng(42)
    guitar = np.zeros(3 * SR)
    for start, dur, hz, bend in [(.1,.45,220,0),(.55,.45,220,0),(1.1,.98,246.94,30.24),(2.3,.55,82.41,0)]:
        t = np.arange(round(dur * SR)) / SR
        phase = 2*np.pi*np.cumsum(hz + bend*np.clip((t-.23)/.43, 0, 1))/SR
        tone = sum(np.sin(k*phase) / k**1.6 * np.exp(-k*3*t) for k in range(1, 8))
        attack = rng.normal(size=len(t)) * .08 * np.exp(-t*160)
        guitar[round(start*SR):round(start*SR)+len(t)] = .65*(tone+attack)
    parts = []
    for formants, noise in [([800,1200,2600],.16),([300,2300,3000],.24),([280,2100,2900],.01)]:
        t = np.arange(round(.4*SR)) / SR
        phase = 2*np.pi*200*t
        source = sum(np.sin(k*phase)/k for k in range(1, 34))
        vowel = sum(lfilter(*iirpeak(hz, 5, fs=SR), source) for hz in formants)
        signal = .7*vowel/max(abs(vowel))*np.clip((t-.03)/.03,0,1)
        signal += noise*rng.normal(size=len(t))*np.exp(-((t-.025)/.012)**2)
        parts.extend([signal*np.clip((.4-t)/.03,0,1), np.zeros(4800)])
    return guitar, np.concatenate(parts)


if __name__ == '__main__':
    from pathlib import Path
    Path("demo").mkdir(exist_ok=True)
    x, y = fixtures()
    save('demo/guitar.wav', x)
    save('demo/voice.wav', y)
